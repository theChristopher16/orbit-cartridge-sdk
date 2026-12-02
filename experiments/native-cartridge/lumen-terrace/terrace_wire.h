/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "terrace.h"

typedef struct {
    uint8_t raw[LT_PAYLOAD_MAX];
    uint16_t count, expected, window;
    uint8_t bits;
    bool receiving, ready;
    uint32_t last_ms;
} LtUpload;

enum LtWireResult { LtUnhandled, LtAccepted, LtRejected, LtStartGame };
typedef struct {
    size_t (*size)(const uint8_t header[4]);
    bool (*decode)(void *game, const uint8_t *bytes, size_t size);
} LtPackFormat;
size_t lt_package_size(const uint8_t header[4]);
enum LtWireResult lt_receive_pack(LtUpload *upload, uint8_t operation, uint32_t now_ms,
                                  const LtPackFormat *format, void *game);
enum LtWireResult lt_receive(LtUpload *upload, uint8_t operation, uint32_t now_ms, LtLevel *level);
void lt_reset_upload(LtUpload *upload);
bool lt_upload_active(LtUpload *upload, uint32_t now_ms);
