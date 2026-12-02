/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "apogee.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 248) << 8) | (((g) & 252) << 3) | ((b) >> 3)))
#include "craft_mesh.h"
#define CREAM RGB(251, 239, 209)
#define INK RGB(9, 13, 29)
#define CYAN RGB(133, 250, 240)
#define RED RGB(251, 101, 78)
#define AMBER RGB(255, 187, 96)

static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }
static int clamp(int value, int low, int high) { return min(max(value, low), high); }
static int ab(int value) { return value < 0 ? -value : value; }
static int approach(int value, int desired, int amount)
{
    return value < desired ? min(value + amount, desired) : max(value - amount, desired);
}
static int wave(unsigned value)
{
    const int n = (int)(value & 255u);
    return n < 128 ? n - 64 : 192 - n;
}
static int track_size(const ApCourse *course) { return course->count * AP_SEGMENT; }
static const ApSection *section_at(const ApCourse *course, int distance)
{
    return &course->section[(distance / AP_SEGMENT) % course->count];
}
static int curve_at(const ApCourse *course, int distance)
{
    const int t = distance % AP_SEGMENT;
    const int a = section_at(course, distance)->curve;
    const int b = section_at(course, distance + AP_SEGMENT)->curve;
    return a + (b - a) * t / AP_SEGMENT;
}

uint16_t ap_crc(const uint8_t *bytes, size_t size)
{
    uint16_t crc = 0xffff;
    while (size--) {
        crc ^= (uint16_t)*bytes++ << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
    }
    return crc;
}

size_t ap_package_size(const uint8_t header[4])
{
    if (header[0] != 'A' || header[1] != 'P' || header[2] != 1 ||
        header[3] < 8 || header[3] > AP_SEGMENTS) return 0;
    return AP_PREFIX + header[3] * 4u + 2u;
}

bool ap_decode(ApCourse *course, const uint8_t *bytes, size_t size)
{
    if (size < AP_PREFIX + 2 || size != ap_package_size(bytes) ||
        ap_crc(bytes, size - 2) != (uint16_t)(bytes[size - 2] | bytes[size - 1] << 8)) return false;
    ApCourse decoded = {.count = bytes[3], .best = (uint16_t)(bytes[12] | bytes[13] << 8),
                       .best_place = bytes[14], .laps = bytes[15],
                       .wingspan = bytes[22], .thrust_color = bytes[23]};
    if (!decoded.laps || decoded.laps > 3 || decoded.best_place > 4 ||
        ((!decoded.best) != (!decoded.best_place)) ||
        decoded.wingspan < 80 || decoded.wingspan > 120 || decoded.thrust_color > 2) return false;
    for (unsigned i = 0; i < 8; ++i) decoded.id[i] = bytes[4 + i];
    for (unsigned i = 0; i < 3; ++i)
        decoded.livery[i] = (uint16_t)(bytes[16 + 2*i] | bytes[17 + 2*i] << 8);
    bool has_pad = false;
    for (unsigned i = 0; i < decoded.count; ++i) {
        const uint8_t *p = bytes + AP_PREFIX + i * 4;
        ApSection s = {(int8_t)p[0], (int8_t)p[1], (int8_t)p[2], p[3]};
        if (ab(s.curve) > 64 || ab(s.grade) > 12 || ab(s.lane) > 2 || s.flags > 15 ||
            (s.flags & (AP_PAD | AP_BARRIER)) == (AP_PAD | AP_BARRIER)) return false;
        has_pad |= (s.flags & AP_PAD) != 0;
        decoded.section[i] = s;
    }
    if (!has_pad) return false;
    *course = decoded;
    return true;
}

void ap_start(ApGame *g, const ApCourse *course)
{
    *g = (ApGame){.charge = 78, .countdown = 150, .best = course->best,
                  .best_place = course->best_place, .place = 4,
                  .rival = {{.progress = 234, .lane = -475},
                            {.progress = 412, .lane = 400},
                            {.progress = 580, .lane = -85}}};
}

