// UTF-8 to plain ASCII for the HUD text line.
//
// The HUD wants GB2312, which has no ä, ö, ß or Polish letters. ASCII is the
// part of GB2312 we know the HUD draws, so letters are spelled out
// (ä -> ae, ß -> ss, ł -> l), quotes and dashes become ASCII, invisible marks
// (iOS wraps contact names in U+2068/U+2069) and emoji are dropped, and anything
// else becomes '?'. A sequence cut off at the end (ANCS truncates by bytes) is dropped.
#pragma once

#include <stddef.h>

// Writes a NUL-terminated string to out and returns its length (without the NUL).
size_t hudtext_ascii(const char *utf8, char *out, size_t cap);
