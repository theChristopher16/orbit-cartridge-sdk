/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef APOGEE_H
#define APOGEE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    AP_W = 160, AP_H = 144, AP_SEGMENTS = 24, AP_SEGMENT = 768, AP_RIVALS = 3,
    AP_LEFT = 1, AP_RIGHT = 2, AP_THROTTLE = 4, AP_BRAKE = 8, AP_BOOST = 16,
    AP_PAD = 1, AP_BARRIER = 2, AP_GATE = 4, AP_TOWER = 8,
    AP_MAX_SPEED = 368, AP_BOOST_SPEED = 480,
    AP_PREFIX = 24, AP_SAVE_BYTES = 13, AP_CAP = 32
};

typedef struct { int8_t curve, grade, lane; uint8_t flags; } ApSection;
typedef struct {
    uint8_t id[8];
    uint16_t best;
    uint8_t best_place, laps, count;
    uint8_t wingspan, thrust_color;
    uint16_t livery[3];
    ApSection section[AP_SEGMENTS];
} ApCourse;
typedef struct { int progress, substep, lane; uint16_t finish; } ApRival;
typedef struct {
    int progress, substep, speed, lane, steer, charge;
    int countdown, clock, tick, impact, pad, place, passes;
    uint16_t best;
    uint8_t best_place;
    bool boosting, finished;
    ApRival rival[AP_RIVALS];
} ApGame;

uint16_t ap_crc(const uint8_t *bytes, size_t size);
size_t ap_package_size(const uint8_t header[4]);
bool ap_decode(ApCourse *course, const uint8_t *bytes, size_t size);
void ap_start(ApGame *game, const ApCourse *course);
void ap_step(ApGame *game, const ApCourse *course, unsigned buttons);
void ap_save(uint8_t out[AP_SAVE_BYTES], const ApGame *game, const ApCourse *course);
void ap_draw(uint16_t *pixels, const ApGame *game, const ApCourse *course, unsigned quality);
#endif
