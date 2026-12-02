/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "terrace.h"

#ifdef __wasm__
void *memcpy(void *dest, const void *source, size_t n);
#else
#include <string.h>
#endif

enum { Radius = 40, MaxSpeed = 12, Acceleration = 2 };
enum { Avatar, Greenhouse, Solar, Tree, Water, Planter, Wind };
enum { Box, Roof, Panel, Crown, Bevel, Canopy, Fan };
enum { BridgeHeight = 20 };

static uint16_t little16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

uint16_t lt_crc(const uint8_t *bytes, size_t size)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
    }
    return crc;
}

static int square(int a) { return a * a; }
static int bound(int n, int low, int high) { return n < low ? low : n > high ? high : n; }

static bool can_stand(const LtLevel *level, int x, int z)
{
    const int limit = LT_SIZE * LT_UNIT;
    if (x < Radius || z < Radius || x >= limit - Radius || z >= limit - Radius) return false;
    for (int tz = (z - Radius) / LT_UNIT; tz <= (z + Radius) / LT_UNIT; ++tz) {
        for (int tx = (x - Radius) / LT_UNIT; tx <= (x + Radius) / LT_UNIT; ++tx) {
            const uint8_t tile = level->tiles[tz * LT_SIZE + tx];
            if (tile <= LT_PATH || tile == LT_BRIDGE) continue;
            const int qx = bound(x, tx * LT_UNIT, (tx + 1) * LT_UNIT);
            const int qz = bound(z, tz * LT_UNIT, (tz + 1) * LT_UNIT);
            if (square(qx - x) + square(qz - z) < square(Radius)) return false;
        }
    }
    return true;
}

bool lt_position_valid(const LtLevel *level, uint8_t x, uint8_t z)
{
    return can_stand(level, x * 16, z * 16);
}

bool lt_decode(LtLevel *level, const uint8_t *payload, size_t size)
{
    if (size < LT_ASSET_PREFIX + 2 || size > LT_PAYLOAD_MAX ||
        payload[0] != 'L' || payload[1] != 'T' || payload[2] != 1 ||
        payload[3] == 0 || payload[3] > LT_PART_MAX ||
        size != LT_ASSET_PREFIX + payload[3] * LT_PART_BYTES + 2u ||
        payload[14] > 7 || payload[15] != 0 || lt_crc(payload, size - 2) != little16(payload + size - 2))
        return false;
    uint8_t identity_bits = 0;
    for (int i = 0; i < 8; ++i) identity_bits |= payload[4 + i];
    if (identity_bits == 0) return false;

    LtLevel decoded = {.x = payload[12], .z = payload[13],
                       .watered = payload[14], .count = payload[3]};
    memcpy(decoded.id, payload + 4, sizeof(decoded.id));
    for (int i = 0; i < 16; ++i) decoded.colors[i] = little16(payload + 16 + i * 2);
    unsigned plants = 0;
    bool wind = false;
    for (int i = 0; i < LT_SIZE * LT_SIZE; ++i) {
        const uint8_t tile = (payload[48 + i / 2] >> ((i & 1) * 4)) & 15;
        if (tile > LT_WIND) return false;
        if (tile == LT_PLANTER) ++plants;
        if (tile == LT_WIND) wind = true;
        decoded.tiles[i] = tile;
    }
    if (plants != 3 || !lt_position_valid(&decoded, decoded.x, decoded.z)) return false;

    unsigned present_models = 0;
    for (unsigned i = 0; i < decoded.count; ++i) {
        const uint8_t *p = payload + LT_ASSET_PREFIX + i * LT_PART_BYTES;
        LtPart part = {.type = p[0], .model = p[1], .x = (int8_t)p[2], .y = p[3],
                       .z = (int8_t)p[4], .width = p[5], .height = p[6], .depth = p[7]};
        if ((part.type & 7) > Fan || (part.type >> 3) >= 16 || part.model > Wind ||
            part.x < -8 || part.z < -8 || part.width == 0 || part.depth == 0 ||
            part.height == 0 || part.x + part.width > 8 || part.z + part.depth > 8 ||
            part.y + part.height > 44) return false;
        present_models |= 1u << part.model;
        decoded.parts[i] = part;
    }
    const unsigned required_models = wind ? 127u : 63u;
    if ((present_models & required_models) != required_models) return false;
    *level = decoded;
    return true;
}

void lt_start(LtPlayer *player, const LtLevel *level)
{
    *player = (LtPlayer){ .x = level->x * 16, .z = level->z * 16,
                          .camera_x = (level->x * 16 + 3 * 4 * LT_UNIT) / 4,
                          .camera_z = (level->z * 16 + 3 * 4 * LT_UNIT) / 4,
                          .watered = level->watered };
    if (level->tiles[player->z / LT_UNIT * LT_SIZE + player->x / LT_UNIT] == LT_BRIDGE)
        player->elevation = BridgeHeight;
}

static int plant_at(const LtLevel *level, int index)
{
    int n = 0;
    for (int i = 0; i < LT_SIZE * LT_SIZE; ++i) {
        if (level->tiles[i] == LT_PLANTER && n++ == index) return i;
    }
    return -1;
}

