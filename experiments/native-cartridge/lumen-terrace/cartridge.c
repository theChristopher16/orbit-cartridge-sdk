/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gb/gb.h>
#include <gb/cgb.h>
#include <gbdk/console.h>
#include <gbdk/font.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "terrace.h"
#include "payload.h"

#ifdef APOGEE_LAUNCHER
#include "apogee.h"
#define CART_PAYLOAD apogee_payload
#define CART_CAP AP_CAP
#define CART_TITLE "    APOGEE RUN"
#define CART_TAGLINE "TWO LAPS AT SATURN"
#define CART_OPEN "A START RACE"
#define CART_PREPARING "PREPARING TRACK"
#define CART_READY "TRACK READY"
#define CART_OPENING "STARTING RACE"
#define CART_ACTIVE "RACE ACTIVE"
#define CART_CLOSED "RACE CLOSED"
#define CART_CONTROLS "A GAS  UP BOOST"
#define CART_EXIT "DOWN BRAKE  B END"
#else
#define CART_PAYLOAD terrace_payload
#define CART_CAP LT_CAP
#define CART_TITLE "  LUMEN TERRACE"
#define CART_TAGLINE "WALK  WATER  GROW"
#define CART_OPEN "A OPEN GARDEN"
#define CART_PREPARING "PREPARING GARDEN"
#define CART_READY "GARDEN READY"
#define CART_OPENING "OPENING GARDEN"
#define CART_ACTIVE "TERRACE OPEN"
#define CART_CLOSED "GARDEN CLOSED"
#define CART_CONTROLS "D-PAD MOVE  A TEND"
#define CART_EXIT "B SAVE AND EXIT"
#endif

#define REG(address) (*(volatile uint8_t *)(address))
#ifdef LT_TEST_MAILBOX
#define SIGNATURE REG(0xc300)
#define COMMAND REG(0xc301)
#define REPLY REG(0xc302)
#define BUSY REG(0xc303)
#else
#define SIGNATURE REG(0xff60)
#define COMMAND REG(0xff61)
#define REPLY REG(0xff63)
#define BUSY REG(0xff65)
#endif
#ifdef APOGEE_LAUNCHER
#define FIRST_SLOT ((volatile uint8_t *)0xbf80)
#define SECOND_SLOT ((volatile uint8_t *)0xbfa0)
#else
#define FIRST_SLOT ((volatile uint8_t *)0xbfc0)
#define SECOND_SLOT ((volatile uint8_t *)0xbfe0)
#endif
#define RECORD_MARK 0xc7u
#define RECORD_LEN (LT_SAVE_BYTES + 4)
#define UPLOAD_CANCELED 0xfeu

static uint8_t payload[sizeof(CART_PAYLOAD)];
static uint8_t save_data[LT_SAVE_BYTES];
static uint8_t sequence, active_slot;
static uint8_t title_buttons;
static bool start_requested, on_title, fast_transport;

static void unlock_bridge(void)
{
#ifndef LT_TEST_MAILBOX
    SIGNATURE = 0xc7;
    SIGNATURE = 0x39;
#endif
}

static const palette_color_t palettes[] = {
    RGBHTML(0x112f2a), RGBHTML(0x28766a), RGBHTML(0x76b4a1), RGBHTML(0xffe8bd),
    RGBHTML(0x112f2a), RGBHTML(0xdf9c53), RGBHTML(0x76b4a1), RGBHTML(0xffdc74)
};
static const uint8_t accent[] = {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};