void ap_step(ApGame *g, const ApCourse *course, unsigned buttons)
{
    g->tick = (g->tick + 1) & 65535;
    if (g->countdown) { --g->countdown; return; }
    if (g->finished) return;
    if (g->clock <= UINT16_MAX) ++g->clock;
    if (g->impact) --g->impact;

    const int turn = !!(buttons & AP_RIGHT) - !!(buttons & AP_LEFT);
    const bool brake = buttons & AP_BRAKE;
    g->boosting = !brake && (buttons & AP_BOOST) && g->charge > 0 && g->speed > 125;
    if (g->boosting) --g->charge;
    else if (g->tick % 8 == 0) g->charge = min(100, g->charge + 1);
    if (brake) g->speed = max(0, g->speed - 12);
    else if (g->boosting) g->speed = approach(g->speed, AP_BOOST_SPEED, 11);
    else if (buttons & AP_THROTTLE) g->speed = approach(g->speed, AP_MAX_SPEED, 6);
    else g->speed = approach(g->speed, g->speed > 96 ? 96 : 0, 3);

    const int curve = curve_at(course, g->progress);
    g->steer = approach(g->steer, turn * (brake ? 44 : 37), turn ? 7 : 8);
    g->lane += g->steer * (g->speed + 95) / 410 - curve * g->speed / 1150;
    if (ab(g->lane) > 910) {
        g->speed = max(0, g->speed - (ab(g->lane) > 1120 ? 12 : 3));
        if (ab(g->lane) > 1130 && !g->impact) g->impact = 17;
        g->lane = clamp(g->lane, -1150, 1150);
    }

    const int section_index = g->progress / AP_SEGMENT;
    const ApSection *section = section_at(course, g->progress);
    const int section_z = g->progress % AP_SEGMENT;
    if (section_z >= 280 && section_z < 400 && ab(g->lane - section->lane * 370) < 192) {
        if ((section->flags & AP_PAD) && g->pad != section_index + 1) {
            g->pad = section_index + 1;
            g->charge = min(100, g->charge + 32);
            g->speed = max(g->speed, AP_BOOST_SPEED - 18);
        }
        if ((section->flags & AP_BARRIER) && !g->impact) {
            g->impact = 29;
            g->speed = g->speed * 5 / 9;
            g->steer += g->lane < section->lane * 370 ? -20 : 20;
        }
    }

    const int previous_place = g->place;
    const int finish = track_size(course) * course->laps;
    g->substep += g->speed;
    g->progress += g->substep / 16;
    g->substep %= 16;
    g->place = 1;
    for (unsigned i = 0; i < AP_RIVALS; ++i) {
        ApRival *r = &g->rival[i];
        if (!r->finish) {
            const int pace = 286 + (int)i * 23 + wave(g->tick + i * 73) / 5;
            r->substep += pace;
            r->progress += r->substep / 16;
            r->substep %= 16;
            r->lane = approach(r->lane, ((int)i - 1) * 425 + wave(g->tick * 2 + i * 65) * 2, 7);
            if (r->progress >= finish) r->finish = (uint16_t)min(g->clock, 65535);
        }
        if (r->progress > g->progress || (r->finish && r->finish < g->clock)) ++g->place;
        if (!g->impact && !r->finish && ab(r->progress - g->progress) < 46 && ab(r->lane - g->lane) < 164) {
            g->impact = 14;
            g->speed = g->speed * 4 / 5;
            g->steer += g->lane < r->lane ? -14 : 14;
        }
    }
    if (g->place < previous_place) g->passes += previous_place - g->place;
    if (g->progress >= finish) {
        g->finished = true;
        g->boosting = false;
        if (g->clock <= 65535 && (!g->best || g->clock < g->best)) {
            g->best = (uint16_t)g->clock;
            g->best_place = (uint8_t)g->place;
        }
    }
}

void ap_save(uint8_t out[AP_SAVE_BYTES], const ApGame *g, const ApCourse *course)
{
    for (unsigned i = 0; i < 8; ++i) out[i] = course->id[i];
    out[8] = (uint8_t)g->best;
    out[9] = (uint8_t)(g->best >> 8);
    out[10] = g->best_place;
    const uint16_t crc = ap_crc(out, 11);
    out[11] = (uint8_t)crc;
    out[12] = (uint8_t)(crc >> 8);
}

typedef struct { int x, y; } Point;
typedef struct { int center, half, distance; } RoadRow;
typedef struct { int distance, kind, lane, style; } Scenery;