static int near_seedling(const LtLevel *level, const LtPlayer *player)
{
    int nearest = -1;
    int best = square(LT_UNIT * 6 / 5);
    for (int i = 0; i < 3; ++i) {
        if (player->watered & (1u << i)) continue;
        const int tile = plant_at(level, i);
        if (tile < 0) continue;
        const int x = tile % LT_SIZE * LT_UNIT + LT_UNIT / 2;
        const int z = tile / LT_SIZE * LT_UNIT + LT_UNIT / 2;
        const int distance = square(x - player->x) + square(z - player->z);
        if (distance < best) {
            best = distance;
            nearest = i;
        }
    }
    return nearest;
}

static int approach(int value, int target, int rate)
{
    return value + bound(target - value, -rate, rate);
}

void lt_step(LtPlayer *player, const LtLevel *level, uint8_t buttons)
{
    const int vertical = !!(buttons & LT_DOWN) - !!(buttons & LT_UP);
    const int horizontal = !!(buttons & LT_RIGHT) - !!(buttons & LT_LEFT);
    const int speed = vertical && horizontal ? MaxSpeed * 7 / 10 : MaxSpeed;
    player->dx = approach(player->dx, (vertical + horizontal) * speed, Acceleration);
    player->dz = approach(player->dz, (vertical - horizontal) * speed, Acceleration);

    bool moved = false;
    if (player->dx && can_stand(level, player->x + player->dx, player->z)) {
        player->x += player->dx;
        moved = true;
    } else {
        player->dx = 0;
    }
    if (player->dz && can_stand(level, player->x, player->z + player->dz)) {
        player->z += player->dz;
        moved = true;
    } else {
        player->dz = 0;
    }
    player->walk = moved ? player->walk + 1 : 0;
    const unsigned tile = level->tiles[player->z / LT_UNIT * LT_SIZE + player->x / LT_UNIT];
    player->elevation = approach(player->elevation, tile == LT_BRIDGE ? BridgeHeight : 0, 5);
    if (moved && horizontal && !vertical) player->heading = horizontal > 0 ? 1 : 3;
    else if (moved && vertical) player->heading = vertical > 0 ? 0 : 2;
    player->tick++;
    player->camera_x = approach(player->camera_x, (player->x + 3 * 4 * LT_UNIT) / 4, 5);
    player->camera_z = approach(player->camera_z, (player->z + 3 * 4 * LT_UNIT) / 4, 5);
    if ((buttons & LT_WATER) && !(player->last_input & LT_WATER)) {
        const int plant = near_seedling(level, player);
        if (plant >= 0) player->watered |= 1u << plant;
    }
    player->last_input = buttons;
}

void lt_save(uint8_t out[LT_SAVE_BYTES], const LtPlayer *player, const LtLevel *level)
{
    memcpy(out, level->id, sizeof(level->id));
    uint8_t x = (uint8_t)((player->x + 8) / 16);
    uint8_t z = (uint8_t)((player->z + 8) / 16);
    if (!lt_position_valid(level, x, z)) {
        x = (uint8_t)(player->x / LT_UNIT * 16 + 8);
        z = (uint8_t)(player->z / LT_UNIT * 16 + 8);
    }
    out[8] = x;
    out[9] = z;
    out[10] = player->watered;
    const uint16_t crc = lt_crc(out, 11);
    out[11] = (uint8_t)crc;
    out[12] = (uint8_t)(crc >> 8);
}

void lt_video_start(LtVideoBudget *budget)
{
    *budget = (LtVideoBudget){.quality = LT_VIDEO_FULL, .interval = 1,
                             .lowest_quality = LT_VIDEO_FULL, .max_interval = 1};
}

void lt_video_record(LtVideoBudget *budget, uint32_t frame_us)
{
    const uint32_t available = (uint32_t)budget->interval * 16667u - 1400u;
    if (frame_us >= available) {
        budget->comfortable = 0;
        budget->pressure += 3;
    } else {
        if (budget->pressure) --budget->pressure;
        budget->comfortable = frame_us < 11800u ? budget->comfortable + 1 : 0;
    }
    if (budget->pressure >= 12) {
        if (budget->quality > LT_VIDEO_ECONOMY) --budget->quality;
        else if (budget->interval == 1) budget->interval = 2;
        else {
            budget->pressure = 0;
            return;
        }
    } else if (budget->comfortable >= 150) {
        if (budget->interval == 2) budget->interval = 1;
        else if (budget->quality < LT_VIDEO_FULL) ++budget->quality;
        else {
            budget->comfortable = 0;
            return;
        }
    } else {
        return;
    }
    budget->pressure = 0;
    budget->comfortable = 0;
    if (budget->changes < 255) ++budget->changes;
    if (budget->quality < budget->lowest_quality) budget->lowest_quality = budget->quality;
    if (budget->interval > budget->max_interval) budget->max_interval = budget->interval;
}

