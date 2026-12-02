/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gb/gb.h>
#include <gb/cgb.h>
#include <gbdk/console.h>
#include <gbdk/font.h>
#include <stdio.h>

#include "orbit_link.h"

enum { SCENE_COUNT = 2, CONTENT_WIDTH = 18 };

static const struct {
    const char *name;
    uint16_t seed;
    uint8_t palette;
} scenes[SCENE_COUNT] = {
    {"DUSK RUN", 0x165Bu, 0u},
    {"SIGNAL DAWN", 0xA7C3u, 2u}
};

static const palette_color_t colors[] = {
    RGBHTML(0x191410), RGBHTML(0x403028), RGBHTML(0x987868), RGBHTML(0xFDECD0),
    RGBHTML(0xEB8174), RGBHTML(0xB86050), RGBHTML(0x683830), RGBHTML(0x191410),
    RGBHTML(0x191410), RGBHTML(0x403028), RGBHTML(0x987868), RGBHTML(0xEB8174)
};
static const uint8_t plain[CONTENT_WIDTH] = {0};
static const uint8_t coral[CONTENT_WIDTH] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};
static const uint8_t accent[CONTENT_WIDTH] = {
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2
};

static bool use_color;
static uint8_t chosen;

static void line(uint8_t y, const char *text)
{
    gotoxy(1, y);
    for (uint8_t i = 0u; i < CONTENT_WIDTH; ++i) {
        const char c = *text;
        putchar(c ? c : ' ');
        if (c) ++text;
    }
}

static void draw_choices(void)
{
    for (uint8_t i = 0u; i < SCENE_COUNT; ++i) {
        const uint8_t y = 7u + i;
        line(y, i == chosen ? ">" : " ");
        gotoxy(3, y);
        printf("%s", scenes[i].name);
        if (use_color) set_bkg_attributes(1u, y, CONTENT_WIDTH, 1u, i == chosen ? coral : plain);
    }
}

static void draw_status(OrbitLinkState state, uint8_t uploaded)
{
    const char *message;
    const char *detail = "";
    switch (state) {
    case ORBIT_DMG:
        message = "GAME BOY MODE";
        detail = "ORBIT REQUIRED";
        break;
    case ORBIT_NO_BRIDGE:
        message = "NO ORBIT BRIDGE";
        detail = "ORBIT REQUIRED";
        break;
    case ORBIT_READY:
        message = "BRIDGE DETECTED";
        break;
    case ORBIT_CHECKING:
        message = "CHECKING FIRMWARE";
        break;
    case ORBIT_UPLOADING:
        message = "SENDING SCENE";
        break;
    case ORBIT_STARTING:
        message = "REQUESTING LAUNCH";
        break;
    case ORBIT_ACCEPTED:
        message = "LAUNCH ACCEPTED";
        break;
    case ORBIT_UNSUPPORTED:
        message = "DEMO NOT SUPPORTED";
        detail = "UPDATE ORBIT";
        break;
    case ORBIT_REJECTED:
        message = "SCENE REJECTED";
        detail = "A / START TO RETRY";
        break;
    case ORBIT_TIMEOUT:
        message = "LINK TIMED OUT";
        detail = "A / START TO RETRY";
        break;
    default:
        message = "CANCELLED";
        break;
    }
    line(14u, message);
    line(15u, detail);
    if (state == ORBIT_UPLOADING) {
        gotoxy(1, 15u);
        printf("%u / %u", (unsigned)uploaded, (unsigned)ORBIT_UPLOAD_STEPS);
    }
}

static void draw_panel(void)
{
    font_init();
    font_set(font_load(font_ibm));
    if (use_color) {
        set_bkg_palette(0u, 3u, colors);
        set_bkg_attributes(1u, 1u, CONTENT_WIDTH, 1u, accent);
        set_bkg_attributes(1u, 13u, CONTENT_WIDTH, 1u, accent);
    }
    line(1u, "CHROMATIC ORBIT");
    line(3u, "ESP32 SCENE DEMO");
    line(5u, "CHOOSE A SCENE");
    line(10u, "A / START  LAUNCH");
    line(11u, "B          CANCEL");
    line(13u, "CARTRIDGE LINK");
    draw_choices();
    SHOW_BKG;
    DISPLAY_ON;
}

void main(void)
{
    use_color = DEVICE_SUPPORTS_COLOR;
    orbit_link_open(use_color);
    draw_panel();
    OrbitLinkState shown = orbit_link_state();
    uint8_t shown_progress = 0u;
    uint8_t prior_buttons = 0u;
    draw_status(shown, shown_progress);

    for (;;) {
        vsync();
        const uint8_t held = joypad();
        const uint8_t pressed = held & (uint8_t)~prior_buttons;
        prior_buttons = held;

        const OrbitLinkState before = orbit_link_state();
        const bool busy = before == ORBIT_CHECKING || before == ORBIT_UPLOADING || before == ORBIT_STARTING;
        if (pressed & J_B) {
            orbit_link_cancel();
        } else if (!busy) {
            if (pressed & (J_DOWN | J_RIGHT | J_UP | J_LEFT)) {
                chosen ^= 1u;
                draw_choices();
            }
            if (pressed & (J_A | J_START)) orbit_link_begin(scenes[chosen].seed, scenes[chosen].palette);
        }
        orbit_link_tick();

        const OrbitLinkState current = orbit_link_state();
        const uint8_t progress = orbit_link_uploaded();
        if (current != shown || (current == ORBIT_UPLOADING && progress != shown_progress)) {
            draw_status(current, progress);
            shown = current;
            shown_progress = progress;
        }
    }
}
