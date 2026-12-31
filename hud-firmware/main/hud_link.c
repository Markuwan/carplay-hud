#include "hud_link.h"

#include <ctype.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"

#include "recorder.h"
#include "wyhud.h"

static const char *TAG = "hud";

// Write characteristic d44bc439-abfd-45a2-b575-925416129600 (in service 0xFEE9).
// We look for the characteristic in the whole handle range, so it doesn't
// matter whether the HUD declares the service as 16- or 128-bit.
static const ble_uuid128_t WRITE_UUID = BLE_UUID128_INIT(
    0x00, 0x96, 0x12, 0x16, 0x54, 0x92, 0x75, 0xb5, 0xa2, 0x45, 0xfd, 0xab, 0x39, 0xc4, 0x4b, 0xd4);

#define LINK_MTU 80  // ClearHUD asks for 80 and sizes chunks from it; we do the same
// After each packet. With ClearHUD's 15 ms our HUD often missed the camera packet right after a
// text (seen 2026-12-31), again at every refresh.
#define PACKET_GAP_MS 100

struct pkt {
    uint8_t len;
    char data[WYHUD_PACKET_MAX];
};

static QueueHandle_t queue;
static uint8_t own_addr;
static uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t write_handle;
static uint16_t mtu = 23;
static volatile bool ready;

static int gap_event(struct ble_gap_event *ev, void *arg);

static void scan(void)
{
    struct ble_gap_disc_params p = {0};
    p.passive = 0;            // active: the name may be in the scan response
    p.filter_duplicates = 0;  // the controller may otherwise drop the scan response
    p.itvl = 0x0100;          // 160 ms
    p.window = 0x0040;        // 40 ms, leaves air time for the iPhone link
    int rc = ble_gap_disc(own_addr, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc == 0) ESP_LOGI(TAG, "scanning for WYHUD");
    else if (rc != BLE_HS_EALREADY) ESP_LOGW(TAG, "scan start failed rc=%d", rc);
}

static bool name_matches(const uint8_t *name, uint8_t len)
{
    return name && len >= 3 && toupper(name[0]) == 'W' && toupper(name[1]) == 'Y' &&
           toupper(name[2]) == 'H';
}

static int on_chr(uint16_t c, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr,
                  void *arg)
{
    if (err->status == 0) {
        if (ble_uuid_cmp(&chr->uuid.u, &WRITE_UUID.u) == 0) write_handle = chr->val_handle;
        return 0;
    }
    if (err->status == BLE_HS_EDONE && write_handle) {
        ready = true;
        ESP_LOGI(TAG, "HUD ready (MTU %u, write handle %u)", mtu, write_handle);
    } else {
        ESP_LOGW(TAG, "HUD write characteristic not found (status %d)", err->status);
        ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM);
    }
    return 0;
}

static void discover(uint16_t c)
{
    int rc = ble_gattc_disc_all_chrs(c, 1, 0xFFFF, on_chr, NULL);
    if (rc) {
        ESP_LOGW(TAG, "discovery failed rc=%d", rc);
        ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM);
    }
}

static int on_mtu(uint16_t c, const struct ble_gatt_error *err, uint16_t value, void *arg)
{
    if (err->status == 0) mtu = value;
    ESP_LOGI(TAG, "MTU exchange status %d, MTU %u", err->status, mtu);
    discover(c);  // after the MTU exchange: one ATT request at a time
    return 0;
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) != 0) return 0;
        if (!name_matches(f.name, f.name_len)) return 0;
        ESP_LOGI(TAG, "found '%.*s', connecting", f.name_len, (const char *)f.name);
        ble_gap_disc_cancel();
        int rc = ble_gap_connect(own_addr, &ev->disc.addr, 10000, NULL, gap_event, NULL);
        if (rc) {
            ESP_LOGW(TAG, "connect failed rc=%d", rc);
            scan();
        }
        return 0;
    }
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status) {
            ESP_LOGW(TAG, "connection failed status=%d", ev->connect.status);
            scan();
            return 0;
        }
        conn = ev->connect.conn_handle;
        mtu = 23;
        write_handle = 0;
        ESP_LOGI(TAG, "connected, handle %u", conn);
        if (ble_gattc_exchange_mtu(conn, on_mtu, NULL) != 0) discover(conn);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected, reason %d", ev->disconnect.reason);
        ready = false;
        conn = BLE_HS_CONN_HANDLE_NONE;
        write_handle = 0;
        scan();
        return 0;
    case BLE_GAP_EVENT_MTU:
        mtu = ev->mtu.value;
        return 0;
    default:
        return 0;
    }
}

static void sender_task(void *arg)
{
    struct pkt p;
    bool failing = false;  // record only the first of a row
    for (;;) {
        xQueueReceive(queue, &p, portMAX_DELAY);
        if (!ready) continue;
        size_t chunk = (mtu < LINK_MTU ? mtu : LINK_MTU) - 3;
        if (chunk < 20) chunk = 20;
        ESP_LOGD(TAG, "tx %.*s", p.len, p.data);
        bool failed = false;
        for (size_t i = 0; i < p.len; i += chunk) {
            size_t n = p.len - i < chunk ? p.len - i : chunk;
            int rc, tries = 0;
            while ((rc = ble_gattc_write_no_rsp_flat(conn, write_handle, p.data + i, n)) ==
                       BLE_HS_ENOMEM &&
                   ++tries < 5)
                vTaskDelay(pdMS_TO_TICKS(20));
            if (rc) {
                ESP_LOGW(TAG, "write failed rc=%d", rc);
                if (!failing) recorder_add("write to the HUD failed, rc %d", rc);
                failed = true;
                break;
            }
            if (i + n < p.len) vTaskDelay(pdMS_TO_TICKS(50));
        }
        if (failing && !failed) recorder_add("writing to the HUD works again");
        failing = failed;
        vTaskDelay(pdMS_TO_TICKS(PACKET_GAP_MS));
    }
}

void hud_link_init(void)
{
    queue = xQueueCreate(8, sizeof(struct pkt));
    xTaskCreate(sender_task, "hud_tx", 4096, NULL, 5, NULL);
}

void hud_link_start(uint8_t own_addr_type)
{
    own_addr = own_addr_type;
    if (conn == BLE_HS_CONN_HANDLE_NONE) scan();
}

bool hud_link_ready(void)
{
    return ready;
}

bool hud_link_send(const char *data, size_t len)
{
    if (!ready || !len || len > WYHUD_PACKET_MAX) return false;
    struct pkt p = {.len = (uint8_t)len};
    memcpy(p.data, data, len);
    return xQueueSend(queue, &p, 0) == pdTRUE;
}
