#ifndef SNESRECOMP_PPU_JOB_INTERNAL_H
#define SNESRECOMP_PPU_JOB_INTERNAL_H

#include "snesrecomp_platform/snes_ppu_job.h"

struct SnesRecompPpuJob {
    unsigned references;
    uint32_t capacity;
    unsigned active;
    uint16_t canvas_width, canvas_height;
    bool valid;
    SnesRecompPpuJobView view;
    SnesRecompPpuJobImage images[SNESRECOMP_PPU_JOB_MAX_IMAGES];
    SnesRecompPpuOverlay overlays[SNESRECOMP_PPU_JOB_MAX_OVERLAYS];
    SnesRecompPpuSource sources[SNESRECOMP_PPU_JOB_MAX_SOURCES];
    uint64_t versions[SNESRECOMP_PPU_JOB_MAX_IMAGES];
    bool premultiplied_valid[SNESRECOMP_PPU_JOB_MAX_IMAGES];
    /* Sources already admitted on each screen, layer and row. */
    uint16_t source_rows[2][3][SNES_PPU_MAX_BANDS][SNESRECOMP_PPU_JOB_SOURCES_PER_ROW];
    uint32_t *payload[2];
    uint64_t payload_geometry[2];
    uint64_t payload_versions[2][SNESRECOMP_PPU_JOB_MAX_IMAGES];
    SnesRecompBlitRect *blit_rects[2];
    SnesRecompBlitPlan blits;
    uint32_t blit_capacity;
    unsigned blit_active;
    bool blits_valid;
    SnesRecompPpuPrimitive *primitives[2];
    SnesRecompPpuMaterial materials[2][SNESRECOMP_PPU_JOB_MAX_MATERIALS];
    uint32_t primitive_capacity;
    unsigned primitive_active;
    bool primitives_valid;
    SnesRecompPpuIndexedLayout indexed;
    SnesRecompPpuIndexedClaim *indexed_claims[2];
    SnesRecompPpuIndexedObject *indexed_objects[2];
    SnesRecompPpuAxisRun *indexed_axes[2];
    SnesRecompPpuObjRun *indexed_runs[2];
    SnesRecompPpuMaterial indexed_materials[2][SNESRECOMP_PPU_JOB_MAX_MATERIALS];
    uint16_t indexed_band_materials[2][SNES_PPU_MAX_BANDS * SNESRECOMP_PPU_INDEXED_MAX_PLANES];
    uint8_t indexed_owners[2][128];
    uint32_t indexed_claim_capacity, indexed_object_capacity, indexed_axis_capacity;
    unsigned indexed_active;
    unsigned indexed_run_active;
    bool indexed_valid;
};

#endif