enum { Subpixel = 16 };
typedef struct { int x, y; } Point;
typedef struct { int y0, y1, x0, slope; } Edge;
typedef struct { uint16_t *pixels; int scale; unsigned quality; } Surface;
typedef struct { Surface surface; int x, z; unsigned tick; } View;

static void span(Surface surface, int y, int left, int right, uint16_t color)
{
    if ((unsigned)y >= LT_HEIGHT || left >= LT_WIDTH || right < 0 || left > right) return;
    const int scale = surface.scale;
    left = bound(left, 0, LT_WIDTH - 1) * scale;
    right = (bound(right, 0, LT_WIDTH - 1) + 1) * scale;
    for (int sy = y * scale; sy < (y + 1) * scale; ++sy) {
        uint16_t *row = surface.pixels + sy * LT_WIDTH * scale;
        for (int x = left; x < right; ++x) row[x] = color;
    }
}

static void rect(Surface surface, int x, int y, int w, int h, uint16_t color)
{
    for (int yy = y; yy < y + h; ++yy) span(surface, yy, x, x + w - 1, color);
}

static uint16_t mix(uint16_t below, uint16_t above, unsigned weight)
{
    const unsigned other = 32 - weight;
    const unsigned rb = ((below & 0xf81fu) * other + (above & 0xf81fu) * weight) >> 5;
    const unsigned g = ((below & 0x07e0u) * other + (above & 0x07e0u) * weight) >> 5;
    return (uint16_t)((rb & 0xf81fu) | (g & 0x07e0u));
}

static unsigned overlap(int x, int left, int right)
{
    const int a = x * Subpixel, b = a + Subpixel;
    const int start = a > left ? a : left;
    const int end = b < right ? b : right;
    return end > start ? (unsigned)(end - start) : 0u;
}

static void cover(Surface surface, const Point *points, unsigned count, uint16_t color, unsigned alpha)
{
    Edge edges[8];
    unsigned used = 0;
    const int width = LT_WIDTH * surface.scale;
    const int height = LT_HEIGHT * surface.scale;
    int min_y = height * Subpixel, max_y = 0;
    for (unsigned i = 0; i < count; ++i) {
        const Point here = points[i], next = points[i + 1 == count ? 0 : i + 1];
        Point a = {here.x * surface.scale, here.y * surface.scale};
        Point b = {next.x * surface.scale, next.y * surface.scale};
        if (a.y > b.y) { const Point temp = a; a = b; b = temp; }
        if (a.y == b.y) continue;
        edges[used++] = (Edge){ a.y, b.y, a.x * 256, (b.x - a.x) * 256 / (b.y - a.y) };
        if (a.y < min_y) min_y = a.y;
        if (b.y > max_y) max_y = b.y;
    }

    const int first = bound(min_y / Subpixel, 0, height);
    const int last = bound((max_y + Subpixel - 1) / Subpixel, 0, height);
    const bool single_sample = surface.quality < LT_VIDEO_FULL;
    const int samples = single_sample ? 1 : 2;
    for (int row = first; row < last; ++row) {
        int left[] = {width * Subpixel, width * Subpixel};
        int right[] = {0, 0};
        for (unsigned i = 0; i < used; ++i) {
            const Edge e = edges[i];
            for (int s = 0; s < samples; ++s) {
                const int y = row * Subpixel + (single_sample ? 8 : 4 + s * 8);
                if (y < e.y0 || y >= e.y1) continue;
                const int x = (e.x0 + (y - e.y0) * e.slope) >> 8;
                if (x < left[s]) left[s] = x;
                if (x > right[s]) right[s] = x;
            }
        }
        uint16_t *dest = surface.pixels + row * width;
        if (surface.quality == LT_VIDEO_ECONOMY) {
            const int from = bound((left[0] + 8) / Subpixel, 0, width);
            const int to = bound((right[0] + 8) / Subpixel, 0, width);
            for (int x = from; x < to; ++x) dest[x] = color;
            continue;
        }
        if (single_sample) {
            left[1] = left[0];
            right[1] = right[0];
        }
        const int lo = left[0] < left[1] ? left[0] : left[1];
        const int hi = right[0] > right[1] ? right[0] : right[1];
        if (lo >= hi || lo >= width * Subpixel || hi <= 0) continue;
        const int x0 = bound(lo / Subpixel, 0, width);
        const int x1 = bound((hi + Subpixel - 1) / Subpixel, 0, width);
        const int core_left = left[0] > left[1] ? left[0] : left[1];
        const int core_right = right[0] < right[1] ? right[0] : right[1];
        const int core0 = bound((core_left + Subpixel - 1) / Subpixel, x0, x1);
        const int core1 = bound(core_right / Subpixel, core0, x1);
        for (int x = x0; x < core0; ++x) {
            const unsigned edge = overlap(x, left[0], right[0]) + overlap(x, left[1], right[1]);
            if (edge) dest[x] = mix(dest[x], color, edge * alpha / 32);
        }
        if (alpha == 32) {
            for (int x = core0; x < core1; ++x) dest[x] = color;
        } else {
            for (int x = core0; x < core1; ++x) dest[x] = mix(dest[x], color, alpha);
        }
        for (int x = core1; x < x1; ++x) {
            const unsigned edge = overlap(x, left[0], right[0]) + overlap(x, left[1], right[1]);
            if (edge) dest[x] = mix(dest[x], color, edge * alpha / 32);
        }
    }
}