static void span(uint16_t *pixels, int y, int left, int right, uint16_t color)
{
    if ((unsigned)y >= AP_H || right <= 0 || left >= AP_W || left >= right) return;
    left = max(left, 0);
    right = min(right, AP_W);
    uint16_t *row = pixels + y * AP_W;
    for (int x = left; x < right; ++x) row[x] = color;
}

static void box(uint16_t *pixels, int x, int y, int w, int h, uint16_t color)
{
    for (int row = max(y, 0); row < min(y + h, AP_H); ++row) span(pixels, row, x, x + w, color);
}

static void pixel(uint16_t *pixels, int x, int y, uint16_t color)
{
    if ((unsigned)x < AP_W && (unsigned)y < AP_H) pixels[y * AP_W + x] = color;
}

static void line(uint16_t *pixels, Point a, Point b, uint16_t color)
{
    int dx = ab(b.x - a.x), dy = -ab(b.y - a.y), e = dx + dy;
    const int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
    for (;;) {
        pixel(pixels, a.x, a.y, color);
        if (a.x == b.x && a.y == b.y) return;
        const int twice = 2 * e;
        if (twice >= dy) { e += dy; a.x += sx; }
        if (twice <= dx) { e += dx; a.y += sy; }
    }
}

static int edge(Point a, Point b, int y)
{
    return a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
}

static void triangle(uint16_t *pixels, Point a, Point b, Point c, uint16_t color)
{
    if (a.y > b.y) { Point t = a; a = b; b = t; }
    if (b.y > c.y) { Point t = b; b = c; c = t; }
    if (a.y > b.y) { Point t = a; a = b; b = t; }
    if (a.y == c.y) return;
    for (int y = max(a.y, 0); y < min(c.y, AP_H); ++y) {
        const int first = edge(a, c, y);
        const int other = y < b.y ? edge(a, b, y) : edge(b, c, y);
        span(pixels, y, min(first, other), max(first, other) + 1, color);
    }
}

static void quad(uint16_t *p, Point a, Point b, Point c, Point d, uint16_t color)
{
    triangle(p, a, b, c, color);
    triangle(p, a, c, d, color);
}

static int root(int n)
{
    int result = 0;
    for (int bit = 32; bit; bit >>= 1) {
        const int t = result + bit;
        if (t * t <= n) result = t;
    }
    return result;
}

static void moon_ring(uint16_t *p, int cx, int cy, bool front)
{
    for (int x = -58; x <= 58; ++x) {
        const int bend = root(58 * 58 - x * x) / 5;
        const int y = cy + x / 5 + (front ? bend : -bend);
        pixel(p, cx + x, y - 1, RGB(67, 70, 113));
        pixel(p, cx + x, y, front ? RGB(186, 176, 185) : RGB(120, 126, 166));
        if (!front) pixel(p, cx + x, y + 1, RGB(53, 66, 114));
    }
}

static int ridge_height(int x)
{
    static const uint8_t heights[] = {3,8,7,13,13,6,5,12,18,16,8,6,9,15,14,7,6,11,10,16,9,5,7,10,6};
    const unsigned index = (unsigned)x / 8;
    const int a = heights[index], b = heights[index + 1];
    return a + (b - a) * (x % 8) / 8;
}

