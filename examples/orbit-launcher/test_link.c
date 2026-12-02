/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "orbit_link.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { ACCEPTED_COMMANDS = 18 };

static bool bridge;
static bool ready;
static bool busy;
static bool unlocked;
static uint8_t previous_key;
static uint8_t reply;
static uint8_t accepted[ACCEPTED_COMMANDS];
static uint8_t count;
static unsigned writes;
static unsigned cancellations;

uint8_t orbit_test_read(uint16_t address)
{
    switch (address) {
    case 0xFF60: return bridge && unlocked ? 0xC3u : 0xFFu;
    case 0xFF63: return reply;
    case 0xFF65: return busy;
    default: assert(false); return 0u;
    }
}

void orbit_test_write(uint16_t address, uint8_t value)
{
    ++writes;
    if (address == 0xFF60u) {
        if (previous_key == 0xC7u && value == 0x39u) unlocked = true;
        previous_key = value;
        return;
    }
    assert(address == 0xFF61u && unlocked);
    if (value == 0u) {
        ++cancellations;
        busy = false;
    } else if (ready && !busy) {
        assert(count < sizeof accepted);
        accepted[count++] = value;
        reply = 0u;
        busy = true;
    }
}

static void reset_bus(bool has_bridge, bool color)
{
    bridge = has_bridge;
    ready = true;
    busy = unlocked = false;
    previous_key = reply = count = 0u;
    writes = cancellations = 0u;
    orbit_link_open(color);
}

static void complete(uint8_t response)
{
    assert(busy);
    busy = false;
    reply = response;
    orbit_link_tick();
}

static void run_launch(uint16_t seed, uint8_t palette, const uint8_t *nibbles)
{
    reset_bus(true, true);
    assert(orbit_link_state() == ORBIT_READY);
    orbit_link_begin(seed, palette);
    assert(orbit_link_state() == ORBIT_CHECKING);
    for (uint8_t i = 0u; i < ACCEPTED_COMMANDS; ++i) {
        orbit_link_tick();
        assert(count == i + 1u);
        if (i == 0u) {
            assert(accepted[i] == 0x04u);
            complete(0x47u);
            assert(orbit_link_state() == ORBIT_UPLOADING);
        } else {
            if (i == 1u) assert(accepted[i] == 0x60u);
            if (i == 16u) assert(accepted[i] == 0x61u && orbit_link_uploaded() == ORBIT_UPLOAD_STEPS);
            if (i == 17u) assert(accepted[i] == 0x62u && orbit_link_state() == ORBIT_STARTING);
            complete(1u);
        }
    }
    assert(memcmp(accepted + 2u, nibbles, ORBIT_UPLOAD_STEPS) == 0);
    assert(orbit_link_state() == ORBIT_ACCEPTED);
    assert(cancellations == 0u);
}

int main(void)
{
    static const uint8_t dusk[] = {0x7F, 0x74, 0x72, 0x75, 0x71, 0x70, 0x7B, 0x75, 0x76, 0x71, 0x70, 0x70, 0x7F, 0x72};
    static const uint8_t dawn[] = {0x7F, 0x74, 0x72, 0x75, 0x71, 0x70, 0x73, 0x7C, 0x77, 0x7A, 0x72, 0x70, 0x73, 0x78};
    run_launch(0x165Bu, 0u, dusk);
    run_launch(0xA7C3u, 2u, dawn);

    reset_bus(false, false);
    orbit_link_begin(1u, 0u);
    assert(orbit_link_state() == ORBIT_DMG && writes == 0u);

    reset_bus(false, true);
    orbit_link_begin(1u, 0u);
    assert(orbit_link_state() == ORBIT_NO_BRIDGE && count == 0u);

    reset_bus(true, true);
    orbit_link_begin(1u, 0u);
    orbit_link_tick();
    complete(0x43u);
    assert(orbit_link_state() == ORBIT_UNSUPPORTED && count == 1u);

    reset_bus(true, true);
    orbit_link_begin(1u, 0u);
    orbit_link_tick();
    complete(0x44u);
    orbit_link_tick();
    complete(3u);
    assert(orbit_link_state() == ORBIT_REJECTED && count == 2u);

    reset_bus(true, true);
    orbit_link_begin(1u, 0u);
    ready = false;
    reply = 0x44u;
    for (unsigned i = 0u; i < 179u; ++i) orbit_link_tick();
    assert(orbit_link_state() == ORBIT_CHECKING && count == 0u);
    orbit_link_tick();
    assert(orbit_link_state() == ORBIT_TIMEOUT && count == 0u && cancellations == 1u);

    reset_bus(true, true);
    orbit_link_begin(1u, 0u);
    for (unsigned i = 0u; i < 180u; ++i) orbit_link_tick();
    assert(orbit_link_state() == ORBIT_TIMEOUT && count == 1u && !busy && cancellations == 1u);

    reset_bus(true, true);
    orbit_link_begin(1u, 0u);
    orbit_link_tick();
    orbit_link_cancel();
    orbit_link_tick();
    assert(orbit_link_state() == ORBIT_CANCELLED && count == 1u && !busy && cancellations == 1u);

    puts("Orbit link exact frame, stale reply, timeout, and cancel checks passed");
}
