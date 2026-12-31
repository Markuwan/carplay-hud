// Keeps what happens with Blitzer warnings in flash (hudrec.h), to read later with "record".
// Only that: calls and messages stay out.
#pragma once

void recorder_init(void);

// One line, with the seconds since the start in front. For tasks, not for interrupts.
void recorder_add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Prints everything on the console.
void recorder_print(void);
