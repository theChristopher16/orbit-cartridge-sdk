/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ORBIT_LINK_H
#define ORBIT_LINK_H

#include <stdbool.h>
#include <stdint.h>

enum { ORBIT_DESCRIPTOR_BYTES = 7, ORBIT_UPLOAD_STEPS = ORBIT_DESCRIPTOR_BYTES * 2 };

typedef enum {
    ORBIT_DMG,
    ORBIT_NO_BRIDGE,
    ORBIT_READY,
    ORBIT_CHECKING,
    ORBIT_UPLOADING,
    ORBIT_STARTING,
    ORBIT_ACCEPTED,
    ORBIT_UNSUPPORTED,
    ORBIT_REJECTED,
    ORBIT_TIMEOUT,
    ORBIT_CANCELLED
} OrbitLinkState;

void orbit_link_open(bool color_hardware);
void orbit_link_begin(uint16_t seed, uint8_t palette);
void orbit_link_tick(void);
void orbit_link_cancel(void);
OrbitLinkState orbit_link_state(void);
uint8_t orbit_link_uploaded(void);

#endif