static void sky(uint16_t *p, int horizon, const ApGame *g, unsigned detail)
{
    for (int y = 0; y < horizon + 1; ++y) {
        const int glow = max(0, y - horizon + 20);
        span(p, y, 0, AP_W, RGB(9 + y / 4 + glow * 3, 13 + y / 6 + glow, 34 + y / 2 + glow));
    }
    unsigned random = 0x79517u;
    const int drift = g->lane / 171;
    for (int star = 0; star < (detail ? 62 : 34); ++star) {
        random = random * 1664525u + 1013904223u;
        const int x = (int)((random >> 16) & 255u) - 50 + drift;
        const int y = (int)((random >> 26) & 63u);
        if (y >= horizon - 7) continue;
        pixel(p, x, y, (star % 7) ? RGB(112, 132, 174) : CREAM);
        if (star % 13 == 0) pixel(p, x + 1, y, RGB(87, 108, 158));
    }

    const int cx = 116 + drift, cy = 18, radius = 29;
    moon_ring(p, cx, cy, false);
    for (int y = 0; y <= cy + radius; ++y) {
        const int dy = y - cy;
        const int r = root(radius * radius - dy * dy);
        const int shade = 23 - (dy + radius) / 3;
        span(p, y, cx - r, cx + r + 1, RGB(81 + shade, 97 + shade, 148 + shade));
        const int band = wave((unsigned)(y * 12 + 91)) / 12;
        span(p, y, cx - r, cx + r * 2 / 3, RGB(162 + shade + band, 163 + shade + band, 197 + shade));
        span(p, y, cx - r, cx - r + 2, RGB(218 + shade, 195 + shade, 211 + shade));
        const int crater = (y < 21 ? y - 15 : y - 29) * 2;
        if (ab(crater) < 8) {
            const int mid = y < 21 ? cx - 11 : cx + 8;
            const int width = root(8 * 8 - crater * crater) * 3 / 2;
            span(p, y, max(mid - width, cx - r + 1), min(mid + width, cx + r),
                 crater < 2 ? RGB(132, 145, 180) : RGB(173, 178, 205));
        }
    }
    moon_ring(p, cx, cy, true);

    const int sun_x = 30 + drift;
    for (int y = horizon - 33; y < horizon; ++y) {
        const int d = y - (horizon - 14);
        const int r = root(19 * 19 - d * d);
        span(p, y, sun_x - r, sun_x + r + 1, RGB(252, 201 - max(d, 0) * 3, 141 - max(d, 0) * 2));
        if (y > horizon - 16 && (y & 3) == 1)
            span(p, y, sun_x - r, sun_x + r + 1, RGB(161, 75, 105));
    }

    for (int x = 0; x < AP_W; ++x) {
        const unsigned X = (unsigned)(x + drift + 20);
        const int far = horizon - 5 - ridge_height((int)X) - ab(wave(X * 21)) / 23;
        for (int y = far; y < horizon + 1; ++y)
            pixel(p, x, y, (y - far == 2) ? RGB(105, 68, 111) : RGB(48, 40, 77));
        const int near = horizon - 2 - ab(wave(X * 6 + 201)) / 14;
        for (int y = near; y < horizon + 1; ++y)
            pixel(p, x, y, (y - near == 1) ? RGB(64, 58, 93) : RGB(33, 33, 62));
    }
    if (detail) {
        const int station = 141 + drift;
        box(p, station - 16, horizon - 6, 35, 7, RGB(23, 32, 58));
        box(p, station - 3, horizon - 11, 8, 9, RGB(54, 62, 93));
        line(p, (Point){station+2,horizon-11}, (Point){station+2,horizon-20}, RGB(106, 118, 154));
        pixel(p, station+2, horizon-21, RED);
        for (int x = station - 13; x < station + 13; x += 5)
            pixel(p, x, horizon - 4, RGB(107, 148, 168));
    }
}

static void road(uint16_t *p, RoadRow rows[AP_H], int horizon, const ApGame *g, const ApCourse *course)
{
    for (int y = horizon + 1; y < AP_H; ++y) {
        const int below = y - horizon;
        const int distance = max(0, 7700 / (below + 3) - 65);
        const int world = g->progress + distance;
        const int half = 7 + below * 69 / 100;
        const int curve = curve_at(course, g->progress + min(distance, 1000) / 2);
        const int far = max(0, 89 - below);
        const int center = 80 - g->lane * half / 1230 + curve * far * far / 7900;
        rows[y] = (RoadRow){center, half, distance};
        const bool band = (world / 95) & 1;
        const int road_tone = below / 5;
        span(p, y, 0, AP_W, band ? RGB(34 + road_tone, 35 + road_tone, 65 + road_tone)
                                 : RGB(40 + road_tone, 39 + road_tone, 73 + road_tone));
        const int curb = 1 + below / 25;
        span(p, y, center - half - curb - 1, center + half + curb + 1, RGB(74, 85, 123));
        span(p, y, center - half - curb, center + half + curb, band ? RED : CREAM);
        span(p, y, center - half, center + half, RGB(16 + road_tone / 2, 26 + road_tone, 48 + road_tone));
        span(p, y, center - half + 2, center + half - 2, band ? RGB(28 + road_tone, 37 + road_tone, 66 + road_tone)
                                                             : RGB(24 + road_tone, 34 + road_tone, 61 + road_tone));
        if ((world / 60) % 4 < 2) {
            const int width = 1 + below / 44;
            span(p, y, center - half / 3, center - half / 3 + width, CREAM);
            span(p, y, center + half / 3, center + half / 3 + width, CREAM);
        }
        if ((world / 32) % 8 == 0) {
            span(p, y, center - half - 10 * curb, center - half - 5 * curb, RGB(101, 105, 148));
            span(p, y, center + half + 5 * curb, center + half + 10 * curb, RGB(101, 105, 148));
        }
        for (int side = -1; side <= 1; side += 2) {
            const int edge = center + side * (half + curb + 2);
            const int rail = center + side * (half * 16 / 10 + 3);
            pixel(p, rail, y, band ? RGB(73, 78, 112) : RGB(58, 65, 98));
            if ((world % 132) < 27) {
                pixel(p, edge, y, g->boosting ? CYAN : RGB(146, 179, 189));
                if (below > 38) pixel(p, edge + side, y, RGB(57, 107, 143));
            }
        }
        if (ab(world % track_size(course) - 65) < 26) {
            const int grid = max(2, half / 5);
            for (int n = -5; n < 5; ++n)
                span(p, y, center + n * grid, center + (n + 1) * grid, (n + world / 13) & 1 ? CREAM : RGB(54, 65, 98));
        }
    }
}

