/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "apogee.h"
#include "payload.h"

static ApCourse course;
static ApGame game;
static uint16_t pixels[AP_W * AP_H];

void *memset(void *pointer, int value, size_t n)
{
    uint8_t *p = pointer;
    for (size_t i = 0; i < n; ++i) p[i] = (uint8_t)value;
    return pointer;
}
void *memcpy(void *target, const void *source, size_t n)
{
    uint8_t *p = target;
    const uint8_t *s = source;
    for (size_t i = 0; i < n; ++i) p[i] = s[i];
    return target;
}

__attribute__((export_name("boot"))) int boot(unsigned best, unsigned place)
{
    if (!ap_decode(&course, apogee_payload, sizeof(apogee_payload))) return 0;
    if (best && best <= 65535 && place >= 1 && place <= 4) {
        course.best = (uint16_t)best;
        course.best_place = (uint8_t)place;
    }
    ap_start(&game, &course);
    return 1;
}
__attribute__((export_name("step"))) void step(unsigned buttons) { ap_step(&game, &course, buttons); }
__attribute__((export_name("draw"))) uintptr_t draw(void)
{
    ap_draw(pixels, &game, &course, 2);
    return (uintptr_t)pixels;
}
__attribute__((export_name("telemetry"))) int telemetry(int kind)
{
    switch (kind) {
        case 0: return game.speed * 2;
        case 1: return game.clock;
        case 2: return game.place;
        case 3: return game.finished;
        case 4: return game.best;
        case 5: return game.best_place;
        case 6: return game.countdown;
        case 7: return game.charge;
        case 8: return game.boosting;
        default: return 0;
    }
}
