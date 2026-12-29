/*
 * Licensed to the Apache Software Foundation (ASF) under one
 * or more contributor license agreements.  See the NOTICE file
 * distributed with this work for additional information
 * regarding copyright ownership.  The ASF licenses this file
 * to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance
 * with the License.  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing,
 * software distributed under the License is distributed on an
 * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
 * KIND, either express or implied.  See the License for the
 * specific language governing permissions and limitations
 * under the License.
 *
 * Adapted from the ESP-IDF 5.5 example bluetooth/nimble/ble_ancs (main.c).
 * Changes: advertises the ANCS solicitation, subscribes Data Source before
 * Notification Source, fetches one notification at a time and parses the
 * answer with hudcore/ancs.c, skips pre-existing and replayed notifications
 * (hudcore/ancs_batch.c), and never acts on calls (the example rejected every
 * incoming call).
 */

#include "ancs_client.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "services/gap/ble_svc_gap.h"

#include "ancs_batch.h"

static const char *TAG = "ancs";

// 7905F431-B5CE-4E99-A40F-4B1E122D00D0
static const ble_uuid128_t ANCS_UUID = BLE_UUID128_INIT(
    0xD0, 0x00, 0x2D, 0x12, 0x1E, 0x4B, 0x0F, 0xA4, 0x99, 0x4E, 0xCE, 0xB5, 0x31, 0xF4, 0x05, 0x79);
// Notification Source 9FBF120D-6301-42D9-8C58-25E699A21DBD
static const ble_uuid128_t NS_UUID = BLE_UUID128_INIT(
    0xbd, 0x1d, 0xa2, 0x99, 0xe6, 0x25, 0x58, 0x8c, 0xd9, 0x42, 0x01, 0x63, 0x0d, 0x12, 0xbf, 0x9f);
// Control Point 69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9
static const ble_uuid128_t CP_UUID = BLE_UUID128_INIT(
    0xd9, 0xd9, 0xaa, 0xfd, 0xbd, 0x9b, 0x21, 0x98, 0xa8, 0x49, 0xe1, 0x45, 0xf3, 0xd8, 0xd1, 0x69);
// Data Source 22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB
static const ble_uuid128_t DS_UUID = BLE_UUID128_INIT(
    0xfb, 0x7b, 0x7c, 0xce, 0x6a, 0xb3, 0x44, 0xbe, 0xb5, 0x4b, 0xd6, 0x24, 0xe9, 0xc6, 0xea, 0x22);

#define PENDING_MAX 8
#define ANSWER_TIMEOUT_MS 3000
// After subscribing, iOS replays every notification still on the phone. Some
// of them lack the "pre-existing" flag (seen 2026-12-08), so we also ignore
// everything that arrives in this window.
#define REPLAY_WINDOW_MS 3000
// A bonded iPhone encrypts the link by itself right after connecting. Asking
// for security at the same time leaves our request pending until the 30 s SM
// timeout (seen 2026-12-08), so we ask only if it hasn't done so by then.
#define SECURITY_WAIT_MS 2000

struct pending {
    uint32_t uid;
    uint8_t category;
    uint8_t flags;
};

// All state below is touched only from NimBLE host callbacks (one task).
static ancs_notif_cb notif_cb;
static ancs_removed_cb removed_cb;
static uint8_t own_addr;
static uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t svc_start, svc_end;
static uint16_t ns_handle, cp_handle, ds_handle;
static uint16_t cccd_handle;

static struct pending pending[PENDING_MAX];
static int pending_n;
static bool busy;  // an attribute request is out
static struct pending current;
static bool current_removed;  // removed while we were still fetching it
static TickType_t busy_since;
static TickType_t ready_at;  // when Notification Source was subscribed, 0 = not yet
static uint8_t answer[512];
static esp_timer_handle_t security_timer;
// New notifications wait here until the iPhone has been quiet for a moment;
// see ancs_batch.h. The callout runs in the NimBLE host task like the rest.
static struct ancs_batch batch;
static struct ble_npl_callout settle_co;
static size_t answer_len;

static int gap_event(struct ble_gap_event *ev, void *arg);

static void reset_state(void)
{
    conn = BLE_HS_CONN_HANDLE_NONE;
    svc_start = svc_end = 0;
    ns_handle = cp_handle = ds_handle = cccd_handle = 0;
    ready_at = 0;
    pending_n = 0;
    busy = false;
    answer_len = 0;
    ble_npl_callout_stop(&settle_co);
    struct ancs_batch_item drop[ANCS_BATCH_MAX];
    ancs_batch_settle(&batch, drop, NULL);
}