static int ground_y(int horizon, int distance)
{
    return clamp(horizon + 7700 / (distance + 65) - 3, horizon + 1, AP_H - 1);
}
static int lane_x(RoadRow row, int lane) { return row.center + row.half * lane / 1024; }

static void post(uint16_t *p, int x, int y, int w, int h, uint16_t light)
{
    box(p, x - w, y - h, 2 * w + 1, h, RGB(54, 61, 91));
    box(p, x - w, y - h + 1, max(1, w / 2), h - 1, RGB(141, 138, 158));
    box(p, x - w - 1, y - h, w * 2 + 3, max(1, w / 2), light);
    box(p, x + w - 1, y - h / 3, 1, max(1, h / 4), light);
}

static void gate(uint16_t *p, RoadRow row, int y, unsigned style)
{
    const int left = row.center - row.half - 5, right = row.center + row.half + 5;
    const int tall = row.half * 4 / 5 + 6, w = max(1, row.half / 17);
    const int top = y - tall;
    post(p, left, y, w, tall, CYAN);
    post(p, right, y, w, tall, CYAN);
    box(p, left - w, top, right - left + 2 * w, w + 3, RGB(146, 156, 181));
    span(p, top + w + 2, left, right + 1, CYAN);
    const int wide = max(3, row.half / 3);
    box(p, row.center - wide, top + 1, wide * 2, w + 5, INK);
    span(p, top + w + 5, row.center - wide, row.center + wide, style == 0 ? CREAM : RED);
    if (row.half > 22) {
        for (int i = -2; i <= 2; ++i)
            box(p, row.center + i * 4 - 1, top + 2, 2, 2, (i & 1) ? CREAM : CYAN);
    }
}

static void tower(uint16_t *p, RoadRow row, int y, int side, unsigned phase)
{
    const int x = lane_x(row, 1630 * side);
    const int width = max(1, row.half / 9), tall = max(3, row.half * 5 / 4);
    post(p, x, y, width, tall, (phase & 16) ? CREAM : RED);
    const int top = y - tall;
    const int s = max(2, width * 3);
    quad(p, (Point){x-s,top-s/2}, (Point){x+s,top-s/2}, (Point){x+s/2,top+s/5},
         (Point){x-s/2,top+s/5}, RGB(145, 157, 185));
    line(p, (Point){x-s,top-s/2}, (Point){x+s,top-s/2}, CYAN);
    line(p, (Point){x,top}, (Point){x+s/3,top-s}, CREAM);
    box(p, x - width - 1, y - width, 2 * width + 3, max(1, width / 2), RED);
}

static void hazard(uint16_t *p, RoadRow row, int y, int lane)
{
    const int x = lane_x(row, lane);
    const int w = max(2, row.half * 2 / 13), h = max(2, row.half / 6);
    box(p, x-w, y-h, w*2, h, RGB(125, 58, 75));
    span(p, y-h, x-w, x+w, AMBER);
    span(p, y-h+1, x-w, x+w, RED);
    for (int i = -w; i < w; i += max(2, w/3))
        line(p, (Point){x+i,y-1}, (Point){x+i+1,y-h+1}, AMBER);
}