static void polygon(Surface surface, const Point *points, unsigned count, uint16_t color)
{
    cover(surface, points, count, color, 32);
}

static void tri(Surface surface, Point a, Point b, Point c, uint16_t color)
{
    const Point points[] = {a, b, c};
    polygon(surface, points, 3, color);
}

static void quad(Surface surface, Point a, Point b, Point c, Point d, uint16_t color)
{
    const Point points[] = {a, b, c, d};
    polygon(surface, points, 4, color);
}

static Point screen(int x, int y) { return (Point){x * Subpixel, y * Subpixel}; }

static Point project(View view, int x, int y, int z)
{
    const int a = x - view.x, b = z - view.z;
    return (Point){80 * Subpixel + (a - b) * 17 / (LT_UNIT / Subpixel),
                   86 * Subpixel + ((a + b) * 8 - y * 22) / (LT_UNIT / Subpixel)};
}

static uint16_t shade(uint16_t color, unsigned light)
{
    const unsigned r = ((color >> 11) * light) >> 4;
    const unsigned g = (((color >> 5) & 63) * light) >> 4;
    const unsigned b = ((color & 31) * light) >> 4;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void ring(Point out[8], View v, int x, int xx, int z, int zz, int y, int corner)
{
    const int inset_x = (xx - x) * corner / 16;
    const int inset_z = (zz - z) * corner / 16;
    out[0] = project(v, x + inset_x, y, z);
    out[1] = project(v, xx - inset_x, y, z);
    out[2] = project(v, xx, y, z + inset_z);
    out[3] = project(v, xx, y, zz - inset_z);
    out[4] = project(v, xx - inset_x, y, zz);
    out[5] = project(v, x + inset_x, y, zz);
    out[6] = project(v, x, y, zz - inset_z);
    out[7] = project(v, x, y, z + inset_z);
}

static void round_model(View v, int x, int xx, int z, int zz, int y, int yy,
                        bool canopy, uint16_t color)
{
    Point low[8], mid[8], top[8];
    const int px = (xx - x) / 5, pz = (zz - z) / 5;
    const int corner = canopy ? 5 : 3;
    ring(low, v, x + (canopy ? px : 0), xx - (canopy ? px : 0),
         z + (canopy ? pz : 0), zz - (canopy ? pz : 0), y, corner);
    ring(mid, v, x, xx, z, zz, canopy ? (y + yy) / 2 : yy - (yy - y) / 6, corner);
    ring(top, v, x + px, xx - px, z + pz, zz - pz, yy, corner);
    static const uint8_t lower[] = {9, 10, 12};
    static const uint8_t upper[] = {12, 14, 15};
    for (int i = 2; i < 5; ++i)
        quad(v.surface, mid[i], mid[i + 1], low[i + 1], low[i], shade(color, lower[i - 2]));
    for (int i = 2; i < 5; ++i)
        quad(v.surface, top[i], top[i + 1], mid[i + 1], mid[i], shade(color, upper[i - 2]));
    polygon(v.surface, top, 8, color);
}

static void turbine(View v, int x, int z, int y, int radius_x, int radius_y, uint16_t color)
{
    static const int8_t sine[24] = {
        0, 33, 64, 90, 110, 123, 127, 123, 110, 90, 64, 33,
        0, -33, -64, -90, -110, -123, -127, -123, -110, -90, -64, -33
    };
    static const int8_t profile[5][2] = {{18, -9}, {111, -18}, {123, 0}, {81, 19}, {13, 10}};
    const unsigned phase = (v.tick / (v.surface.quality == LT_VIDEO_ECONOMY ? 12 : 4)) % 24;
    for (unsigned blade = 0; blade < 3; ++blade) {
        const unsigned angle = (phase + blade * 8) % 24;
        const int cos = sine[(angle + 6) % 24], sin = sine[angle];
        Point points[5];
        for (int j = 0; j < 5; ++j) {
            const int along = profile[j][0], across = profile[j][1];
            const int bx = (along * cos - across * sin) * radius_x / 16384;
            const int by = (along * sin + across * cos) * radius_y / 16384;
            points[j] = project(v, x + bx, y + by, z);
        }
        polygon(v.surface, points, 5, shade(color, blade == 0 ? 16 : blade == 1 ? 14 : 12));
    }
}

static void draw_part(View v, LtPart part, int x, int z, int lift, uint16_t color)
{
    x += part.x * 16;
    z += part.z * 16;
    const int xx = x + part.width * 16, zz = z + part.depth * 16;
    const int y = part.y * 16 + lift, yy = y + part.height * 16;
    const unsigned kind = part.type & 7;
    if (kind == Fan) {
        turbine(v, (x + xx) / 2, (z + zz) / 2, (y + yy) / 2,
                (xx - x) / 2, (yy - y) / 2, color);
        return;
    }
    if (kind >= Bevel) {
        round_model(v, x, xx, z, zz, y, yy, kind == Canopy, color);
        return;
    }
    const int midx = (x + xx) / 2, midz = (z + zz) / 2;
    const Surface p = v.surface;
    const Point near = project(v, xx, y, zz);
    const Point left = project(v, x, y, zz);
    const Point right = project(v, xx, y, z);
    const Point back = project(v, x, y, z);
    const Point top_near = project(v, xx, yy, zz);
    const Point top_left = project(v, x, yy, zz);
    const Point top_right = project(v, xx, yy, z);
    const Point top_back = project(v, x, yy, z);
    if (kind == Roof) {
        const Point ridge_l = project(v, x, yy, midz);
        const Point ridge_r = project(v, xx, yy, midz);
        quad(p, back, right, ridge_r, ridge_l, shade(color, 12));
        tri(p, near, right, ridge_r, shade(color, 10));
        quad(p, left, near, ridge_r, ridge_l, color);
    } else if (kind == Panel) {
        quad(p, top_back, top_right, near, left, color);
        for (int i = 1; i < 4; ++i) {
            const int step = (zz - z) * i / 4;
            const int upper = yy - (yy - y) * i / 4;
            const Point a = project(v, x, upper, z + step);
            const Point b = project(v, xx, upper, z + step);
            const Point c = {b.x, b.y + 6};
            const Point d = {a.x, a.y + 6};
            quad(p, a, b, c, d, shade(0xd6d9, 12));
        }
        if (p.quality == LT_VIDEO_FULL && (part.type >> 3) == 5 && xx - x >= 64) {
            const int travel = bound((v.x - x) / 5 + (xx - x) / 2, 10, xx - x - 50);
            const int marker = x + travel;
            const Point glare[] = {
                project(v, marker, yy, z), project(v, marker + 28, yy, z),
                project(v, marker + 50, y, zz), project(v, marker + 22, y, zz)
            };
            cover(p, glare, 4, 0xbefd, 14);
        }
    } else if (kind == Crown) {
        const int middle = (y + yy) / 2;
        const Point peak = project(v, midx, yy, midz);
        const Point bottom = project(v, midx, y, midz);
        const Point a = project(v, x, middle, midz);
        const Point b = project(v, midx, middle, zz);
        const Point c = project(v, xx, middle, midz);
        const Point d = project(v, midx, middle, z);
        tri(p, peak, a, d, shade(color, 10));
        tri(p, peak, c, d, shade(color, 13));
        tri(p, a, b, bottom, shade(color, 11));
        tri(p, b, c, bottom, shade(color, 8));
        tri(p, a, b, peak, color);
        tri(p, b, c, peak, shade(color, 14));
    } else {
        quad(p, top_near, top_right, right, near, shade(color, 10));
        quad(p, top_left, top_near, near, left, shade(color, 13));
        quad(p, top_back, top_right, top_near, top_left, color);
    }
}

static void backdrop(Surface p)
{
    for (int y = 0; y < LT_HEIGHT; ++y) {
        const unsigned weight = (unsigned)bound(y, 0, 84) * 32 / 84;
        span(p, y, 0, LT_WIDTH - 1, mix(0xedf8, 0xff32, weight));
    }
    if (p.quality == LT_VIDEO_FULL) {
        static const uint8_t halo_steps[] = {0, 11, 8, 6, 4, 3, 2, 1};
        for (int dy = -23; dy <= 23; ++dy) {
            const unsigned row = (unsigned)(26 + dy);
            const int radius = 23 - (dy < 0 ? -dy : dy) / 2;
            const int scale = p.scale;
            for (int py = 0; py < scale; ++py) {
                uint16_t *line = p.pixels + (row * scale + py) * (unsigned)(LT_WIDTH * scale);
                for (int dx = -radius; dx <= radius; ++dx) {
                    const unsigned distance = (unsigned)(square(dx) + square(dy));
                    const unsigned ring = distance / 84;
                    if (ring >= sizeof(halo_steps) || halo_steps[ring] == 0) continue;
                    for (int sx = 0; sx < scale; ++sx) {
                        uint16_t *pixel = line + (127 + dx) * scale + sx;
                        *pixel = mix(*pixel, 0xffa9, halo_steps[ring]);
                    }
                }
            }
        }
    }
    for (int sy = -11; sy <= 11; ++sy) {
        int size = 0;
        while (square(size + 1) + square(sy) <= 121) ++size;
        span(p, 26 + sy, 127 - size, 127 + size, 0xff6d);
    }
    rect(p, 13, 31, 26, 2, 0xffbd);
    rect(p, 20, 29, 9, 2, 0xffbd);
    rect(p, 85, 38, 25, 1, 0xffbd);
    tri(p, screen(-22, 99), screen(41, 51), screen(117, 97), 0xad16);
    tri(p, screen(44, 105), screen(116, 58), screen(173, 98), 0xb5b5);
    tri(p, screen(-31, 120), screen(37, 72), screen(130, 117), 0x7bd0);
    tri(p, screen(49, 124), screen(140, 74), screen(196, 118), 0x9551);
    rect(p, 0, 111, 160, 33, 0x9551);
}

static bool wet(unsigned tile)
{
    return tile == LT_WATER_TILE || tile == LT_BRIDGE;
}

static bool canal_cell(const LtLevel *level, int x, int z)
{
    const int base = z * LT_SIZE + x;
    const unsigned tile = level->tiles[base];
    if (tile == LT_BRIDGE) return true;
    return tile == LT_WATER_TILE &&
        ((x > 0 && wet(level->tiles[base - 1])) ||
         (x < LT_SIZE - 1 && wet(level->tiles[base + 1])) ||
         (z > 0 && wet(level->tiles[base - LT_SIZE])) ||
         (z < LT_SIZE - 1 && wet(level->tiles[base + LT_SIZE])));
}

static void plane(View v, int x, int z, int xx, int zz, int y, uint16_t color)
{
    quad(v.surface, project(v, x, y, z), project(v, xx, y, z),
         project(v, xx, y, zz), project(v, x, y, zz), color);
}

static void canal(View v, const LtLevel *level, int x, int z, unsigned type)
{
    const int a = x * LT_UNIT, b = z * LT_UNIT;
    const int c = a + LT_UNIT, d = b + LT_UNIT;
    const uint16_t deep = level->colors[3], water = level->colors[6], stone = level->colors[2];
    plane(v, a, b, c, d, -5, ((z + x) & 1) ? deep : mix(deep, water, 5));
    if (x == 0 || !wet(level->tiles[z * LT_SIZE + x - 1])) plane(v, a, b, a + 17, d, -3, stone);
    if (x == LT_SIZE - 1 || !wet(level->tiles[z * LT_SIZE + x + 1])) plane(v, c - 17, b, c, d, -3, stone);
    if (z == 0 || !wet(level->tiles[(z - 1) * LT_SIZE + x])) plane(v, a, b, c, b + 17, -3, stone);
    if (z == LT_SIZE - 1 || !wet(level->tiles[(z + 1) * LT_SIZE + x])) plane(v, a, d - 17, c, d, -3, stone);
    if (type == LT_BRIDGE) {
        plane(v, a, b + 8, c, d - 8, BridgeHeight, level->colors[14]);
        for (int i = 0; i < 4; ++i) {
            const uint16_t board = shade(level->colors[2], 11 + (i + x) % 3);
            plane(v, a + i * 64 + 3, b + 10, a + (i + 1) * 64 - 3, d - 10, BridgeHeight + 1, board);
        }
        return;
    }
    const int phase = v.surface.quality ? (int)((v.tick / 3 + 15 * x + 9 * z) % 49) : 24;
    plane(v, a + 23 + phase, b + 61, a + 102 + phase, b + 68, -3, mix(deep, water, 19));
    plane(v, a + 99 - phase, b + 171, a + 190 - phase, b + 176, -3, water);
    if (v.surface.quality == LT_VIDEO_FULL) {
        const Point glints[] = {
            project(v, a + 72, -2, b + 86), project(v, a + 151, -2, b + 86),
            project(v, a + 226, -2, b + 166), project(v, a + 159, -2, b + 166),
        };
        cover(v.surface, glints, 4, level->colors[4], 5);
    }
}

static void ground(View v, const LtLevel *level, int x, int z)
{
    const int i = z * LT_SIZE + x;
    const int a = x * LT_UNIT, b = z * LT_UNIT;
    const int c = a + LT_UNIT, d = b + LT_UNIT;
    const Point top = project(v, a, 0, b), right = project(v, c, 0, b);
    const Point bottom = project(v, c, 0, d), left = project(v, a, 0, d);
    if (x == LT_SIZE - 1)
        quad(v.surface, right, bottom, project(v, c, -130, d), project(v, c, -130, b), 0x634b);
    if (z == LT_SIZE - 1)
        quad(v.surface, left, bottom, project(v, c, -130, d), project(v, a, -130, d), 0xa4d0);
    const unsigned tile = level->tiles[i];
    if (canal_cell(level, x, z)) {
        canal(v, level, x, z, tile);
        return;
    }
    const uint16_t color = level->colors[tile == LT_PATH ? 0 : 1];
    quad(v.surface, top, right, bottom, left, ((x + z) & 1) ? color : shade(color, 15));
    if (tile == LT_PATH) {
        const Point a1 = project(v, a + 12, 1, b + 16);
        const Point b1 = project(v, c - 14, 1, b + 16);
        const Point c1 = project(v, c - 14, 1, d - 16);
        const Point d1 = project(v, a + 12, 1, d - 16);
        quad(v.surface, a1, b1, c1, d1, level->colors[((i * 7) % 5 == 0) ? 15 : 2]);
    } else if (tile == LT_GRASS) {
        const Point tuft = project(v, a + 36 + (i * 19) % 112, 0, b + (i * 13) % 156);
        rect(v.surface, tuft.x / Subpixel, tuft.y / Subpixel, 2, 1, level->colors[8]);
        if (v.surface.quality == LT_VIDEO_FULL) {
            const int g = x * 19 + z * 11;
            const Point blade = project(v, a + 32 + (g * 7) % 168, 0, b + 45 + g % 148);
            const int dx = blade.x / Subpixel, dy = blade.y / Subpixel;
            rect(v.surface, dx + 1, dy, 1, 2, 0x7caa);
            rect(v.surface, dx, dy + 1, 3, 1, 0x8d0b);
            if ((g % 5) == 0) rect(v.surface, dx + 1, dy - 1, 1, 1, 0xef89);
        }
    }
}

static void cast_shadow(View v, int x, int z, unsigned type)
{
    const int field = LT_SIZE * LT_UNIT;
    const int reach = type == LT_TREE ? 205 : type == LT_GREENHOUSE ? 144 : 119;
    const int radius = type == LT_SOLAR ? 45 : 86;
    const int x0 = bound(x - radius, 0, field), x1 = bound(x + radius, 0, field);
    const int z0 = bound(z - radius, 0, field), z1 = bound(z + radius, 0, field);
    const int dx = reach / 2 + (int)((v.tick / 48) % 16);
    const Point core[] = {
        project(v, x0, 0, z0), project(v, x1, 0, z0),
        project(v, bound(x1 + dx, 0, field), 0, bound(z1 + reach, 0, field)),
        project(v, bound(x0 + dx, 0, field), 0, bound(z1 + reach, 0, field)),
    };
    cover(v.surface, core, 4, 0x3930, 10);
}

static void glass_shine(View v, const LtPart *part, int cx, int cz)
{
    const int x = cx + part->x * 16;
    const int xx = x + part->width * 16;
    const int y = part->y * 16;
    const int yy = y + part->height * 16;
    const int z = cz + (part->z + part->depth) * 16;
    const Point reflection[] = {
        project(v, x + (xx - x) / 5, y, z),
        project(v, x + (xx - x) / 3, y, z),
        project(v, x + (xx - x) * 4 / 5, yy, z),
        project(v, x + (xx - x) * 2 / 3, yy, z),
    };
    cover(v.surface, reflection, 4, 0xfffe, 18);
}

static LtPart turn(LtPart part, unsigned heading)
{
    for (unsigned step = 0; step < heading; ++step) {
        const int8_t z = -(part.x + part.width);
        part.x = part.z;
        part.z = z;
        const uint8_t width = part.width;
        part.width = part.depth;
        part.depth = width;
    }
    return part;
}

static void model(View v, const LtLevel *level, unsigned id, int x, int z,
                  const LtPlayer *actor, bool grown)
{
    const int base_y = actor ? actor->elevation : 0;
    const Point feet = project(v, x, base_y, z);
    const int width = id == Avatar ? 7 : 10;
    const int fx = feet.x / Subpixel, fy = feet.y / Subpixel;
    if ((unsigned)fy < LT_HEIGHT - 3) {
        const int left = bound(fx - width, 0, LT_WIDTH - 1);
        const int right = bound(fx + width, 0, LT_WIDTH - 1);
        const int scale = v.surface.scale;
        const int stride = LT_WIDTH * scale;
        for (int yy = 0; yy < 2 * scale; ++yy) {
            const int inset = yy >= scale ? 2 * scale : 0;
            uint16_t *row = v.surface.pixels + ((fy + 1) * scale + yy) * stride;
            for (int xx = left * scale + inset; xx < (right + 1) * scale - inset; ++xx)
                row[xx] = mix(row[xx], 0x292a, yy < scale ? 12 : 6);
        }
    }
    for (unsigned i = 0; i < level->count; ++i) {
        LtPart part = level->parts[i];
        if (part.model != id) continue;
        int lift = base_y;
        if (actor) {
            if (actor->walk) {
                const int phase = (actor->walk / 6) & 1;
                if (part.y == 0) part.z += (part.x < 0) == phase ? 1 : -1;
                else lift += phase * 8;
            }
            part = turn(part, actor->heading);
        }
        if (grown && part.y >= 4) { part.height += 3; part.type = 12u << 3 | Crown; }
        draw_part(v, part, x, z, lift, level->colors[part.type >> 3]);
        if (id == Greenhouse && v.surface.quality == LT_VIDEO_FULL && (part.type >> 3) == 4)
            glass_shine(v, &part, x, z);
    }
    if (id == Water) {
        const int motion = v.surface.quality ? (int)((v.tick / 3 + x / 17) % 32) : 0;
        quad(v.surface, project(v, x - 68, 49, z - 56 + motion), project(v, x + 68, 49, z - 56 + motion),
             project(v, x + 68, 49, z - 43 + motion), project(v, x - 68, 49, z - 43 + motion), level->colors[4]);
        quad(v.surface, project(v, x - 32, 49, z + 18 + motion), project(v, x + 56, 49, z + 18 + motion),
             project(v, x + 56, 49, z + 32 + motion), project(v, x - 32, 49, z + 32 + motion), level->colors[4]);
    }
}

static void bridge_rails(View v, const LtLevel *level, int x, int z)
{
    const int a = x * LT_UNIT, b = z * LT_UNIT;
    const int c = a + LT_UNIT, d = b + LT_UNIT;
    const int from = BridgeHeight, mid = from + 56, high = mid + 13;
    const uint16_t wood = level->colors[14], top = level->colors[13];
    const int sides[] = {b + 11, d - 11};
    for (int s = 0; s < 2; ++s) {
        const int zz = sides[s];
        for (int n = 0; n < 2; ++n) {
            const int at = a + (n ? 238 : 14);
            quad(v.surface, project(v, at, from, zz), project(v, at + 12, from, zz),
                 project(v, at + 12, high, zz), project(v, at, high, zz), wood);
        }
        quad(v.surface, project(v, a, mid, zz), project(v, c, mid, zz),
             project(v, c, high, zz), project(v, a, high, zz), top);
    }
}

static void garden_marker(View v, const LtLevel *level, int plant, unsigned tick)
{
    const int tile = plant_at(level, plant);
    if (tile < 0) return;
    const Point dot = project(v, (tile % LT_SIZE * 2 + 1) * LT_UNIT / 2, 232 + (tick / 8 & 3) * 7,
                              (tile / LT_SIZE * 2 + 1) * LT_UNIT / 2);
    const int x = dot.x / Subpixel, y = dot.y / Subpixel;
    tri(v.surface, screen(x - 5, y - 3), screen(x + 6, y - 3), screen(x, y + 4), 0x3426);
    tri(v.surface, screen(x - 4, y - 2), screen(x + 5, y - 2), screen(x, y + 3), 0xffb1);
}

static void render_target(Surface surface, const LtLevel *level, const LtPlayer *player)
{
    const View view = {surface, player->camera_x, player->camera_z, player->tick};
    backdrop(surface);
    for (int z = 0; z < LT_SIZE; ++z)
        for (int x = 0; x < LT_SIZE; ++x) ground(view, level, x, z);

    if (surface.quality == LT_VIDEO_FULL) {
        for (int z = 0; z < LT_SIZE; ++z) {
            for (int x = 0; x < LT_SIZE; ++x) {
                const unsigned tile = level->tiles[z * LT_SIZE + x];
                if ((tile >= LT_GREENHOUSE && tile <= LT_TREE) || tile == LT_WIND)
                    cast_shadow(view, x * LT_UNIT + LT_UNIT / 2, z * LT_UNIT + LT_UNIT / 2, tile);
            }
        }
    }

    const int player_depth = player->x + player->z;
    bool shown = false;
    for (int sum = 0; sum <= 2 * (LT_SIZE - 1); ++sum) {
        if (!shown && player_depth < (sum + 1) * LT_UNIT) {
            model(view, level, Avatar, player->x, player->z, player, false);
            shown = true;
        }
        for (int z = 0; z < LT_SIZE; ++z) {
            const int x = sum - z;
            if ((unsigned)x >= LT_SIZE) continue;
            const int tile = z * LT_SIZE + x;
            const unsigned type = level->tiles[tile];
            if (type < LT_GREENHOUSE) continue;
            if (type == LT_BRIDGE) {
                bridge_rails(view, level, x, z);
                continue;
            }
            if (type == LT_WATER_TILE && canal_cell(level, x, z)) continue;
            bool grown = false;
            if (type == LT_PLANTER) {
                for (int i = 0; i < 3; ++i)
                    if ((player->watered & (1u << i)) && plant_at(level, i) == tile) grown = true;
            }
            const unsigned mesh = type == LT_WIND ? Wind : type - 1;
            model(view, level, mesh, x * LT_UNIT + LT_UNIT / 2, z * LT_UNIT + LT_UNIT / 2, NULL, grown);
        }
    }
    if (!shown) model(view, level, Avatar, player->x, player->z, player, false);

    const int nearest = near_seedling(level, player);
    if (nearest >= 0) garden_marker(view, level, nearest, player->tick);
    rect(surface, 4, 5, 31, 10, 0x2aa7);
    for (int i = 0; i < 3; ++i) {
        const int x = 8 + i * 9;
        const uint16_t leaf = player->watered & (1u << i) ? 0xff0c : 0x7ce8;
        rect(surface, x + 2, 8, 2, 5, leaf);
        rect(surface, x, 8, 2, 2, leaf);
        rect(surface, x + 4, 7, 2, 3, leaf);
    }
}

void lt_render(uint16_t *pixels, const LtLevel *level, const LtPlayer *player)
{
    lt_render_quality(pixels, level, player, LT_VIDEO_FULL);
}

void lt_render_quality(uint16_t *pixels, const LtLevel *level, const LtPlayer *player, unsigned quality)
{
    render_target((Surface){pixels, 1, quality}, level, player);
}

#ifdef LT_PREVIEW_SCALE
void lt_render_scaled(uint16_t *pixels, const LtLevel *level, const LtPlayer *player, int scale)
{
    if (scale >= 1 && scale <= 3)
        render_target((Surface){pixels, scale, LT_VIDEO_FULL}, level, player);
}
#endif
