/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "apogee.h"
#include "payload.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint16_t pixels[AP_W * AP_H];

static void picture(const char *folder, const char *name, ApGame *game, ApCourse *course)
{
    char file[1024];
    const int length = snprintf(file, sizeof(file), "%s/%s.ppm", folder, name);
    assert(length > 0 && length < (int)sizeof(file));
    FILE *out = fopen(file, "wb");
    assert(out);
    ap_draw(pixels, game, course, 2);
    fprintf(out, "P6\n%d %d\n255\n", AP_W, AP_H);
    for (unsigned i = 0; i < AP_W * AP_H; ++i) {
        const uint16_t c = pixels[i];
        const unsigned char rgb[] = {(c >> 11) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31};
        assert(fwrite(rgb, 1, 3, out) == 3);
    }
    fclose(out);
}

static int absdiff(int a, int b) { return abs(a - b); }

static unsigned pilot(const ApGame *g, const ApCourse *course, bool boost)
{
    const int section = g->progress / AP_SEGMENT % course->count;
    const int distance = g->progress % AP_SEGMENT;
    const ApSection *upcoming = &course->section[section];
    int target = 0;
    if (distance < 420) {
        if (upcoming->flags & AP_PAD) target = upcoming->lane * 370;
        if (upcoming->flags & AP_BARRIER) target = upcoming->lane > 0 ? -250 : 250;
    }
    for (unsigned i = 0; i < AP_RIVALS; ++i) {
        const ApRival *rival = &g->rival[i];
        const int gap = rival->progress - g->progress;
        if (gap > 0 && gap < 112 && absdiff(target, rival->lane) < 205)
            target = rival->lane > 0 ? rival->lane - 365 : rival->lane + 365;
    }
    const int error = target - g->lane - g->steer;
    return AP_THROTTLE | (error > 85 ? AP_RIGHT : error < -85 ? AP_LEFT : 0) |
           (boost && g->speed > 270 ? AP_BOOST : 0);
}

static int lap_run(const char *folder, ApCourse *course, bool boost, bool frames)
{
    ApGame game;
    ap_start(&game, course);
    if (frames) picture(folder, "grid", &game, course);
    int highest = 0, hit_pads = 0, spins = 0, latest_pad = 0;
    while (!game.finished && game.clock < 4500) {
        ap_step(&game, course, pilot(&game, course, boost));
        if (game.speed > highest) highest = game.speed;
        if (game.impact == 29) ++spins;
        if (game.pad != latest_pad) { ++hit_pads; latest_pad = game.pad; }
        if (frames && game.clock == 110) picture(folder, "boost", &game, course);
        if (frames && game.clock == 302) picture(folder, "corner", &game, course);
        if (frames && game.clock == 550) picture(folder, "open-course", &game, course);
    }
    assert(game.finished && game.place <= 4 && game.passes >= 2);
    assert(game.best == game.clock && game.best_place == game.place);
    if (boost) assert(highest == AP_BOOST_SPEED && hit_pads >= 3 && game.place == 1);
    if (frames) picture(folder, "finish", &game, course);
    printf("%s completed P%d in %.2fs, peak %d km/h, %d boost pads and %d barrier hits.\n",
           boost ? "Boosted race" : "Throttle-only race", game.place, game.clock / 60., highest * 2, hit_pads, spins);
    uint8_t checkpoint[AP_SAVE_BYTES];
    ap_save(checkpoint, &game, course);
    assert(!memcmp(checkpoint, course->id, 8));
    assert((checkpoint[8] | checkpoint[9] << 8) == game.clock);
    assert(ap_crc(checkpoint, 11) == (checkpoint[11] | checkpoint[12] << 8));
    uint8_t reloaded[sizeof(apogee_payload)];
    memcpy(reloaded, apogee_payload, sizeof(reloaded));
    memcpy(reloaded + 12, checkpoint + 8, 3);
    const uint16_t crc = ap_crc(reloaded, sizeof(reloaded) - 2);
    reloaded[sizeof(reloaded) - 2] = (uint8_t)crc;
    reloaded[sizeof(reloaded) - 1] = (uint8_t)(crc >> 8);
    ApCourse copy;
    assert(ap_decode(&copy, reloaded, sizeof(reloaded)));
    assert(copy.best == game.clock && copy.best_place == game.place);
    return game.clock;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    ApCourse course;
    assert(ap_decode(&course, apogee_payload, sizeof(apogee_payload)));
    assert(!ap_decode(&course, apogee_payload, 3));
    assert(!ap_decode(&course, apogee_payload, sizeof(apogee_payload) - 1));
    ApGame game;
    ap_start(&game, &course);
    ap_draw(pixels, &game, &course, 2);
    const uint16_t stock_frame = ap_crc((const uint8_t *)pixels, sizeof(pixels));
    uint8_t repaint[sizeof(apogee_payload)];
    memcpy(repaint, apogee_payload, sizeof(repaint));
    repaint[16] = 0x3f;
    repaint[17] = 0x94;
    repaint[22] = 118;
    const uint16_t repaint_crc = ap_crc(repaint, sizeof(repaint) - 2);
    repaint[sizeof(repaint) - 2] = (uint8_t)repaint_crc;
    repaint[sizeof(repaint) - 1] = (uint8_t)(repaint_crc >> 8);
    ApCourse copy;
    assert(ap_decode(&copy, repaint, sizeof(repaint)));
    ap_draw(pixels, &game, &copy, 2);
    assert(ap_crc((const uint8_t *)pixels, sizeof(pixels)) != stock_frame);

    const int fast = lap_run(argv[1], &course, true, true);
    assert(fast + 45 < lap_run(argv[1], &course, false, false));

    ap_start(&game, &course);
    game.countdown = 0;
    for (int i = 0; i < 120; ++i) ap_step(&game, &course, AP_THROTTLE);
    assert(game.speed > 250);
    for (int i = 0; i < 40; ++i) ap_step(&game, &course, AP_BRAKE | AP_LEFT);
    assert(game.speed == 0 && game.lane < -150);
    game.progress = 5 * AP_SEGMENT + 288;
    game.lane = 740;
    game.speed = 346;
    game.impact = 0;
    ap_step(&game, &course, AP_THROTTLE);
    assert(game.impact == 29 && game.speed < 240);
    puts("Brake, steering, barrier collision, boost, finishing, and cartridge best-time round trip passed.");

    struct timespec from, to;
    clock_gettime(CLOCK_MONOTONIC, &from);
    ap_start(&game, &course);
    for (int frame = 0; frame < 1200; ++frame) {
        ap_step(&game, &course, pilot(&game, &course, true));
        ap_draw(pixels, &game, &course, 2);
    }
    clock_gettime(CLOCK_MONOTONIC, &to);
    const double ms = (to.tv_sec-from.tv_sec)*1000. + (to.tv_nsec-from.tv_nsec)/1.e6;
    printf("Host only: 1,200 frames rendered at 160 × 144 in %.1fms (%.3fms/frame).\n", ms, ms/1200.);
}
