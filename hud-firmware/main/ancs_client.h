// ANCS client: the iPhone connects to us (we advertise as a peripheral and
// ask for the Apple Notification Center Service), we pair and bond, subscribe,
// and fetch app ID, title and message of every new notification.
#pragma once

#include <stdint.h>

#include "ancs.h"

typedef void (*ancs_notif_cb)(uint8_t category, uint8_t flags, const struct ancs_notif *n);
// The iPhone removed a notification (for a call: answered, declined or ended).
typedef void (*ancs_removed_cb)(uint32_t uid);

void ancs_client_init(ancs_notif_cb cb, ancs_removed_cb removed);
void ancs_client_start(uint8_t own_addr_type);  // from the host sync callback: advertise
