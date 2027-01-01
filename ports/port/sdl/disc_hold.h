/* disc_hold.h  The Dreamcast disc kept in memory on the PC, Linux and the MiSTer (disc_hold.c, MVC2_DC_HOLD) */
#ifndef DISC_HOLD_H
#define DISC_HOLD_H

#include <stdint.h>

/* Immutable until disc_hold_drop, NULL while loading or when unavailable. */
const uint8_t* disc_hold_music(const char* name, uint32_t* size);

void disc_hold_start(const char* disc_path);    /* after dc_init: its files read on a thread of their own */
void disc_hold_drop(void);                      /* that thread stopped and what it keeps let go of */
void disc_hold_pause(void);                     /* that thread stopped before a restart, what it keeps kept */

#endif