static void advertise(void)
{
    struct ble_hs_adv_fields f = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.sol_uuids128 = &ANCS_UUID;  // "I want ANCS": lets iOS offer notification sharing
    f.sol_num_uuids128 = 1;
    int rc = ble_gap_adv_set_fields(&f);
    if (rc) {
        ESP_LOGE(TAG, "adv data rc=%d", rc);
        return;
    }

    struct ble_hs_adv_fields rsp = {0};
    const char *name = ble_svc_gap_device_name();
    rsp.name = (const uint8_t *)name;
    rsp.name_len = strlen(name);
    rsp.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (rc) {
        ESP_LOGE(TAG, "scan response rc=%d", rc);
        return;
    }

    struct ble_gap_adv_params p = {0};
    p.conn_mode = BLE_GAP_CONN_MODE_UND;
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(own_addr, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc == 0) ESP_LOGI(TAG, "advertising as '%s'", name);
    else if (rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "advertise rc=%d", rc);
}

// ---- fetching notification details, one at a time ----

static int on_cp_write(uint16_t c, const struct ble_gatt_error *err, struct ble_gatt_attr *attr,
                       void *arg);

static void fetch_next(void)
{
    if (busy && xTaskGetTickCount() - busy_since > pdMS_TO_TICKS(ANSWER_TIMEOUT_MS)) {
        ESP_LOGW(TAG, "no answer for uid %lu, skipping", (unsigned long)current.uid);
        busy = false;
        answer_len = 0;
    }
    if (busy || pending_n == 0 || !cp_handle) return;

    current = pending[0];
    memmove(&pending[0], &pending[1], (size_t)(pending_n - 1) * sizeof(pending[0]));
    pending_n--;

    uint8_t req[16];
    size_t n = ancs_attr_request(current.uid, req, sizeof(req));
    answer_len = 0;
    current_removed = false;
    busy = true;
    busy_since = xTaskGetTickCount();
    int rc = ble_gattc_write_flat(conn, cp_handle, req, n, on_cp_write, NULL);
    if (rc) {
        ESP_LOGW(TAG, "control point write rc=%d", rc);
        busy = false;
    }
}

static int on_cp_write(uint16_t c, const struct ble_gatt_error *err, struct ble_gatt_attr *attr,
                       void *arg)
{
    if (err->status != 0) {
        // 0xA2 here means the notification is already gone.
        ESP_LOGW(TAG, "control point error 0x%x for uid %lu", err->status,
                 (unsigned long)current.uid);
        busy = false;
        fetch_next();
    }
    return 0;
}

static void on_notification_source(const uint8_t *d, size_t n)
{
    struct ancs_source s;
    if (ancs_parse_source(d, n, &s) != 0) return;
    ESP_LOGI(TAG, "source: event %u, %s, flags 0x%02x, uid %lu", s.event,
             ancs_category_name(s.category), s.flags, (unsigned long)s.uid);
    if (s.event == ANCS_EVENT_REMOVED) {
        // Gone before we showed it: drop it from the queue, or skip the answer.
        for (int i = 0; i < pending_n; i++) {
            if (pending[i].uid != s.uid) continue;
            memmove(&pending[i], &pending[i + 1], (size_t)(pending_n - i - 1) * sizeof(pending[0]));
            pending_n--;
            break;
        }
        ancs_batch_remove(&batch, s.uid);
        if (busy && current.uid == s.uid) current_removed = true;
        if (removed_cb) removed_cb(s.uid);
        return;
    }
    if (s.event != ANCS_EVENT_ADDED || (s.flags & ANCS_FLAG_PREEXISTING)) return;
    if (!ready_at || xTaskGetTickCount() - ready_at < pdMS_TO_TICKS(REPLAY_WINDOW_MS)) return;
    ancs_batch_add(&batch, s.uid, s.category, s.flags);
    ble_npl_callout_reset(&settle_co, ble_npl_time_ms_to_ticks32(ANCS_BATCH_SETTLE_MS));
}