static void boost_pad(uint16_t *p, const RoadRow *rows, int horizon, int distance, int lane, unsigned tick)
{
    const int top = ground_y(horizon, distance + 95), floor = ground_y(horizon, max(0, distance - 10));
    for (int y = top; y <= floor; ++y) {
        const RoadRow row = rows[y];
        const int x = lane_x(row, lane), half = max(1, row.half * 17 / 100);
        span(p, y, x-half-1, x+half+1, RGB(42, 131, 157));
        span(p, y, x-half, x+half, RGB(40, 76, 101));
        const int n = ab(y - x - (int)(tick & 15)) & 3;
        if (n != 1 || floor - top < 3) {
            pixel(p, x-half+1, y, CYAN);
            pixel(p, x+half-1, y, CYAN);
        }
    }
    if (floor - top >= 3) {
        const int mid = (top + floor) / 2, x = lane_x(rows[mid], lane);
        line(p, (Point){x-3,mid+1}, (Point){x,mid-1}, CREAM);
        line(p, (Point){x,mid-1}, (Point){x+3,mid+1}, CREAM);
    }
}

static void rival(uint16_t *p, int x, int y, int width, unsigned style, unsigned tick)
{
    static const uint16_t paint[] = {RGB(240, 111, 88), RGB(187, 172, 253), RGB(142, 242, 219)};
    const int w = max(2, width / 10), h = max(2, width / 13);
    box(p, x - w, y + 1, 2*w+1, 2, INK);
    quad(p, (Point){x-w*2,y}, (Point){x-w,y-h}, (Point){x+w,y-h}, (Point){x+w*2,y}, paint[style]);
    span(p, y, x-w*2, x+w*2+1, RGB(38, 40, 70));
    span(p, y - h, x - w/2, x + w/2 + 1, CREAM);
    pixel(p, x-w, y, AMBER);
    pixel(p, x+w, y, AMBER);
    if (tick & 2) {
        pixel(p, x-w, y+1, RED);
        pixel(p, x+w, y+1, RED);
    }
}

static void scenery(uint16_t *p, const RoadRow *rows, int horizon, const ApGame *g, const ApCourse *course)
{
    Scenery items[15];
    unsigned count = 0;
    const int current = g->progress / AP_SEGMENT;
    for (int i = current; i <= current + 3; ++i) {
        const ApSection *section = &course->section[i % course->count];
        const int base = i * AP_SEGMENT - g->progress;
        if ((section->flags & AP_GATE) && base + 105 > 35)
            items[count++] = (Scenery){base+105, AP_GATE, 0, i % course->count};
        if ((section->flags & AP_TOWER) && base + 410 > 35)
            items[count++] = (Scenery){base+410, AP_TOWER, (i & 1) ? -1 : 1, i * 9};
        if ((section->flags & (AP_PAD | AP_BARRIER)) && base + 340 > 22)
            items[count++] = (Scenery){base+340, section->flags & (AP_PAD | AP_BARRIER), section->lane * 370, 0};
    }
    for (unsigned i = 0; i < AP_RIVALS; ++i) {
        const int distance = g->rival[i].progress - g->progress;
        if (distance > 20 && distance < 1850) items[count++] = (Scenery){distance, 16, g->rival[i].lane, (int)i};
    }
    for (unsigned i = 1; i < count; ++i) {
        const Scenery item = items[i];
        unsigned j = i;
        while (j && items[j-1].distance < item.distance) { items[j] = items[j-1]; --j; }
        items[j] = item;
    }
    for (unsigned i = 0; i < count; ++i) {
        const Scenery item = items[i];
        if (item.distance > 2250) continue;
        const int y = ground_y(horizon, item.distance);
        const RoadRow row = rows[y];
        switch (item.kind) {
            case AP_GATE: gate(p, row, y, item.style); break;
            case AP_TOWER: tower(p, row, y, item.lane, g->tick + item.style); break;
            case AP_BARRIER: hazard(p, row, y, item.lane); break;
            case AP_PAD: boost_pad(p, rows, horizon, item.distance, item.lane, g->tick); break;
            case 16: rival(p, lane_x(row, item.lane), y, row.half, item.style, g->tick); break;
        }
    }
}

