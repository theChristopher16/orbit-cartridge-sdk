/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ORBIT_MAILBOX_H
#define ORBIT_MAILBOX_H

#include <stdbool.h>
#include <stdint.h>

enum {
    ORBIT_API_VERSION = 1,
    ORBIT_CAP_WIFI = 0x01,
    ORBIT_CAP_BLE_SCAN = 0x02,
    ORBIT_CAP_SCENE_DEMO = 0x04,
    ORBIT_CAP_TERRACE = 0x08,
    ORBIT_CAP_PREFETCH = 0x10,
    ORBIT_CAP_APOGEE = 0x20
};

enum {
    ORBIT_WIFI_CONNECTED = 0x01,
    ORBIT_WIFI_CONFIGURED = 0x04,
    ORBIT_BLE_READY = 0x08
};

enum {
    ORBIT_CMD_BLE_SCAN = 0x02,
    ORBIT_CMD_GET_VERSION = 0x03,
    ORBIT_CMD_GET_CAPABILITIES = 0x04
};

typedef enum {
    ORBIT_MAILBOX_IDLE,
    ORBIT_MAILBOX_WAITING,
    ORBIT_MAILBOX_REPLY,
    ORBIT_MAILBOX_UNAVAILABLE,
    ORBIT_MAILBOX_TIMEOUT
} OrbitMailboxState;

typedef struct {
    uint16_t frames_left;
    OrbitMailboxState state;
    uint8_t command;
    uint8_t reply;
    bool has_bridge;
    bool submitted;
} OrbitMailbox;

/* Pass false outside GBC mode. The mailbox is shared by the entire cartridge. */
bool orbit_mailbox_open(OrbitMailbox *mailbox, bool color_mode);
uint8_t orbit_mailbox_flags(const OrbitMailbox *mailbox);
bool orbit_mailbox_start(OrbitMailbox *mailbox, uint8_t command, uint16_t timeout_frames);
void orbit_mailbox_tick(OrbitMailbox *mailbox);
void orbit_mailbox_cancel(OrbitMailbox *mailbox);

bool orbit_mailbox_value(uint8_t reply, uint8_t *value);
bool orbit_mailbox_scan_count(uint8_t reply, uint8_t *count);

#endif
