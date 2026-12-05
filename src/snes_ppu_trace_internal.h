#ifndef SNESRECOMP_PPU_TRACE_INTERNAL_H
#define SNESRECOMP_PPU_TRACE_INTERNAL_H

#include "snesrecomp_platform/snes_ppu_trace.h"

/* Every field is written through these, so the on-disk layout is the same
 * whatever the compiler decides about padding, enum width or member order. */
static inline void PutU8(uint8_t **p, uint8_t v) { *(*p)++ = v; }

static inline void PutU16(uint8_t **p, uint16_t v) {
    PutU8(p, (uint8_t)(v & 0xFFu));
    PutU8(p, (uint8_t)(v >> 8));
}

static inline void PutU32(uint8_t **p, uint32_t v) {
    PutU16(p, (uint16_t)(v & 0xFFFFu));
    PutU16(p, (uint16_t)(v >> 16));
}

static inline void PutU64(uint8_t **p, uint64_t v) {
    PutU32(p, (uint32_t)(v & 0xFFFFFFFFu));
    PutU32(p, (uint32_t)(v >> 32));
}

static inline uint8_t GetU8(const uint8_t **p) { return *(*p)++; }

static inline uint16_t GetU16(const uint8_t **p) {
    const uint16_t lo = GetU8(p);
    return (uint16_t)(lo | ((uint16_t)GetU8(p) << 8));
}

static inline uint32_t GetU32(const uint8_t **p) {
    const uint32_t lo = GetU16(p);
    return lo | ((uint32_t)GetU16(p) << 16);
}

static inline uint64_t GetU64(const uint8_t **p) {
    const uint64_t lo = GetU32(p);
    return lo | ((uint64_t)GetU32(p) << 32);
}

/* Bytes one band occupies on disk. Kept as a constant the reader checks
 * against the file's own count, so a version that grows a band is rejected
 * rather than misread. */
enum {
    TRACE_BG_BYTES = 2 + 2 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 1, /* 15 */
    TRACE_BAND_BYTES = 2 + 2 + 1 + 1 + (TRACE_BG_BYTES * SNES_PPU_BG_COUNT) + 1 + 1 + 1 + 1 + 1 + 1 + 1 + 1 +
                       2 + 1 + 4 + 1 + 1 + 1 + 1 + SNES_PPU_REG_BLOCK_BYTES,
    TRACE_HEADER_V2_BYTES =
        SNES_PPU_TRACE_MAGIC_BYTES + 4 + 4 + 8 + 4 + 4 + 4 + 2 + 2 + 2 + 2 + 4 + 4 + 4 + 8 + 8 + 8 + 8 + 4,
    TRACE_HEADER_V3_BYTES = TRACE_HEADER_V2_BYTES + 2,
    /* v4 adds the two OAM payload sizes, the OAM hash and the ten host OBJ
     * policy bytes. Sizes are stored rather than assumed so a reader rejects a
     * file whose OAM section is not exactly the tables it claims. */
    TRACE_HEADER_V4_BYTES = TRACE_HEADER_V3_BYTES + 4 + 4 + 8 + 10,
    TRACE_HEADER_BYTES = TRACE_HEADER_V4_BYTES + 4 + 4 + 4 + 16 + 8 + 4,
    TRACE_JOB_HEADER_BYTES = TRACE_HEADER_BYTES + 32,
    TRACE_ELASTIC_BAND_BYTES = TRACE_BAND_BYTES + SNES_PPU_BG_COUNT * (1 + SNES_PPU_ELASTIC_SEGMENTS * 8),
    TRACE_LEGACY_MAX_BYTES = TRACE_JOB_HEADER_BYTES + SNES_PPU_MAX_BANDS * TRACE_ELASTIC_BAND_BYTES +
                             SNES_PPU_TRACE_VRAM_BYTES + SNES_PPU_TRACE_CGRAM_BYTES +
                             SNES_PPU_TRACE_OAM_BYTES + SNES_PPU_TRACE_HIGH_OAM_BYTES +
                             SNES_PPU_MAX_BANDS * SNES_PPU_TRACE_CGRAM_BYTES +
                             SNES_PPU_BG_COUNT * SNESRECOMP_PPU_RESOLVED_MAP_BYTES +
                             SNESRECOMP_PPU_MAX_WIDTH * SNES_PPU_MAX_BANDS * 2 + SNES_PPU_MAX_BANDS * 6 * 10 +
                             SNESRECOMP_PPU_JOB_MAX_PIXELS * 4 + SNESRECOMP_PPU_JOB_MAX_IMAGES * 8 +
                             SNESRECOMP_PPU_JOB_MAX_OVERLAYS * 20 + SNESRECOMP_PPU_JOB_MAX_SOURCES * 20,
    TRACE_PRIMITIVE_HEADER_BYTES = 88,
    TRACE_PRIMITIVE_MAX_BYTES =
        TRACE_PRIMITIVE_HEADER_BYTES + 2 * TRACE_LEGACY_MAX_BYTES + SNESRECOMP_PPU_JOB_MAX_PRIMITIVES * 24 +
        SNESRECOMP_PPU_JOB_MAX_MATERIALS * 8 + SNESRECOMP_PPU_JOB_MAX_IMAGES * 8 +
        SNESRECOMP_PPU_JOB_MAX_PIXELS * 4 + 2 * (SNESRECOMP_OBJ_MAX_SLIVERS * 12 + SNES_PPU_MAX_BANDS),
};

bool snesrecomp_ppu_trace_encode_capture(uint8_t **encoded, size_t *encoded_bytes,
                                         const SnesPpuFrameCapture *capture, uint32_t frame_id,
                                         uint32_t accepted, uint32_t reject_reason,
                                         const SnesRecompPpuJobView *job);
bool snesrecomp_ppu_trace_decode_capture(uint8_t *buf, size_t file_bytes, SnesPpuTrace *out,
                                         SnesRecompPpuJob **job, char *error, size_t error_bytes);
bool snesrecomp_ppu_trace_write_buffer(const char *path, uint8_t *buf, size_t total);
bool snesrecomp_ppu_trace_fail(SnesPpuTrace *out, char *error, size_t error_bytes, const char *why);
bool snesrecomp_ppu_trace_write_primitives(const char *path, const SnesRecompPpuJobView *v, uint32_t frame_id,
                                           uint32_t accepted, uint32_t reject_reason);
bool snesrecomp_ppu_trace_decode_primitives(uint8_t *buf, size_t bytes, SnesPpuTrace *out,
                                            SnesRecompPpuJob **job, char *error, size_t error_bytes);
bool snesrecomp_ppu_trace_write_indexed(const char *path, const SnesRecompPpuJobView *v, uint32_t frame_id,
                                        uint32_t accepted, uint32_t reason);
bool snesrecomp_ppu_trace_decode_indexed(uint8_t *buf, size_t bytes, SnesPpuTrace *out,
                                         SnesRecompPpuJob **job, char *error, size_t error_bytes);

#endif
