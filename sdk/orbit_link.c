/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "orbit_link.h"

#define REG_SIGNATURE 0xFF60u
#define REG_COMMAND 0xFF61u
#define REG_REPLY 0xFF63u
#define REG_BUSY 0xFF65u

enum {
    KEY_FIRST = 0xC7u,
    KEY_SECOND = 0x39u,
    SIGNATURE = 0xC3u,
    BUSY = 1u,
    CMD_CANCEL = 0u,
    CMD_CAPABILITIES = 0x04u,
    REPLY_CAPABILITIES = 0x40u,
    REPLY_VALUE_MASK = 0x3Fu,
    CAP_DEMO = 0x04u,
    CMD_BEGIN = 0x60u,
    CMD_COMMIT = 0x61u,
    CMD_LAUNCH = 0x62u,
    CMD_NIBBLE = 0x70u,
    REPLY_OK = 1u,
    OP_TIMEOUT_FRAMES = 180u
};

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

static OrbitLinkState state;
static bool color_capable;
static bool issued;
static uint8_t pending;
static uint8_t waited;
static uint8_t uploaded;
static uint8_t descriptor[ORBIT_DESCRIPTOR_BYTES];

static bool has_bridge(void)
{
    return color_capable && READ(REG_SIGNATURE) == SIGNATURE;
}

static void queue(uint8_t command)
{
    pending = command;
    issued = false;
    waited = 0u;
}

static void finish(OrbitLinkState result)
{
    state = result;
    queue(CMD_CANCEL);
}

static uint8_t checksum(void)
{
    uint8_t crc = 0u;
    for (uint8_t i = 0u; i < ORBIT_DESCRIPTOR_BYTES - 1u; ++i) {
        crc ^= descriptor[i];
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1u) ^ 0x07u) : (uint8_t)(crc << 1u);
        }
    }
    return crc;
}

static void send_nibble(void)
{
    const uint8_t byte = descriptor[uploaded >> 1u];
    const uint8_t nibble = (uploaded & 1u) ? (byte >> 4u) : (byte & 0x0Fu);
    queue(CMD_NIBBLE | nibble);
}

static void acknowledge(uint8_t reply)
{
    if (pending == CMD_CAPABILITIES) {
        if ((reply & (uint8_t)~REPLY_VALUE_MASK) != REPLY_CAPABILITIES || !(reply & CAP_DEMO)) {
            finish(ORBIT_UNSUPPORTED);
            return;
        }
        state = ORBIT_UPLOADING;
        queue(CMD_BEGIN);
        return;
    }
    if (reply != REPLY_OK) {
        finish(ORBIT_REJECTED);
        return;
    }
    switch (pending) {
    case CMD_BEGIN:
        send_nibble();
        return;
    case CMD_COMMIT:
        state = ORBIT_STARTING;
        queue(CMD_LAUNCH);
        return;
    case CMD_LAUNCH:
        finish(ORBIT_ACCEPTED);
        return;
    default:
        ++uploaded;
        if (uploaded == ORBIT_UPLOAD_STEPS) {
            queue(CMD_COMMIT);
        } else {
            send_nibble();
        }
        return;
    }
}

void orbit_link_open(bool color_hardware)
{
    color_capable = color_hardware;
    if (!color_capable) {
        finish(ORBIT_DMG);
        return;
    }
    WRITE(REG_SIGNATURE, KEY_FIRST);
    WRITE(REG_SIGNATURE, KEY_SECOND);
    finish(has_bridge() ? ORBIT_READY : ORBIT_NO_BRIDGE);
}

void orbit_link_begin(uint16_t seed, uint8_t palette)
{
    if (pending != CMD_CANCEL) return;
    orbit_link_open(color_capable);
    if (state != ORBIT_READY) return;
    if (seed == 0u || palette > 2u) {
        finish(ORBIT_REJECTED);
        return;
    }

    descriptor[0] = 0x4Fu;
    descriptor[1] = 0x52u;
    descriptor[2] = 1u;
    descriptor[3] = (uint8_t)seed;
    descriptor[4] = (uint8_t)(seed >> 8u);
    descriptor[5] = palette;
    descriptor[6] = checksum();
    uploaded = 0u;
    state = ORBIT_CHECKING;
    queue(CMD_CAPABILITIES);
}

void orbit_link_tick(void)
{
    if (pending == CMD_CANCEL) return;
    if (!has_bridge()) {
        finish(ORBIT_NO_BRIDGE);
        return;
    }

    const bool busy = READ(REG_BUSY) == BUSY;
    if (issued && !busy) {
        const uint8_t reply = READ(REG_REPLY);
        if (reply != 0u) {
            acknowledge(reply);
            return;
        }
    } else if (!issued && !busy) {
        WRITE(REG_COMMAND, pending);
        /* Fast FPGA readback precedes any UART response from the host. A
         * refused write can leave a prior reply in FF63 while FF65 stays idle. */
        issued = READ(REG_BUSY) == BUSY;
    }
    if (++waited == OP_TIMEOUT_FRAMES) {
        WRITE(REG_COMMAND, CMD_CANCEL);
        finish(ORBIT_TIMEOUT);
    }
}

void orbit_link_cancel(void)
{
    if (pending == CMD_CANCEL) return;
    if (has_bridge()) WRITE(REG_COMMAND, CMD_CANCEL);
    finish(ORBIT_CANCELLED);
}

OrbitLinkState orbit_link_state(void)
{
    return state;
}

uint8_t orbit_link_uploaded(void)
{
    return uploaded;
}
