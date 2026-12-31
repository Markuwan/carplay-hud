#include "console.h"

#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "dongle_link.h"
#include "hud_link.h"
#include "hudcmd.h"
#include "recorder.h"

#define CMD_LINE_MAX 200
#define FAKE_UID_BASE 0xFFFF0000u  // far above the iPhone's notification IDs

static const char *TAG = "console";

static ancs_notif_cb notif_cb;
static ancs_removed_cb removed_cb;
static volatile enum console_mode mode = CONSOLE_ROUTE;
static SemaphoreHandle_t lock;
static struct hudframes manual;

static const char HELP[] =
    "commands:\n"
    "  route                     real route from the CarPlay dongle (default)\n"
    "  demo on                   demo route\n"
    "  demo off                  only the frames typed in here\n"
    "  wifi NAME PASSWORD        Wi-Fi of the CarPlay dongle, stored on the board\n"
    "  turn ICON METERS [NEXT]   arrow number and distance\n"
    "  trip SECONDS METERS       time and distance left\n"
    "  text WORDS                text line\n"
    "  cam METERS                speed camera, 0 = off\n"
    "  lanes L S S R* ...        S L R U SR or 0-15, * = recommended\n"
    "  blitzer MESSAGE           fake Blitzer notification, no MESSAGE = remove it\n"
    "  record                    print the recorded Blitzer warnings\n";

enum console_mode console_mode(void)
{
    return mode;
}

void console_frames(struct hudframes *f)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    *f = manual;
    xSemaphoreGive(lock);
}

static void fake_blitzer(const char *msg)
{
    static uint32_t uid = FAKE_UID_BASE;
    if (!*msg) {
        removed_cb(uid);
        return;
    }
    struct ancs_notif n = {.uid = ++uid};
    snprintf(n.app_id, sizeof(n.app_id), "com.eifrig.blitzerdepro");
    snprintf(n.title, sizeof(n.title), "Blitzer.de PRO");
    snprintf(n.message, sizeof(n.message), "%s", msg);
    notif_cb(ANCS_CAT_LOCATION, 0, &n);
}

static void run(const char *line)
{
    struct hudcmd c;
    switch (hudcmd_parse(line, &c)) {
    case HUDCMD_FRAME:
        xSemaphoreTake(lock, portMAX_DELAY);
        manual.len[c.slot] = c.len;
        memcpy(manual.pkt[c.slot], c.pkt, c.len);
        xSemaphoreGive(lock);
        if (!hud_link_ready()) ESP_LOGW(TAG, "HUD not connected, '%s' kept for later", line);
        else hud_link_send(c.pkt, c.len);
        ESP_LOGI(TAG, "sent '%s'%s", line, mode != CONSOLE_MANUAL ? " (once; 'demo off' keeps it)" : "");
        break;
    case HUDCMD_DEMO_ON:
        mode = CONSOLE_DEMO;
        ESP_LOGI(TAG, "demo on");
        break;
    case HUDCMD_DEMO_OFF:
        mode = CONSOLE_MANUAL;
        ESP_LOGI(TAG, "demo off; manual frames are repeated every refresh");
        break;
    case HUDCMD_ROUTE:
        mode = CONSOLE_ROUTE;
        ESP_LOGI(TAG, "real route");
        break;
    case HUDCMD_WIFI:  // the password stays out of the log
        if (dongle_link_set_wifi(c.name, c.password)) ESP_LOGI(TAG, "Wi-Fi '%s' stored", c.name);
        else ESP_LOGE(TAG, "Wi-Fi not stored");
        break;
    case HUDCMD_BLITZER:
        ESP_LOGI(TAG, "fake Blitzer %s", c.arg[0] ? "notification" : "removed");
        fake_blitzer(c.arg);
        break;
    case HUDCMD_RECORD:
        recorder_print();
        break;
    case HUDCMD_HELP:
        printf("%s", HELP);
        break;
    default:
        if (strncmp(line, "wifi", 4) == 0) ESP_LOGW(TAG, "use: wifi NAME PASSWORD (8 to 63 characters)");
        else ESP_LOGW(TAG, "bad command '%s' (try 'help')", line);
    }
}

static void console_task(void *arg)
{
    char line[CMD_LINE_MAX + 1];
    size_t n = 0;
    for (;;) {
        uint8_t ch;
        if (uart_read_bytes(UART_NUM_0, &ch, 1, portMAX_DELAY) != 1) continue;
        if (ch == '\r' || ch == '\n') {
            line[n] = 0;
            if (n) run(line);
            n = 0;
        } else if (ch == 0x08 || ch == 0x7F) {
            if (n) n--;
        } else if (n < CMD_LINE_MAX) {
            line[n++] = (char)ch;
        }
    }
}

void console_start(ancs_notif_cb notif, ancs_removed_cb removed)
{
    notif_cb = notif;
    removed_cb = removed;
    lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 512, 0, 0, NULL, 0));
    xTaskCreate(console_task, "console", 4096, NULL, 3, NULL);
    ESP_LOGI(TAG, "manual test console ready, type 'help'");
}
