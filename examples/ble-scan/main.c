/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gb/gb.h>
#include <gb/cgb.h>
#include <gbdk/console.h>
#include <stdio.h>
#include "orbit_mailbox.h"

static OrbitMailbox mailbox;
static uint8_t version;
static uint8_t capabilities;

static void line(uint8_t row, const char *text)
{
    gotoxy(1, row);
    for (uint8_t i = 0; i < 18u; ++i) {
        putchar(*text ? *text++ : ' ');
    }
}

static void process_reply(void)
{
    uint8_t value;
    switch (mailbox.command) {
    case ORBIT_CMD_GET_VERSION:
        if (!orbit_mailbox_value(mailbox.reply, &version) || version != ORBIT_API_VERSION) {
            line(6, "SDK UNSUPPORTED");
            return;
        }
        line(6, "SDK API 1");
        orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_CAPABILITIES, 240);
        return;
    case ORBIT_CMD_GET_CAPABILITIES:
        if (!orbit_mailbox_value(mailbox.reply, &capabilities) ||
            !(capabilities & ORBIT_CAP_BLE_SCAN)) {
            line(10, "BLE UNAVAILABLE");
            return;
        }
        line(10, "A SCANS NEARBY");
        return;
    case ORBIT_CMD_BLE_SCAN:
        if (!orbit_mailbox_scan_count(mailbox.reply, &value)) {
            line(10, "SCAN FAILED");
            return;
        }
        line(10, "");
        gotoxy(1, 10);
        printf("NEARBY %u", (unsigned int)value);
        return;
    }
}

void main(void)
{
    line(2, "ORBIT BLE SCAN");
    if (!orbit_mailbox_open(&mailbox, _cpu == CGB_TYPE)) {
        line(6, _cpu == CGB_TYPE ? "NO ORBIT BRIDGE" : "USE GAME BOY COLOR");
        for (;;) vsync();
    }

    line(6, "CHECKING SDK");
    line(14, "B CANCELS REQUEST");
    orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_VERSION, 240);
    uint8_t last_buttons = 0;
    uint8_t last_wifi = 0xff;
    for (;;) {
        vsync();
        const uint8_t flags = orbit_mailbox_flags(&mailbox);
        const uint8_t wifi = flags & (ORBIT_WIFI_CONNECTED | ORBIT_WIFI_CONFIGURED);
        if (wifi != last_wifi) {
            last_wifi = wifi;
            line(8, (wifi & ORBIT_WIFI_CONNECTED) ? "WI-FI CONNECTED" :
                    (wifi & ORBIT_WIFI_CONFIGURED) ? "WI-FI OFFLINE" : "WI-FI UNCONFIGURED");
        }

        const uint8_t buttons = joypad();
        const uint8_t pressed = buttons & (uint8_t)~last_buttons;
        last_buttons = buttons;
        if (mailbox.state == ORBIT_MAILBOX_WAITING) {
            if ((pressed & J_B) && mailbox.command == ORBIT_CMD_BLE_SCAN) {
                orbit_mailbox_cancel(&mailbox);
                line(10, "SCAN CANCELED");
                continue;
            }
            orbit_mailbox_tick(&mailbox);
            if (mailbox.state == ORBIT_MAILBOX_REPLY) process_reply();
            if (mailbox.state == ORBIT_MAILBOX_TIMEOUT) line(10, "REQUEST TIMED OUT");
            if (mailbox.state == ORBIT_MAILBOX_UNAVAILABLE) line(10, "BRIDGE LOST");
            continue;
        }

        if (pressed & J_A) {
            if ((capabilities & ORBIT_CAP_BLE_SCAN) && (flags & ORBIT_BLE_READY)) {
                if (orbit_mailbox_start(&mailbox, ORBIT_CMD_BLE_SCAN, 600)) {
                    line(10, "SCANNING");
                }
            } else if (mailbox.has_bridge && !capabilities) {
                orbit_mailbox_start(&mailbox, ORBIT_CMD_GET_VERSION, 240);
                line(10, "");
            } else if (capabilities & ORBIT_CAP_BLE_SCAN) {
                line(10, "BLE NOT READY");
            }
        }
    }
}
