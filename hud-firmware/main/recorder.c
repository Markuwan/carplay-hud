#include "recorder.h"

#include <stdarg.h>
#include <stdio.h>

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "hudrec.h"

static const char *TAG = "record";

static const esp_partition_t *part;
static SemaphoreHandle_t lock;
static struct hudrec rec;

static int rd(size_t off, void *to, size_t n)
{
    return esp_partition_read(part, off, to, n);
}

static int wr(size_t off, const void *from, size_t n)
{
    return esp_partition_write(part, off, from, n);
}

static int er(size_t off)
{
    return esp_partition_erase_range(part, off, HUDREC_SECTOR);
}

static void print(const char *text, size_t n)
{
    fwrite(text, 1, n, stdout);
}

void recorder_init(void)
{
    static struct hudrec_flash flash = {.read = rd, .write = wr, .erase = er};
    const esp_partition_t *p =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "record");
    if (!p) {
        ESP_LOGW(TAG, "no partition 'record', nothing is recorded");
        return;
    }
    lock = xSemaphoreCreateMutex();
    part = p;
    flash.sectors = p->size / HUDREC_SECTOR;
    hudrec_open(&rec, &flash);
    recorder_add("---- start, reset reason %d", esp_reset_reason());
}

void recorder_add(const char *fmt, ...)
{
    if (!part) return;
    char line[240];
    uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
    int n = snprintf(line, sizeof(line), "%lu.%lu ", (unsigned long)ms / 1000,
                     (unsigned long)ms / 100 % 10);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line + n, sizeof(line) - (size_t)n, fmt, ap);
    va_end(ap);
    xSemaphoreTake(lock, portMAX_DELAY);
    int err = hudrec_add(&rec, line);
    xSemaphoreGive(lock);
    if (err) ESP_LOGW(TAG, "not recorded: %s", line);
}

void recorder_print(void)
{
    if (!part) return;
    printf("== record, now %lu s after the start", (unsigned long)(esp_timer_get_time() / 1000000));
    xSemaphoreTake(lock, portMAX_DELAY);
    hudrec_dump(&rec, print);
    xSemaphoreGive(lock);
    printf("\n== end of record\n");
}
