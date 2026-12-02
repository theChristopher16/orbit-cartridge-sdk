/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "orbit_mailbox.h"

static uint8_t signature;
static uint8_t busy;
static uint8_t reply;
static uint8_t flags;
static uint8_t last_command;
static bool accept;
static bool bridge = true;
static unsigned int reads;
static unsigned int writes;

uint8_t orbit_test_read(uint16_t reg)
{
    ++reads;
    switch (reg) {
    case 0xff60: return signature;
    case 0xff62: return flags;
    case 0xff63: return reply;
    case 0xff65: return busy;
    default: assert(false); return 0;
    }
}

void orbit_test_write(uint16_t reg, uint8_t value)
{
    ++writes;
    if (reg == 0xff60 && value == 0xc7) return;
    if (reg == 0xff60 && value == 0x39) {
        signature = bridge ? 0xc3 : 0xff;
        return;
    }
    assert(reg == 0xff61);
    last_command = value;
    if (accept) {
        busy = value != 0;
        reply = 0;
    }
}

int main(void)
{
    OrbitMailbox mailbox;
    assert(!orbit_mailbox_open(&mailbox, false));
    assert(orbit_mailbox_flags(&mailbox) == 0 && !reads && !writes);
    bridge = false;
    assert(!orbit_mailbox_open(&mailbox, true));
    bridge = true;
    assert(orbit_mailbox_open(&mailbox, true));
    flags = ORBIT_WIFI_CONNECTED | ORBIT_WIFI_CONFIGURED | ORBIT_BLE_READY;
    assert(orbit_mailbox_flags(&mailbox) == flags);
    assert(!orbit_mailbox_start(&mailbox, 0, 1));
    assert(!orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_VERSION, 0));

    reply = 0x41;
    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_VERSION, 3));
    assert(!orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_CAPABILITIES, 3));
    orbit_mailbox_tick(&mailbox);
    assert(!mailbox.submitted && !mailbox.reply);
    accept = true;
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.submitted && last_command == ORBIT_CMD_GET_VERSION);
    busy = 0;
    reply = 0x41;
    orbit_mailbox_tick(&mailbox);
    uint8_t value;
    assert(mailbox.state == ORBIT_MAILBOX_REPLY && orbit_mailbox_value(mailbox.reply, &value));
    assert(value == ORBIT_API_VERSION);

    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 500));
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.submitted && orbit_mailbox_flags(&mailbox) == flags);
    busy = 0;
    reply = 0xab;
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.state == ORBIT_MAILBOX_REPLY && orbit_mailbox_scan_count(mailbox.reply, &value));
    assert(value == 43 && !orbit_mailbox_scan_count(3, &value));
    assert(orbit_mailbox_scan_count(0x80, &value) && value == 0);
    assert(orbit_mailbox_scan_count(0xff, &value) && value == 127);
    assert(!orbit_mailbox_value(0x80, &value));

    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 2));
    orbit_mailbox_tick(&mailbox);
    orbit_mailbox_cancel(&mailbox);
    assert(mailbox.state == ORBIT_MAILBOX_IDLE && last_command == 0);
    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 2));
    orbit_mailbox_tick(&mailbox);
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.state == ORBIT_MAILBOX_TIMEOUT && last_command == 0);

    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 2));
    busy = 1;
    last_command = 0x04;
    orbit_mailbox_tick(&mailbox);
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.state == ORBIT_MAILBOX_TIMEOUT && last_command == 0x04);

    assert(orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 2));
    signature = 0xff;
    orbit_mailbox_tick(&mailbox);
    assert(mailbox.state == ORBIT_MAILBOX_UNAVAILABLE && !mailbox.has_bridge);

    puts("Orbit mailbox probing, stale replies, radio decoding, timeout and cancel passed.");
}
