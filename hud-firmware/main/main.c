// HUD box:
//  - iPhone -> ESP32 over BLE (ANCS): every new notification is logged with app ID,
//    title and message. Calls, messages and speed camera apps also go to the HUD text line.
//  - CarPlay dongle -> ESP32-C5 over Wi-Fi (dongle_link.c): the real route.
//  - ESP32 -> C1/WYHUD HUD over BLE: turn, distance, lanes, camera, road name, trip.
//  - serial console (console.c): Wi-Fi settings, a demo route and single frames.
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"

#include "ancs_client.h"
#include "console.h"
#include "dongle_link.h"
#include "hud_link.h"
#include "hudalert.h"
#include "hudlang.h"
#include "hudroute.h"
#include "recorder.h"
#include "wyhud.h"

#define DEVICE_NAME CONFIG_HUD_NAME
#define TICK_MS 100       // how often the display is worked out
#define ALERT_CLEAR_MS 10000  // repeat the text and camera packets this long after an alert

static const char *TAG = "main";

struct alert {
    bool clear;          // true: the iPhone removed notification uid
    uint32_t show_ms;    // the longest time to show it
    uint32_t uid;
    uint32_t camera_m;   // speed camera distance for the HUD icon, 0 = none
    char text[WYHUD_TEXT_MAX * 2];
    char blitzer[ANCS_MESSAGE_MAX + 1];  // the message of a Blitzer app for the recorder, else ""
};
static QueueHandle_t alerts;

static SemaphoreHandle_t route_lock;
static struct hudroute route;

void ble_store_config_init(void);

// Called in the NimBLE host task; keep it short.
static void on_notif(uint8_t category, uint8_t flags, const struct ancs_notif *n)
{
    ESP_LOGI(TAG, "NOTIFICATION app=%s category=%s flags=0x%02x", n->app_id,
             ancs_category_name(category), flags);
    ESP_LOGI(TAG, "  title:   %s", n->title);
    ESP_LOGI(TAG, "  message: %s", n->message);

    struct alert a = {.uid = n->uid,
                      .show_ms = hudalert_show_ms(category, n),
                      .camera_m = hudalert_camera_m(n)};
    if (hudalert_is_blitzer(n)) snprintf(a.blitzer, sizeof(a.blitzer), "%s", n->message[0] ? n->message : n->title);
    if (hudalert_text(category, n, a.text, sizeof(a.text))) {
        ESP_LOGI(TAG, "  -> HUD text '%s' for up to %lu s, camera %lu m", a.text,
                 (unsigned long)a.show_ms / 1000, (unsigned long)a.camera_m);
        xQueueSend(alerts, &a, 0);
    }
}

// Called in the NimBLE host task.
static void on_removed(uint32_t uid)
{
    struct alert a = {.clear = true, .uid = uid};
    xQueueSend(alerts, &a, 0);
}

static uint32_t now_ms(void)
{
    return pdTICKS_TO_MS(xTaskGetTickCount());
}

// Called in the dongle link's task.
static void on_route_message(const uint8_t *msg, size_t n)
{
    xSemaphoreTake(route_lock, portMAX_DELAY);
    hudroute_message(&route, msg, n, now_ms());
    xSemaphoreGive(route_lock);
}

// ---- demo route ----

struct demo_step {
    uint16_t icon;
    const char *road;
};

static const struct demo_step DEMO[] = {
    {WYHUD_ICON_RIGHT, "Station Road"},
    {WYHUD_ICON_KEEP_RIGHT, "A2 North"},
    {WYHUD_ICON_MERGE, "A2 on-ramp"},
    {WYHUD_ICON_LEFT, "Market Street"},
    {WYHUD_ICON_STRAIGHT, "DEMO straight"},
    {WYHUD_ICON_UTURN_LEFT, "DEMO u-turn"},
    {WYHUD_ICON_ARRIVE, TXT_DESTINATION},
};
#define DEMO_N (sizeof(DEMO) / sizeof(DEMO[0]))

// One step every refresh: count down 100 m, then the next turn.
static void demo_frames(struct hudframes *f)
{
    static unsigned step;
    static uint32_t meters = 900, trip_m = 25100, next_at;
    if ((int32_t)(now_ms() - next_at) >= 0) {
        next_at = now_ms() + HUDFRAMES_REFRESH_MS;
        if (meters > 100) {
            meters -= 100;
        } else {
            step = (step + 1) % DEMO_N;
            meters = 800;
        }
        trip_m = trip_m > 100 ? trip_m - 100 : 25000;
        ESP_LOGI(TAG, "demo: icon %u in %lu m, road '%s'", DEMO[step].icon, (unsigned long)meters,
                 DEMO[step].road);
    }
    const uint16_t icon = DEMO[step].icon;
    hudframes_set_turn(f, icon, meters, DEMO[(step + 1) % DEMO_N].icon);
    hudframes_set_trip(f, trip_m / 14, trip_m);  // ~50 km/h
    hudframes_set_text(f, DEMO[step].road);
    // Lanes on the left turn, a camera warning on the keep right.
    static const uint8_t lanes[] = {WYHUD_LANE_LEFT | WYHUD_LANE_RECOMMENDED, WYHUD_LANE_STRAIGHT,
                                    WYHUD_LANE_STRAIGHT, WYHUD_LANE_RIGHT};
    hudframes_set_lanes(f, lanes, icon == WYHUD_ICON_LEFT ? sizeof(lanes) : 0);
    hudframes_set_camera(f, icon == WYHUD_ICON_KEEP_RIGHT ? meters : 0);
}

