#ifndef SNESRECOMP_PPU_TILE_PLAN_INTERNAL_H
#define SNESRECOMP_PPU_TILE_PLAN_INTERNAL_H

#include "snesrecomp_platform/snes_ppu_tile_plan.h"
#include "snesrecomp_platform/snes_ppu_indexed_tiles.h"

enum { CACHE_WAYS = 8, CACHE_BUCKETS = SNESRECOMP_COLOUR_TILE_SLOTS / CACHE_WAYS };
typedef struct ColourTileEntry {
    uint32_t key, palette_hash, epoch;
    uint64_t image_owner, image_version;
    uint32_t palette[16];
    uint16_t source[16];
    bool valid;
} ColourTileEntry;
typedef struct BackgroundSnapshot {
    SnesRecompPpuFrameVersions versions;
    SnesPpuLayoutState layout;
    SnesPpuRasterBand bands[SNES_PPU_MAX_BANDS];
    SnesPpuResolvedWindow windows[SNES_PPU_MAX_BANDS * 6];
    uint16_t vram[SNES_PPU_VRAM_WORDS];
    uint32_t vram_blocks[SNES_PPU_VRAM_WORDS / 64u / 32u];
    uint32_t layer_vram_blocks[3][SNES_PPU_VRAM_WORDS / 64u / 32u];
    uint32_t vram_copied[SNES_PPU_VRAM_WORDS / 64u / 32u];
    uint64_t vram_owner, vram_version; /* VRAM the copied blocks were taken from. */
    uint16_t palettes[SNES_PPU_MAX_BANDS][128];
    uint8_t maps[SNES_PPU_BG_COUNT][SNESRECOMP_PPU_RESOLVED_MAP_BYTES];
    uint32_t quad_count, backdrop_count;
    unsigned band_count;
    uint16_t width, height, extra;
    uint8_t map_mask;
    bool valid, palette_lines, palette_recorded, uniform_palette, resolved_windows;
} BackgroundSnapshot;
typedef struct ObjectColourEntry {
    uint32_t shade, argb;
    uint16_t colour;
    bool valid;
} ObjectColourEntry;
typedef struct TileMemo {
    uint16_t slots[8][1024];
    uint32_t stamps[8][1024], stamp;
    uint64_t generations[8][1024];
    uint16_t palette[128], char_addr, fixed;
    uint8_t bpp, brightness;
    bool valid, raw, indexed, rgb, math, half, subtract;
} TileMemo;
typedef struct NegativeRaster {
    SnesPpuRasterBand bands[SNES_PPU_MAX_BANDS];
    SnesPpuResolvedWindow windows[SNES_PPU_MAX_BANDS * 6];
    SnesPpuLayoutState layout;
    uint32_t dependencies[SNES_PPU_VRAM_WORDS / 64u / 32u];
    uint16_t count, width, height, extra;
    uint8_t layer;
    bool valid, resolved;
} NegativeRaster;
/* A BG split by an HDMA wave, drawn once in map space. */
typedef struct PlaneState {
    SnesRecompTileQuad tiles[SNESRECOMP_PLANE_TILES];
    SnesRecompPlaneQuad quads[SNESRECOMP_PLANE_QUADS];
    uint16_t vram[SNES_PPU_VRAM_WORDS];
    uint32_t vram_blocks[SNES_PPU_VRAM_WORDS / 64u / 32u];
    uint8_t map[SNESRECOMP_PPU_RESOLVED_MAP_BYTES];
    uint16_t palette[128];
    uint64_t rows, tile_generation;
    uint64_t columns[2][64]; /* Opaque tile columns per priority and map row. */
    uint32_t tile_count, quad_count, epoch;
    uint16_t char_addr, tilemap_addr, width, height, retry;
    uint8_t layer, bpp;
    bool wide, tall, resolved, tiles_valid, active;
} PlaneState;
/* One direct-path layer as last drawn, for moving it by a scroll delta. */
typedef struct ShiftLayer {
    SnesPpuRasterBand band;
    SnesRecompWindowSpan span;
    uint32_t count;
    bool valid, resolved;
} ShiftLayer;
enum { SHIFT_ROWS = 32, SHIFT_COLUMNS = 64, SHIFT_QUADS = 4096 };
struct SnesRecompColourTileCache {
    NegativeRaster *negative;
    PlaneState *plane;
    SnesPpuRasterBand *unshaded_bands; /* Present once post brightness is enabled. */
    ColourTileEntry entries[SNESRECOMP_COLOUR_TILE_SLOTS];
    uint32_t tiles[SNESRECOMP_COLOUR_TILE_SLOTS * 64];
    uint8_t dirty[SNESRECOMP_COLOUR_TILE_SLOTS];
    uint64_t generations[SNESRECOMP_COLOUR_TILE_SLOTS];
    bool opaque[SNESRECOMP_COLOUR_TILE_SLOTS];
    uint16_t indexed_classes[SNESRECOMP_COLOUR_TILE_SLOTS];
    uint64_t generation;
    SnesRecompTileQuad quads[SNESRECOMP_TILE_PLAN_QUADS];
    uint16_t indexed_slots[SNESRECOMP_TILE_PLAN_QUADS];
    SnesRecompIndexedTileQuad indexed_quads[SNESRECOMP_TILE_PLAN_QUADS];
    SnesRecompTileBackdrop backdrops[SNES_PPU_MAX_BANDS];
    uint32_t obj_pixels[SNESRECOMP_PPU_MAX_WIDTH * SNES_PPU_MAX_BANDS];
    uint16_t obj_source[SNESRECOMP_PPU_MAX_WIDTH * SNES_PPU_MAX_BANDS];
    uint16_t obj_palettes[SNES_PPU_MAX_BANDS][128];
    bool obj_source_present, obj_palette_lines;
    uint64_t geometry_generation, object_generation;
    SnesRecompPpuFrameVersions object_versions;
    uint32_t obj_overlay_pixels;
    uint32_t epoch;
    BackgroundSnapshot background;
    ObjectColourEntry object_colours[4][128];
    TileMemo *tile_memos[12]; /* layer, screen and clipping are independent. */
    bool memo_attempted[12];
    SnesRecompWindowSpan windows[SNES_PPU_MAX_BANDS][SNESRECOMP_WINDOW_MAX_SPANS];
    unsigned window_counts[SNES_PPU_MAX_BANDS];
    bool raw_tiles, indexed_tiles;
    uint64_t source_owner, source_geometry;
    uint64_t source_versions[SNESRECOMP_PPU_JOB_MAX_IMAGES];
    uint16_t source_count;
    uint32_t native_quad_count;
    struct SourceClipRect {
        uint16_t x, y, width, height;
        uint8_t layer, screens;
    } source_clips[SNESRECOMP_PPU_JOB_MAX_SOURCES];
    uint8_t source_row_counts[2][3][SNES_PPU_MAX_BANDS];
    uint16_t source_rows[2][3][SNES_PPU_MAX_BANDS][SNESRECOMP_PPU_JOB_SOURCES_PER_ROW];
    const SnesRecompPpuJobView *source_job; /* Only during synchronous preparation. */
    SnesRecompImageQuad image_quads[SNESRECOMP_IMAGE_QUADS];
    uint32_t image_quad_count;
    bool image_active;
    ShiftLayer shift[3];
    SnesRecompTileQuad shift_quads[3][SHIFT_QUADS];
    uint8_t shift_palettes[3][SHIFT_QUADS];
    uint8_t quad_palettes[SNESRECOMP_TILE_PLAN_QUADS]; /* BG palette of each direct quad. */
    uint32_t shift_epoch;
    uint16_t shift_cells[3][SHIFT_ROWS][SHIFT_COLUMNS];
    /* Epoch in which a 2bpp/4bpp character at this VRAM word was found blank. */
    uint32_t blank_epoch[2][SNES_PPU_VRAM_WORDS / 8u];
};

void snesrecomp_ppu_source_rows(SnesRecompColourTileCache *c, const SnesRecompPpuJobView *job);
bool snesrecomp_ppu_source_refresh(SnesRecompColourTileCache *c, const SnesRecompPpuJobView *job,
                                   SnesRecompTilePlan *out);
bool snesrecomp_ppu_source_clip_native(SnesRecompColourTileCache *c, SnesRecompTilePlan *out,
                                       const SnesRecompTileQuad *q, unsigned layer, bool sub);
bool snesrecomp_ppu_draw_source_tiles(SnesRecompColourTileCache *c, const SnesPpuFrameCapture *cap,
                                      SnesRecompTilePlan *out);
bool snesrecomp_ppu_draw_source_images(SnesRecompColourTileCache *c, const SnesPpuFrameCapture *cap);

#endif