static uint16_t checksum(const uint8_t *bytes, uint16_t length)
{
    uint16_t crc = 0xffff;
    while (length--) {
        crc ^= (uint16_t)*bytes++ << 8;
        for (uint8_t bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
    }
    return crc;
}

static uint16_t read16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static void write16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void line(uint8_t y, const char *text)
{
    gotoxy(1, y);
    for (uint8_t i = 0; i < 18; ++i) {
        const char c = *text;
        putchar(c ? c : ' ');
        if (c) ++text;
    }
}

static bool matching_save(const uint8_t *record)
{
#ifdef APOGEE_LAUNCHER
    const bool valid = record[10] <= 4 && ((!read16(record + 8)) == (!record[10]));
#else
    const bool valid = record[8] < 128 && record[9] < 128 && record[10] <= 7;
#endif
    return valid && !memcmp(record, CART_PAYLOAD + 4, 8) && checksum(record, 11) == read16(record + 11);
}

static bool read_record(uint8_t *target, volatile uint8_t *source)
{
    for (uint8_t i = 0; i < RECORD_LEN; ++i) target[i] = source[i];
    return target[0] == RECORD_MARK && matching_save(target + 2) &&
        checksum(target + 1, LT_SAVE_BYTES + 1) == read16(target + RECORD_LEN - 2);
}

static void restore_progress(void)
{
    uint8_t a[RECORD_LEN], b[RECORD_LEN];
    ENABLE_RAM_MBC5;
    SWITCH_RAM_MBC5(0);
    const bool have_a = read_record(a, FIRST_SLOT);
    const bool have_b = read_record(b, SECOND_SLOT);
    DISABLE_RAM_MBC5;
    if (!have_a && !have_b) return;
    const uint8_t *latest = have_b && (!have_a || (uint8_t)(b[1] - a[1]) < 128) ? b : a;
    active_slot = latest == b;
    sequence = latest[1];
    payload[12] = latest[10];
    payload[13] = latest[11];
    payload[14] = latest[12];
    write16(payload + sizeof(payload) - 2, checksum(payload, sizeof(payload) - 2));
}

static void save_progress(void)
{
    uint8_t record[RECORD_LEN];
    record[0] = RECORD_MARK;
    record[1] = ++sequence;
    memcpy(record + 2, save_data, sizeof(save_data));
    write16(record + RECORD_LEN - 2, checksum(record + 1, LT_SAVE_BYTES + 1));
    volatile uint8_t *slot = active_slot ? FIRST_SLOT : SECOND_SLOT;
    ENABLE_RAM_MBC5;
    SWITCH_RAM_MBC5(0);
    slot[0] = 0;
    for (uint8_t i = 1; i < RECORD_LEN; ++i) slot[i] = record[i];
    slot[0] = RECORD_MARK;
    DISABLE_RAM_MBC5;
    active_slot ^= 1u;
    payload[12] = save_data[8];
    payload[13] = save_data[9];
    payload[14] = save_data[10];
    write16(payload + sizeof(payload) - 2, checksum(payload, sizeof(payload) - 2));
}

static void sample_title_buttons(void)
{
    const uint8_t held = joypad();
    if ((held & J_A) && !(title_buttons & J_A)) start_requested = true;
    title_buttons = held;
}

static uint8_t request(uint8_t op)
{
    const bool uploading = op == LT_BEGIN || op == LT_COMMIT || (op & LT_DATA);
    bool sent = false;
    const uint8_t started = (uint8_t)sys_time;
    while ((uint8_t)((uint8_t)sys_time - started) < 180) {
        if (on_title) sample_title_buttons();
        if (uploading && (title_buttons & J_B)) {
            COMMAND = 0;
#ifdef LT_TEST_MAILBOX
            BUSY = 0;
#endif
            return UPLOAD_CANCELED;
        }
        if (SIGNATURE != 0xc3u) return 0;
        if (!BUSY) {
            if (sent) {
                const uint8_t result = REPLY;
                if (result) return result;
            } else {
                COMMAND = op;
#ifdef LT_TEST_MAILBOX
                BUSY = 1;
#endif
                sent = BUSY != 0;
            }
        }
#ifndef LT_TEST_MAILBOX
        if (!fast_transport)
#endif
            vsync();
    }
    COMMAND = 0;
    return 0;
}

static uint8_t upload(void)
{
    uint8_t reply = request(LT_BEGIN);
    if (reply != 1) return reply;
    unsigned index = 0;
    uint16_t word = 0;
    uint8_t bits = 0;
    for (unsigned bit = 0; bit < sizeof(payload) * 8; bit += 7) {
        if (bits < 7 && index < sizeof(payload)) {
            word |= (uint16_t)payload[index++] << bits;
            bits += 8;
        }
        reply = request(LT_DATA | (word & 0x7f));
        if (reply != 1) return reply;
        word >>= 7;
        bits = bits < 7 ? 0 : bits - 7;
    }
    return request(LT_COMMIT);
}

static const char *prefetch(bool *ready)
{
    const uint8_t caps = request(4);
    if (!(caps & CART_CAP) || (caps & 0xc0) != 0x40) return "NEEDS ORBIT UPDATE";
    fast_transport = (caps & LT_CAP_PREFETCH) != 0;
    if (!fast_transport && !start_requested) return CART_READY;
    line(13, CART_PREPARING);
    const uint8_t uploaded = upload();
    if (uploaded != 1) {
        (void)request(LT_ABORT);
        return uploaded == UPLOAD_CANCELED ? "UPLOAD CANCELED" : "UPLOAD FAILED";
    }
    *ready = true;
    return CART_READY;
}

static const char *play(void)
{
    line(11, CART_OPENING);
    if (request(LT_LAUNCH) != 1) return "LAUNCH REFUSED";
    line(11, CART_ACTIVE);
    uint8_t status;
    do {
        for (uint8_t frame = 0; frame < 12; ++frame) vsync();
        status = request(LT_STATUS);
    } while (status == LT_REPLY_BUSY);
    if (status != LT_REPLY_SAVE) return CART_CLOSED;
    for (uint8_t n = 0; n < LT_SAVE_BYTES; ++n) {
        const uint8_t low = request((uint8_t)(LT_SAVE_FIRST + n * 2));
        const uint8_t high = request((uint8_t)(LT_SAVE_FIRST + n * 2 + 1));
        if ((low & 0xf0) != LT_REPLY_NIBBLE || (high & 0xf0) != LT_REPLY_NIBBLE) return "SAVE LINK FAILED";
        save_data[n] = (uint8_t)((low & 15) | ((high & 15) << 4));
    }
    if (!matching_save(save_data)) return "SAVE DID NOT MATCH";
    save_progress();
    (void)request(LT_ACK_SAVE);
    return "CARTRIDGE SAVED";
}

void main(void)
{
    DISPLAY_OFF;
    font_init();
    font_set(font_load(font_ibm));
    set_bkg_palette(0, 2, palettes);
    memcpy(payload, CART_PAYLOAD, sizeof(payload));
    restore_progress();
    line(3, CART_TITLE);
    line(6, CART_TAGLINE);
    line(8, CART_OPEN);
    line(16, CART_CONTROLS);
    line(17, CART_EXIT);
    set_bkg_attributes(1, 3, 18, 1, accent);
    SHOW_BKG;
    DISPLAY_ON;

    unlock_bridge();
    line(11, SIGNATURE == 0xc3u ? CART_READY : "NEEDS ORBIT");
    bool ready = false;
    bool prepare = false, bridge_seen = false;
    on_title = true;
    for (;;) {
        vsync();
        sample_title_buttons();
        if (!bridge_seen && SIGNATURE == 0xc3u) {
            bridge_seen = true;
            prepare = true;
        }
        if (prepare || (start_requested && !ready)) {
            const bool background = !start_requested;
            prepare = false;
            unlock_bridge();
            const char *result = SIGNATURE == 0xc3u ? prefetch(&ready) : "NEEDS ORBIT";
            if (!ready) start_requested = false;
            line(13, "");
            if (!ready || !background) line(11, result);
        }
        if (ready && start_requested && !(title_buttons & J_A)) {
            on_title = false;
            start_requested = false;
            const char *result = play();
            ready = false;
            prepare = fast_transport;
            on_title = true;
            line(11, result);
        }
    }
}