// The iPhone has been quiet for ANCS_BATCH_SETTLE_MS: fetch the batch, or drop a replay.
static void on_settled(struct ble_npl_event *ev)
{
    struct ancs_batch_item items[ANCS_BATCH_MAX];
    int seen;
    int n = ancs_batch_settle(&batch, items, &seen);
    if (seen >= ANCS_BURST_MIN) {
        ESP_LOGI(TAG, "%d notifications in a burst: a replay, ignored", seen);
        return;
    }
    for (int i = 0; i < n; i++) {
        if (pending_n == PENDING_MAX) {
            ESP_LOGW(TAG, "fetch queue full, dropping uid %lu", (unsigned long)items[i].uid);
            continue;
        }
        pending[pending_n++] = (struct pending){items[i].uid, items[i].category, items[i].flags};
    }
    fetch_next();
}

static void on_data_source(const uint8_t *d, size_t n)
{
    if (!busy) return;
    if (answer_len + n > sizeof(answer)) {
        ESP_LOGW(TAG, "answer too long, dropped");
        busy = false;
        answer_len = 0;
        fetch_next();
        return;
    }
    memcpy(&answer[answer_len], d, n);
    answer_len += n;

    struct ancs_notif nt;
    int r = ancs_parse_attrs(answer, answer_len, &nt);
    if (r == ANCS_PARSE_MORE) return;
    busy = false;
    answer_len = 0;
    if (r == ANCS_PARSE_DONE) {
        if (current_removed) ESP_LOGI(TAG, "uid %lu already removed, not shown", (unsigned long)current.uid);
        else if (notif_cb) notif_cb(current.category, current.flags, &nt);
    } else {
        ESP_LOGW(TAG, "bad answer for uid %lu", (unsigned long)current.uid);
    }
    fetch_next();
}

// ---- discovery and subscription: Data Source first, then Notification Source ----

static void subscribe(uint16_t val_handle);

static int on_subscribed(uint16_t c, const struct ble_gatt_error *err, struct ble_gatt_attr *attr,
                         void *arg)
{
    uint16_t which = (uint16_t)(uintptr_t)arg;
    if (err->status) {
        ESP_LOGW(TAG, "subscribe failed status=%d", err->status);
        return 0;
    }
    if (which == ds_handle) {
        subscribe(ns_handle);
    } else {
        ready_at = xTaskGetTickCount();
        if (!ready_at) ready_at = 1;
        ESP_LOGI(TAG, "ANCS ready: new iPhone notifications will be logged");
    }
    return 0;
}

static int on_dsc(uint16_t c, const struct ble_gatt_error *err, uint16_t chr_val_handle,
                  const struct ble_gatt_dsc *dsc, void *arg)
{
    if (err->status == 0) {
        // The first CCCD after the value handle belongs to this characteristic.
        if (!cccd_handle && ble_uuid_cmp(&dsc->uuid.u, BLE_UUID16_DECLARE(BLE_GATT_DSC_CLT_CFG_UUID16)) == 0)
            cccd_handle = dsc->handle;
        return 0;
    }
    if (err->status != BLE_HS_EDONE || !cccd_handle) {
        ESP_LOGW(TAG, "no CCCD for handle %u (status %d)", chr_val_handle, err->status);
        return 0;
    }
    static const uint8_t on[2] = {0x01, 0x00};
    int rc = ble_gattc_write_flat(c, cccd_handle, on, sizeof(on), on_subscribed,
                                  (void *)(uintptr_t)chr_val_handle);
    if (rc) ESP_LOGW(TAG, "CCCD write rc=%d", rc);
    return 0;
}

static void subscribe(uint16_t val_handle)
{
    cccd_handle = 0;
    int rc = ble_gattc_disc_all_dscs(conn, val_handle, svc_end, on_dsc, NULL);
    if (rc) ESP_LOGW(TAG, "descriptor discovery rc=%d", rc);
}

static int on_chr(uint16_t c, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr,
                  void *arg)
{
    if (err->status == 0) {
        if (ble_uuid_cmp(&chr->uuid.u, &NS_UUID.u) == 0) ns_handle = chr->val_handle;
        else if (ble_uuid_cmp(&chr->uuid.u, &CP_UUID.u) == 0) cp_handle = chr->val_handle;
        else if (ble_uuid_cmp(&chr->uuid.u, &DS_UUID.u) == 0) ds_handle = chr->val_handle;
        return 0;
    }
    if (ns_handle && cp_handle && ds_handle) {
        subscribe(ds_handle);
    } else {
        ESP_LOGW(TAG, "ANCS characteristics missing (ns %u cp %u ds %u)", ns_handle, cp_handle,
                 ds_handle);
    }
    return 0;
}

