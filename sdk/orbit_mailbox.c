/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "orbit_mailbox.h"

#define REG_SIGNATURE 0xff60u
#define REG_COMMAND 0xff61u
#define REG_FLAGS 0xff62u
#define REG_REPLY 0xff63u
#define REG_BUSY 0xff65u
#define SIGNATURE 0xc3u
#define BUSY 1u

#ifdef ORBIT_TEST_BUS
extern uint8_t orbit_test_read(uint16_t reg);
extern void orbit_test_write(uint16_t reg, uint8_t value);
#define READ(reg) orbit_test_read(reg)
#define WRITE(reg, value) orbit_test_write(reg, value)
#else
#define MMIO(reg) (*(volatile uint8_t *)(reg))
#define READ(reg) MMIO(reg)
#define WRITE(reg, value) (MMIO(reg) = (value))
#endif

bool orbit_mailbox_open(OrbitMailbox *mailbox, bool color_mode)
{
    *mailbox = (OrbitMailbox){0};
    if (color_mode) {
        WRITE(REG_SIGNATURE, 0xc7);
        WRITE(REG_SIGNATURE, 0x39);
        mailbox->has_bridge = READ(REG_SIGNATURE) == SIGNATURE;
    }
    if (!mailbox->has_bridge) mailbox->state = ORBIT_MAILBOX_UNAVAILABLE;
    return mailbox->has_bridge;
}

uint8_t orbit_mailbox_flags(const OrbitMailbox *mailbox)
{
    if (!mailbox->has_bridge || READ(REG_SIGNATURE) != SIGNATURE) return 0;
    return READ(REG_FLAGS);
}

bool orbit_mailbox_start(OrbitMailbox *mailbox, uint8_t command, uint16_t timeout_frames)
{
    if (!mailbox->has_bridge || mailbox->state == ORBIT_MAILBOX_WAITING ||
        !command || !timeout_frames) return false;

    mailbox->command = command;
    mailbox->frames_left = timeout_frames;
    mailbox->reply = 0;
    mailbox->submitted = false;
    mailbox->state = ORBIT_MAILBOX_WAITING;
    return true;
}

void orbit_mailbox_tick(OrbitMailbox *mailbox)
{
    if (mailbox->state != ORBIT_MAILBOX_WAITING) return;
    if (READ(REG_SIGNATURE) != SIGNATURE) {
        mailbox->has_bridge = false;
        mailbox->state = ORBIT_MAILBOX_UNAVAILABLE;
        return;
    }

    if (READ(REG_BUSY) != BUSY) {
        if (mailbox->submitted) {
            mailbox->reply = READ(REG_REPLY);
            if (mailbox->reply) {
                mailbox->state = ORBIT_MAILBOX_REPLY;
                return;
            }
        } else {
            WRITE(REG_COMMAND, mailbox->command);
            /* A refused write can leave a stale reply. Confirm the latch. */
            mailbox->submitted = READ(REG_BUSY) == BUSY;
        }
    }
    if (!--mailbox->frames_left) {
        orbit_mailbox_cancel(mailbox);
        mailbox->state = ORBIT_MAILBOX_TIMEOUT;
    }
}

void orbit_mailbox_cancel(OrbitMailbox *mailbox)
{
    if (mailbox->state != ORBIT_MAILBOX_WAITING) return;
    if (mailbox->submitted && READ(REG_SIGNATURE) == SIGNATURE) {
        WRITE(REG_COMMAND, 0);
    }
    mailbox->submitted = false;
    mailbox->state = ORBIT_MAILBOX_IDLE;
}

bool orbit_mailbox_value(uint8_t reply, uint8_t *value)
{
    if ((reply & 0xc0u) != 0x40u) return false;
    *value = reply & 0x3fu;
    return true;
}

bool orbit_mailbox_scan_count(uint8_t reply, uint8_t *count)
{
    if (reply < 0x80u) return false;
    *count = reply - 0x80u;
    return true;
}