static void craft(uint16_t *p, const ApGame *g, const ApCourse *course)
{
    const int cx = 80 + g->lane / 52, cy = 113 + (g->boosting ? 2 : 0);
    const int bank = g->steer;
    static const uint16_t exhaust[] = {AMBER, RGB(198, 157, 255), RGB(146, 255, 192)};
    for (int y = cy + 4; y < cy + 10; ++y) {
        const int w = 23 * course->wingspan / 100 - ab(y-cy-6)*3;
        span(p, y, cx-w, cx+w, RGB(16, 20, 37));
    }
    const int plume = 6 + g->speed / 94 + (g->boosting ? 13 : 0) + (g->tick & 3);
    for (int side = -1; side <= 1; side += 2) {
        const int x = cx + side * course->wingspan / 10;
        const int y = cy + 4 + side * bank / 12;
        quad(p, (Point){x-3,y-2}, (Point){x+3,y-2}, (Point){x+1,y+plume}, (Point){x-1,y+plume},
             g->boosting ? RGB(56, 133, 206) : RGB(180, 64, 96));
        triangle(p, (Point){x-2,y}, (Point){x+2,y}, (Point){x,y+plume-2},
                 g->boosting ? CYAN : exhaust[course->thrust_color]);
    }

    Point projected[sizeof(ap_mesh_points) / sizeof(*ap_mesh_points)];
    for (unsigned i = 0; i < sizeof(ap_mesh_points) / sizeof(*ap_mesh_points); ++i) {
        const MeshPoint m = ap_mesh_points[i];
        projected[i] = (Point){cx + m.x * 7 * course->wingspan / 1000 + m.y * bank / 560,
                              cy - m.y / 5 - m.z * 6 / 10 + m.x * bank / 360};
    }
    for (unsigned i = 0; i < sizeof(ap_mesh_faces) / sizeof(*ap_mesh_faces); ++i) {
        const MeshFace face = ap_mesh_faces[i];
        uint16_t color = ap_mesh_colors[face.material];
        if (face.material == 0) color = course->livery[0];
        if (face.material == 3) color = course->livery[1];
        if (face.material == 4) color = course->livery[2];
        triangle(p, projected[face.a], projected[face.b], projected[face.c], color);
    }
    pixel(p, cx - 9, cy + 5, CREAM);
    pixel(p, cx + 9, cy + 5, CREAM);
    if (g->impact && (g->tick & 1)) {
        for (int i = 0; i < 7; ++i) {
            const int x = cx - 24 + (i * 19 + g->tick * 3) % 49;
            const int y = cy + (i * 7 + g->tick) % 14;
            line(p, (Point){x, y}, (Point){x + (x < cx ? -3 : 3), y + 2}, AMBER);
        }
    }
}

static const uint16_t glyphs[37] = {
    0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf,
    0x2bed,0x6bae,0x7927,0x6b6e,0x79a7,0x79a4,0x796f,0x5bed,0x7497,0x124f,
    0x5bad,0x4927,0x5fed,0x5ffd,0x7b6f,0x7be4,0x7b7b,0x6bad,0x79cf,0x7492,
    0x5b6f,0x5b6a,0x5bed,0x5aad,0x5a92,0x72a7,0x02a0
};

static void label(uint16_t *p, int x, int y, const char *message, int size, uint16_t color)
{
    for (; *message; ++message, x += 4*size) {
        const unsigned c = (unsigned char)*message;
        if (c == '.' || c == ':' || c == '/') {
            if (c == '/') line(p, (Point){x+2*size,y}, (Point){x,y+4*size}, color);
            else {
                box(p, x+size, y+4*size, size, size, color);
                if (c == ':') box(p, x+size, y+size, size, size, color);
            }
            continue;
        }
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-')) continue;
        const unsigned index = c == '-' ? 36 : c <= '9' ? c - '0' : c - 'A' + 10;
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col)
                if (glyphs[index] & (1u << (14-row*3-col)))
                    box(p, x+col*size, y+row*size, size, size, color);
    }
}

static void digits(char out[4], int n)
{
    n = clamp(n, 0, 999);
    out[0] = (char)('0' + n / 100);
    out[1] = (char)('0' + n / 10 % 10);
    out[2] = (char)('0' + n % 10);
    out[3] = 0;
}

