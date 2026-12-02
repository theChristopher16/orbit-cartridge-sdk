/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "terrace_wire.h"

void lt_reset_upload(LtUpload *upload)
{
    *upload = (LtUpload){0};
}

bool lt_upload_active(LtUpload *upload, uint32_t now_ms)
{
    if (upload->receiving && now_ms - upload->last_ms >= 4000)
        lt_reset_upload(upload);
    return upload->receiving || upload->ready;
}

size_t lt_package_size(const uint8_t header[4])
{
    const uint8_t parts = header[3];
    if (!parts || parts > LT_PART_MAX || header[0] != 'L' || header[1] != 'T' || header[2] != 1)
        return 0;
    return LT_ASSET_PREFIX + parts * LT_PART_BYTES + 2;
}

enum LtWireResult lt_receive_pack(LtUpload *u, uint8_t op, uint32_t now_ms,
                                  const LtPackFormat *format, void *game)
{
    if (!(op & LT_DATA) && op != LT_BEGIN && op != LT_COMMIT && op != LT_LAUNCH && op != LT_ABORT)
        return LtUnhandled;
    (void)lt_upload_active(u, now_ms);
    if (op == LT_BEGIN || op == LT_ABORT) {
        lt_reset_upload(u);
        u->receiving = op == LT_BEGIN;
        u->last_ms = now_ms;
        return LtAccepted;
    }
    if ((op & LT_DATA) && u->receiving && (!u->expected || u->count < u->expected)) {
        u->window |= (uint16_t)(op & 0x7f) << u->bits;
        u->bits += 7;
        if (u->bits >= 8) {
            u->raw[u->count++] = (uint8_t)u->window;
            u->window >>= 8;
            u->bits -= 8;
            if (u->count == 4) {
                const size_t expected = format->size(u->raw);
                if (expected < u->count || expected > sizeof(u->raw)) {
                    lt_reset_upload(u);
                    return LtRejected;
                }
                u->expected = (uint16_t)expected;
            }
        }
        u->last_ms = now_ms;
        return LtAccepted;
    }
    if (op == LT_COMMIT && u->receiving && u->expected && u->count == u->expected &&
        u->window == 0 && format->decode(game, u->raw, u->count)) {
        u->ready = true;
        u->receiving = false;
        u->last_ms = now_ms;
        return LtAccepted;
    }
    if (op == LT_LAUNCH && u->ready && format->decode(game, u->raw, u->count)) {
        lt_reset_upload(u);
        return LtStartGame;
    }
    lt_reset_upload(u);
    return LtRejected;
}

static bool decode_terrace(void *level, const uint8_t *bytes, size_t size)
{
    return lt_decode(level, bytes, size);
}

enum LtWireResult lt_receive(LtUpload *u, uint8_t op, uint32_t now_ms, LtLevel *level)
{
    static const LtPackFormat format = {lt_package_size, decode_terrace};
    return lt_receive_pack(u, op, now_ms, &format, level);
}
