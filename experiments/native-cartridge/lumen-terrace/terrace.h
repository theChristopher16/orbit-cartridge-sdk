/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef LUMEN_TERRACE_H
#define LUMEN_TERRACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    LT_WIDTH = 160, LT_HEIGHT = 144, LT_SIZE = 8, LT_UNIT = 256,
    LT_PART_MAX = 48, LT_PART_BYTES = 8, LT_ASSET_PREFIX = 80,
    LT_PAYLOAD_MAX = LT_ASSET_PREFIX + LT_PART_MAX * LT_PART_BYTES + 2,
    LT_SAVE_BYTES = 13,
    LT_CAP = 8, LT_CAP_PREFETCH = 16, LT_BEGIN = 0x64, LT_COMMIT = 0x65, LT_LAUNCH = 0x66,
    LT_STATUS = 0x67, LT_ACK_SAVE = 0x68, LT_ABORT = 0x69,
    LT_SAVE_FIRST = 0x40, LT_SAVE_LAST = LT_SAVE_FIRST + LT_SAVE_BYTES * 2 - 1,
    LT_DATA = 0x80, LT_REPLY_NIBBLE = 0x80, LT_REPLY_BUSY = 4, LT_REPLY_SAVE = 5,
    LT_UP = 1, LT_DOWN = 2, LT_LEFT = 4, LT_RIGHT = 8, LT_WATER = 16,
    LT_GRASS = 0, LT_PATH = 1, LT_GREENHOUSE = 2, LT_SOLAR = 3,
    LT_TREE = 4, LT_WATER_TILE = 5, LT_PLANTER = 6, LT_BRIDGE = 7, LT_WIND = 8
};

enum { LT_VIDEO_ECONOMY, LT_VIDEO_BALANCED, LT_VIDEO_FULL };

typedef struct {
    uint8_t quality, interval, pressure, changes;
    uint8_t lowest_quality, max_interval;
    uint16_t comfortable;
} LtVideoBudget;

typedef struct {
    uint8_t type, model;
    int8_t x, z;
    uint8_t y, width, height, depth;
} LtPart;

typedef struct {
    uint8_t id[8];
    uint8_t x, z, watered;
    uint8_t tiles[LT_SIZE * LT_SIZE];
    uint16_t colors[16];
    uint8_t count;
    LtPart parts[LT_PART_MAX];
} LtLevel;

typedef struct {
    int x, z, dx, dz, elevation;
    int camera_x, camera_z;
    unsigned tick, walk;
    uint8_t watered, last_input, heading;
} LtPlayer;

uint16_t lt_crc(const uint8_t *bytes, size_t size);
bool lt_decode(LtLevel *level, const uint8_t *payload, size_t size);
bool lt_position_valid(const LtLevel *level, uint8_t x, uint8_t z);
void lt_start(LtPlayer *player, const LtLevel *level);
void lt_step(LtPlayer *player, const LtLevel *level, uint8_t buttons);
void lt_render(uint16_t *pixels, const LtLevel *level, const LtPlayer *player);
void lt_render_quality(uint16_t *pixels, const LtLevel *level, const LtPlayer *player, unsigned quality);
void lt_video_start(LtVideoBudget *budget);
void lt_video_record(LtVideoBudget *budget, uint32_t frame_us);
#ifdef LT_PREVIEW_SCALE
void lt_render_scaled(uint16_t *pixels, const LtLevel *level, const LtPlayer *player, int scale);
#endif
void lt_save(uint8_t out[LT_SAVE_BYTES], const LtPlayer *player, const LtLevel *level);

#endif
