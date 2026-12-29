// Bluetooth LE link to the C1 / WYHUD head-up display (we are the central).
// Scans for a name starting with "WYH", connects, finds the write
// characteristic and sends packets from a queue, in chunks with pauses
// like ClearHUD does. Reconnects by itself.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void hud_link_init(void);                    // before the NimBLE host task starts
void hud_link_start(uint8_t own_addr_type);  // from the host sync callback
bool hud_link_ready(void);
bool hud_link_send(const char *pkt, size_t len);  // false if not ready or queue full