// The real route. Returns the slots that need the refresh.
static unsigned route_frames(struct hudframes *f)
{
    static struct hudroute_view shown;
    xSemaphoreTake(route_lock, portMAX_DELAY);
    const struct hudroute_view v = *hudroute_view(&route, now_ms());
    xSemaphoreGive(route_lock);
    if (v.active != shown.active || v.icon != shown.icon || v.type != shown.type || strcmp(v.text, shown.text)) {
        if (v.active) ESP_LOGI(TAG, "route: type %u, icon %u in %lu m, '%s'", v.type, v.icon,
                               (unsigned long)v.meters, v.text);
        else ESP_LOGI(TAG, "no route");
    }
    shown = v;
    hudroute_frames(&v, f);
    if (!v.active && !dongle_link_connected()) hudframes_set_text(f, TXT_NO_DONGLE);
    return v.active ? HUDFRAMES_ALL : 0;
}

static void display_task(void *arg)
{
    static struct hudframes_sender sender;
    static struct hudframes f;
    static struct alert a, shown;
    bool alert_on = false, was_ready = false;
    TickType_t alert_until = 0;
    uint32_t clear_until = 0;

    for (;;) {
        if (xQueueReceive(alerts, &a, pdMS_TO_TICKS(TICK_MS)) == pdTRUE) {
            if (!a.clear) {
                shown = a;
                alert_on = true;
                alert_until = xTaskGetTickCount() + pdMS_TO_TICKS(a.show_ms);
                if (a.blitzer[0])
                    recorder_add("warning %lu '%s', camera %lu m, up to %lu s", (unsigned long)a.uid, a.blitzer,
                                 (unsigned long)a.camera_m, (unsigned long)a.show_ms / 1000);
            } else if (alert_on && a.uid == shown.uid) {
                ESP_LOGI(TAG, "alert '%s' removed on the iPhone", shown.text);
                if (shown.blitzer[0]) recorder_add("warning %lu removed on the iPhone", (unsigned long)a.uid);
                alert_on = false;
            }
        }
        if (alert_on && (int32_t)(alert_until - xTaskGetTickCount()) <= 0) {
            ESP_LOGI(TAG, "alert '%s' ended by time", shown.text);
            if (shown.blitzer[0]) recorder_add("warning %lu ended by time", (unsigned long)shown.uid);
            alert_on = false;
        }

        unsigned live = HUDFRAMES_ALL;
        switch (console_mode()) {
        case CONSOLE_DEMO:
            demo_frames(&f);
            break;
        case CONSOLE_MANUAL:
            console_frames(&f);
            if (!f.len[HUDCMD_SLOT_CAMERA]) hudframes_set_camera(&f, 0);  // clears an alert's camera
            break;
        default:
            live = route_frames(&f);
        }
        // An alert goes on top of any of them: text line, and the camera symbol if it has one.
        if (alert_on) {
            hudframes_set_text(&f, shown.text);
            if (shown.camera_m) hudframes_set_camera(&f, shown.camera_m);
            clear_until = now_ms() + ALERT_CLEAR_MS;
        }
        // Without a route nothing else repeats the packet that removes the camera, and if the HUD
        // misses it the symbol stays.
        if ((int32_t)(clear_until - now_ms()) > 0)
            live |= 1u << HUDCMD_SLOT_TEXT | 1u << HUDCMD_SLOT_CAMERA;

        bool ready = hud_link_ready();
        if (ready && !was_ready) hudframes_connected(&sender, now_ms());
        if (ready != was_ready) recorder_add("HUD %s", ready ? "connected" : "gone");
        was_ready = ready;
        if (!ready) continue;
        unsigned due = hudframes_due(&sender, &f, live, now_ms());
        for (int i = 0; i < HUDCMD_SLOTS; i++) {
            // If the queue is full, the slot stays due and goes out in the next round.
            if (!(due >> i & 1) || !hud_link_send(f.pkt[i], f.len[i])) continue;
            if (i == HUDCMD_SLOT_CAMERA && console_mode() == CONSOLE_ROUTE &&
                memcmp(f.pkt[i], sender.last.pkt[i], f.len[i]) != 0)
                recorder_add("to the HUD: camera %s", alert_on && shown.camera_m ? "on" : "off");
            hudframes_sent(&sender, &f, i);
        }
    }
}

// ---- NimBLE host ----

static void on_reset(int reason)
{
    ESP_LOGE(TAG, "BLE host reset, reason %d", reason);
}

static void on_sync(void)
{
    uint8_t own_addr;
    ble_hs_util_ensure_addr(0);
    if (ble_hs_id_infer_auto(0, &own_addr) != 0) {
        ESP_LOGE(TAG, "no BLE address");
        return;
    }
    uint8_t a[6] = {0};
    ble_hs_id_copy_addr(own_addr, a, NULL);
    ESP_LOGI(TAG, "BLE address %02x:%02x:%02x:%02x:%02x:%02x", a[5], a[4], a[3], a[2], a[1], a[0]);
    ancs_client_start(own_addr);
    hud_link_start(own_addr);
}

static void host_task(void *param)
{
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    // "Just works" pairing with bonding; exchange identity keys so the iPhone's
    // changing (private) address is recognised on reconnect.
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ESP_ERROR_CHECK(ble_svc_gap_device_name_set(DEVICE_NAME));
    ble_store_config_init();

    recorder_init();
    alerts = xQueueCreate(4, sizeof(struct alert));
    route_lock = xSemaphoreCreateMutex();
    hudroute_init(&route);
    ancs_client_init(on_notif, on_removed);
    dongle_link_start(on_route_message);
    console_start(on_notif, on_removed);
    hud_link_init();
    xTaskCreate(display_task, "display", 4096, NULL, 4, NULL);

    nimble_port_freertos_init(host_task);
    ESP_LOGI(TAG, "started: pair '%s' in the iPhone Bluetooth settings", DEVICE_NAME);
}