static void clock_text(char out[6], int tick)
{
    if (tick >= 6000) {
        const int seconds = tick / 60;
        out[0] = (char)('0' + seconds / 600);
        out[1] = (char)('0' + seconds / 60 % 10);
        out[2] = ':';
        out[3] = (char)('0' + seconds / 10 % 6);
        out[4] = (char)('0' + seconds % 10);
        out[5] = 0;
        return;
    }
    const int t = tick * 5 / 3;
    out[0] = (char)('0' + t / 1000 % 10);
    out[1] = (char)('0' + t / 100 % 10);
    out[2] = '.';
    out[3] = (char)('0' + t / 10 % 10);
    out[4] = (char)('0' + t % 10);
    out[5] = 0;
}

static void hud(uint16_t *p, const ApGame *g, const ApCourse *course)
{
    char lap[] = "LAP 0/0", pos[] = "P0";
    lap[4] = (char)('0' + min(course->laps, g->progress / track_size(course) + 1));
    lap[6] = (char)('0' + course->laps);
    pos[1] = (char)('0' + g->place);
    box(p, 3, 3, 37, 12, INK);
    box(p, 129, 3, 28, 12, INK);
    span(p, 3, 3, 40, CYAN);
    span(p, 3, 129, 157, AMBER);
    label(p, 7, 7, lap, 1, CREAM);
    label(p, 139, 7, pos, 1, CREAM);

    box(p, 0, 130, AP_W, 14, INK);
    span(p, 130, 0, AP_W, RGB(91, 109, 155));
    char shown[6];
    clock_text(shown, g->clock);
    label(p, 5, 135, shown, 1, CREAM);
    digits(shown, g->speed * 2);
    label(p, 68, 133, shown, 2, g->boosting ? CYAN : CREAM);
    label(p, 94, 137, "KMH", 1, RGB(145, 161, 187));
    label(p, 120, 133, "BOOST", 1, CYAN);
    for (int i = 0; i < 8; ++i)
        box(p, 120 + i * 4, 140, 3, 2, i * 100 / 8 < g->charge ? CYAN : RGB(49, 62, 104));

    if (g->finished) {
        box(p, 25, 29, 110, 53, INK);
        span(p, 29, 25, 135, CYAN);
        span(p, 81, 25, 135, CYAN);
        label(p, 57, 35, "FINISH", 2, CREAM);
        clock_text(shown, g->clock);
        label(p, 38, 54, shown, 2, CYAN);
        label(p, 100, 55, pos, 2, AMBER);
        if (g->best) {
            clock_text(shown, g->best);
            label(p, 37, 71, "BEST", 1, CREAM);
            label(p, 57, 71, shown, 1, CREAM);
        }
    } else if (g->countdown) {
        char counter[2] = {(char)('1' + (g->countdown - 1) / 50), 0};
        box(p, 68, 53, 25, 22, INK);
        label(p, 76, 56, counter, 3, CREAM);
    } else if (g->clock < 32) {
        label(p, 73, 58, "GO", 2, CYAN);
    }
}

void ap_draw(uint16_t *pixels, const ApGame *g, const ApCourse *course, unsigned quality)
{
    const int grade = section_at(course, g->progress)->grade;
    const int horizon = 55 + grade / 3 + (g->boosting ? 2 : 0);
    RoadRow rows[AP_H];
    sky(pixels, horizon, g, quality);
    road(pixels, rows, horizon, g, course);
    scenery(pixels, rows, horizon, g, course);
    if (g->speed > 270 && !g->finished) {
        const int streaks = g->boosting ? 16 : 7;
        for (int i = 0; i < streaks; ++i) {
            const int y = horizon + 9 + ((i*191 + (g->progress >> 1)) % 60);
            const int d = y - horizon;
            const int side = i & 1 ? -1 : 1;
            const int x = 80 + side * (d + (i*13 % 28));
            line(pixels, (Point){x,y}, (Point){x+side*(g->boosting ? 9 : 4),y+(g->boosting ? 6 : 4)},
                 (i % 3 == 0 && g->boosting) ? CYAN : RGB(124, 129, 177));
        }
    }
    craft(pixels, g, course);
    hud(pixels, g, course);
}