static int on_svc(uint16_t c, const struct ble_gatt_error *err, const struct ble_gatt_svc *svc,
                  void *arg)
{
    if (err->status == 0) {
        svc_start = svc->start_handle;
        svc_end = svc->end_handle;
        return 0;
    }
    if (!svc_start) {
        ESP_LOGW(TAG, "iPhone offers no ANCS. In iPhone Bluetooth settings, tap (i) next to the "
                      "device and turn on 'Share System Notifications'.");
        return 0;
    }
    int rc = ble_gattc_disc_all_chrs(c, svc_start, svc_end, on_chr, NULL);
    if (rc) ESP_LOGW(TAG, "characteristic discovery rc=%d", rc);
    return 0;
}

// ---- GAP ----

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    struct ble_gap_conn_desc desc;
    uint8_t buf[256];
    uint16_t len;

    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status) {
            ESP_LOGW(TAG, "connection failed status=%d", ev->connect.status);
            advertise();
            return 0;
        }
        reset_state();
        conn = ev->connect.conn_handle;
        ESP_LOGI(TAG, "phone connected, handle %u", conn);
        esp_timer_stop(security_timer);
        esp_timer_start_once(security_timer, SECURITY_WAIT_MS * 1000);
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "phone disconnected, reason %d", ev->disconnect.reason);
        esp_timer_stop(security_timer);
        reset_state();
        advertise();
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        return 0;

    case BLE_GAP_EVENT_ENC_CHANGE:
        if (ev->enc_change.status) {
            if (ble_gap_conn_find(ev->enc_change.conn_handle, &desc) == 0 && desc.sec_state.encrypted) {
                ESP_LOGI(TAG, "extra security request ended (status %d), link stays encrypted",
                         ev->enc_change.status);
            } else {
                ESP_LOGW(TAG, "encryption failed status=%d. If the iPhone shows an old pairing, "
                              "forget the device there and pair again.",
                         ev->enc_change.status);
            }
            return 0;
        }
        esp_timer_stop(security_timer);
        if (ble_gap_conn_find(ev->enc_change.conn_handle, &desc) == 0)
            ESP_LOGI(TAG, "link encrypted, bonded=%d", desc.sec_state.bonded);
        ble_gattc_disc_svc_by_uuid(ev->enc_change.conn_handle, &ANCS_UUID.u, on_svc, NULL);
        return 0;

    case BLE_GAP_EVENT_NOTIFY_RX:
        if (ev->notify_rx.conn_handle != conn) return 0;
        if (ble_hs_mbuf_to_flat(ev->notify_rx.om, buf, sizeof(buf), &len) != 0) return 0;
        if (ev->notify_rx.attr_handle == ns_handle) on_notification_source(buf, len);
        else if (ev->notify_rx.attr_handle == ds_handle) on_data_source(buf, len);
        return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // The iPhone forgot us and pairs again: drop the old bond and continue.
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &desc) == 0)
            ble_store_util_delete_peer(&desc.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;

    default:
        return 0;
    }
}

// esp_timer task: the iPhone didn't encrypt by itself, so ask (pairs the first time).
static void security_timeout(void *arg)
{
    struct ble_gap_conn_desc desc;
    uint16_t c = conn;
    if (c == BLE_HS_CONN_HANDLE_NONE || ble_gap_conn_find(c, &desc) != 0) return;
    if (desc.sec_state.encrypted) return;
    ESP_LOGI(TAG, "asking the phone for pairing/encryption");
    if (ble_gap_security_initiate(c) != 0) ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM);
}

void ancs_client_init(ancs_notif_cb cb, ancs_removed_cb removed)
{
    const esp_timer_create_args_t t = {.callback = security_timeout, .name = "ancs_sec"};
    ESP_ERROR_CHECK(esp_timer_create(&t, &security_timer));
    ble_npl_callout_init(&settle_co, nimble_port_get_dflt_eventq(), on_settled, NULL);
    notif_cb = cb;
    removed_cb = removed;
    reset_state();
}

void ancs_client_start(uint8_t own_addr_type)
{
    own_addr = own_addr_type;
    if (conn == BLE_HS_CONN_HANDLE_NONE) advertise();
}
