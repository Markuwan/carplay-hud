#include "dongle_link.h"

#include "esp_log.h"
#include "soc/soc_caps.h"

static const char *TAG = "dongle";

#if SOC_WIFI_SUPPORT_5G

#include <errno.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#define PORT 7200         // hudlinkd on the dongle
#define SILENCE_S 15      // the dongle sends a sign of life every 5 s
#define MSG_MAX 2048      // the longest message the dongle passes on
#define JOIN_MS 45000     // a search of all 5 GHz channels takes over 15 s next to Bluetooth
#define JOIN_TRIES 3      // then the Wi-Fi is switched off and on
#define RETRY_MS 3000     // leaves the radio to Bluetooth between attempts

#define BIT_ONLINE BIT0   // we have an address
#define BIT_FAILED BIT1   // not connected (any more)

static dongle_link_cb callback;
static EventGroupHandle_t bits;
static esp_netif_t *netif;
static volatile bool connected;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "Wi-Fi connected, address " IPSTR, IP2STR(&e->ip_info.ip));
        xEventGroupSetBits(bits, BIT_ONLINE);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *e = data;
        ESP_LOGI(TAG, "Wi-Fi not connected, reason %d", e->reason);
        xEventGroupClearBits(bits, BIT_ONLINE);
        xEventGroupSetBits(bits, BIT_FAILED);
    }
}

static bool wifi_known(void)
{
    wifi_config_t c;
    return esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK && c.sta.ssid[0];
}

static void wifi_on(void)
{
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_5G_ONLY));  // shorter scans
}

static bool join(void)
{
    if (xEventGroupGetBits(bits) & BIT_ONLINE) return true;
    xEventGroupClearBits(bits, BIT_FAILED);
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) ESP_LOGW(TAG, "Wi-Fi connect: %s", esp_err_to_name(err));
    EventBits_t b = xEventGroupWaitBits(bits, BIT_ONLINE | BIT_FAILED, pdFALSE, pdFALSE,
                                        pdMS_TO_TICKS(JOIN_MS));
    if (b & BIT_ONLINE) return true;
    if (!(b & BIT_FAILED)) esp_wifi_disconnect();  // hanging: start over
    return false;
}

static bool read_all(int s, uint8_t *b, size_t n)
{
    while (n) {
        ssize_t r = recv(s, b, n, 0);
        if (r <= 0) return false;  // closed, or silent for SILENCE_S
        b += r;
        n -= (size_t)r;
    }
    return true;
}

static void receive(void)
{
    static uint8_t msg[MSG_MAX];
    // The dongle names itself as the DNS server but gives no gateway. A laptop hotspot
    // standing in for the dongle does the same, so no address has to be set.
    esp_netif_dns_info_t dns;
    if (esp_netif_get_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns) != ESP_OK) return;
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(PORT),
                             .sin_addr.s_addr = dns.ip.u_addr.ip4.addr};
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return;
    struct timeval t = {.tv_sec = SILENCE_S};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    if (connect(s, (struct sockaddr *)&to, sizeof(to)) == 0) {
        ESP_LOGI(TAG, "connected to the dongle");
        connected = true;
        for (;;) {
            uint8_t h[2];
            if (!read_all(s, h, 2)) break;
            size_t n = h[0] | (size_t)h[1] << 8;
            if (n > sizeof(msg) || !read_all(s, msg, n)) break;
            callback(msg, n);
        }
        connected = false;
        ESP_LOGW(TAG, "connection to the dongle lost");
    } else {
        ESP_LOGW(TAG, "no answer from " IPSTR " port %d (errno %d)", IP2STR(&dns.ip.u_addr.ip4),
                 PORT, errno);
    }
    close(s);
}

static void link_task(void *arg)
{
    if (!wifi_known()) ESP_LOGW(TAG, "no Wi-Fi set, type: wifi NAME PASSWORD");
    int failed = 0;
    for (;;) {
        if (wifi_known()) {
            if (join()) {
                failed = 0;
                receive();
            } else if (++failed == JOIN_TRIES) {
                failed = 0;
                ESP_LOGW(TAG, "restarting the Wi-Fi");
                esp_wifi_stop();
                wifi_on();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
}

void dongle_link_start(dongle_link_cb cb)
{
    callback = cb;
    bits = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    netif = esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));  // keeps name and password in NVS by itself
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    wifi_on();
    // The power save mode stays on (default): Bluetooth needs those pauses.
    xTaskCreate(link_task, "dongle", 4096, NULL, 4, NULL);
}

bool dongle_link_connected(void)
{
    return connected;
}

bool dongle_link_set_wifi(const char *name, const char *password)
{
    wifi_config_t c = {.sta = {.threshold.authmode = WIFI_AUTH_WPA2_PSK}};
    strncpy((char *)c.sta.ssid, name, sizeof(c.sta.ssid));  // 32 characters need no end mark
    strncpy((char *)c.sta.password, password, sizeof(c.sta.password));
    esp_wifi_disconnect();  // the link task connects again by itself
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (err != ESP_OK) ESP_LOGE(TAG, "Wi-Fi settings: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

#else

void dongle_link_start(dongle_link_cb cb)
{
    (void)cb;
    ESP_LOGW(TAG, "this chip has no 5 GHz Wi-Fi: no route from the dongle");
}

bool dongle_link_connected(void)
{
    return false;
}

bool dongle_link_set_wifi(const char *name, const char *password)
{
    (void)name;
    (void)password;
    return false;
}

#endif
