// Wi-Fi link to the CarPlay dongle: the iPhone's route messages, unchanged.
// Needs a chip with 5 GHz Wi-Fi (ESP32-C5), because the dongle's network is 5 GHz only.
// On other chips these functions only log that.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// One message, or n 0 for the dongle's sign of life. Called in the link's own task.
typedef void (*dongle_link_cb)(const uint8_t *msg, size_t n);

void dongle_link_start(dongle_link_cb cb);

bool dongle_link_connected(void);

// Stores the dongle's Wi-Fi name and password on the board (NVS) and connects.
bool dongle_link_set_wifi(const char *name, const char *password);
