#include "snes_ppu_job_internal.h"
#include "snesrecomp_platform/memory_compare.h"
#include <stdlib.h>
#include <string.h>

/* Owned index-atlas projection geometry. No guest reads or pixel work. */
SnesRecompPpuJob *snesrecomp_ppu_job_create_indexed(uint32_t claims, uint32_t objects, uint32_t axes) {
    if (!claims || !objects || !axes || claims > SNESRECOMP_PPU_INDEXED_MAX_CLAIMS ||
        objects > SNESRECOMP_PPU_INDEXED_MAX_OBJECTS || axes > SNESRECOMP_PPU_INDEXED_MAX_AXES)
        return NULL;
    SnesRecompPpuJob *job = snesrecomp_ppu_job_create(0);
    if (!job)
        return NULL;
    for (unsigned i = 0; i < 2; ++i) {
        job->indexed_claims[i] = malloc((size_t)claims * sizeof(*job->indexed_claims[i]));
        job->indexed_objects[i] = malloc((size_t)objects * sizeof(*job->indexed_objects[i]));
        job->indexed_axes[i] = malloc((size_t)axes * sizeof(*job->indexed_axes[i]));
        job->indexed_runs[i] = malloc(SNESRECOMP_OBJ_MAX_SLIVERS * sizeof(*job->indexed_runs[i]));
        if (!job->indexed_claims[i] || !job->indexed_objects[i] || !job->indexed_axes[i] ||
            !job->indexed_runs[i]) {
            snesrecomp_ppu_job_release(job);
            return NULL;
        }
    }
    job->indexed_claim_capacity = claims;
    job->indexed_object_capacity = objects;
    job->indexed_axis_capacity = axes;
    return job;
}
static bool IndexedAxisValid(const SnesRecompPpuIndexedLayout *l, uint32_t first, uint16_t count,
                             int32_t destination, uint16_t source, uint16_t extent) {
    if (!count || first > l->axis_count || count > l->axis_count - first)
        return false;
    uint32_t end = 0;
    for (unsigned i = 0; i < count; ++i) {
        const SnesRecompPpuAxisRun *r = l->axes + first + i;
        if (!r->count || r->reserved || r->step > 1 || (i && r->destination != end) ||
            (int64_t)destination + r->destination < 0 ||
            (int64_t)destination + r->destination + r->count > extent ||
            (uint32_t)source + r->source + (r->step ? r->count - 1u : 0u) >= extent)
            return false;
        end = (uint32_t)r->destination + r->count;
    }
    return true;
}
SnesRecompPpuResult snesrecomp_ppu_job_freeze_indexed(SnesRecompPpuJob *job, const SnesRecompPpuFrame *frame,
                                                      const SnesRecompPpuFrame *graphics,
                                                      const SnesRecompPpuIndexedLayout *layout,
                                                      uint64_t sequence) {
    if (!job)
        return SNESRECOMP_PPU_INVALID;
    if (job->references != 1)
        return SNESRECOMP_PPU_BUSY;
    const SnesPpuFrameCapture *base_capture = snesrecomp_ppu_frame_capture(frame);
    const SnesPpuFrameCapture *graphics_capture = snesrecomp_ppu_frame_capture(graphics);
    if (!base_capture || !graphics_capture || !layout)
        return SNESRECOMP_PPU_INVALID;
    /* Metadata may itself be the previous owned view. Capture it before the
     * ordinary freeze releases its frame/clears incompatible payload kinds. */
    SnesRecompPpuIndexedLayout pending = *layout;
    if (pending.width != base_capture->canvas_width || pending.height != base_capture->visible_height ||
        pending.width != graphics_capture->canvas_width ||
        pending.height != graphics_capture->visible_height ||
        base_capture->canvas_extra != graphics_capture->canvas_extra || !pending.plane_count ||
        pending.plane_count > SNESRECOMP_PPU_INDEXED_MAX_PLANES || pending.reserved ||
        (pending.owner_planes & ~((1u << pending.plane_count) - 1u)) || !pending.oam_owners ||
        (pending.claim_count && !pending.claims) || (pending.object_count && !pending.objects) ||
        (pending.axis_count && !pending.axes) || (pending.obj_run_count && !pending.obj_runs) ||
        (pending.material_count && (!pending.materials || !pending.band_materials ||
                                    pending.band_count != graphics_capture->band_count)) ||
        (!pending.material_count &&
         (pending.band_count || pending.object_count || pending.claim_count || pending.obj_run_count)))
        return SNESRECOMP_PPU_INVALID;
    if (!job->indexed_claim_capacity || pending.claim_count > job->indexed_claim_capacity ||
        pending.object_count > job->indexed_object_capacity ||
        pending.axis_count > job->indexed_axis_capacity ||
        pending.obj_run_count > SNESRECOMP_OBJ_MAX_SLIVERS ||
        pending.material_count > SNESRECOMP_PPU_JOB_MAX_MATERIALS)
        return SNESRECOMP_PPU_RESOURCE_LIMIT;
    for (unsigned i = 0; i < pending.material_count; ++i) {
        const SnesRecompPpuMaterial *m = pending.materials + i;
        if (m->reserved || m->brightness_reduction || (m->main_enable & ~31u) ||
            (m->occluding_bg != 255 && m->occluding_bg >= 3) ||
            (m->flags != SNESRECOMP_PPU_MATERIAL_SOURCE_COLOUR &&
             m->flags != SNESRECOMP_PPU_MATERIAL_PALETTE_COLOUR))
            return SNESRECOMP_PPU_INVALID;
    }
    for (unsigned y = pending.height; y < 256; ++y)
        if (pending.qualified_lines[y >> 5] & (1u << (y & 31)))
            return SNESRECOMP_PPU_INVALID;
    bool objects = false;
    for (unsigned i = 0; i < SNESRECOMP_PPU_INDEXED_MAX_PLANES; ++i) {
        if (i >= pending.plane_count) {
            if (pending.source_layers[i])
                return SNESRECOMP_PPU_INVALID;
            continue;
        }
        if (pending.source_layers[i] > 4)
            return SNESRECOMP_PPU_INVALID;
        objects |= pending.source_layers[i] == 4;
        for (unsigned k = 0; k < i; ++k)
            if (pending.source_layers[k] == pending.source_layers[i])
                return SNESRECOMP_PPU_INVALID;
    }
    for (unsigned band = 0; band < pending.band_count; ++band)
        for (unsigned plane = 0; plane < pending.plane_count; ++plane) {
            const unsigned index = pending.band_materials[band * pending.plane_count + plane];
            if (index >= pending.material_count ||
                !(pending.materials[index].main_enable & (1u << pending.source_layers[plane])))
                return SNESRECOMP_PPU_INVALID;
        }
    if (objects)
        for (unsigned b = 0; b < graphics_capture->band_count; ++b)
            if (!graphics_capture->bands[b].forced_blank)
                for (unsigned y = graphics_capture->bands[b].y_begin; y < graphics_capture->bands[b].y_end;
                     ++y)
                    if (!(pending.qualified_lines[y >> 5] & (1u << (y & 31))))
                        return SNESRECOMP_PPU_INCOMPLETE_MEMORY;
    for (uint32_t i = 0; i < pending.obj_run_count; ++i) {
        const SnesRecompPpuObjRun *r = pending.obj_runs + i;
        const SnesRecompObjSliver *s = &r->sliver;
        if (s->line >= pending.height || s->tile >= 2048 || s->row > 7 || s->priority > 3 || s->flip_h > 1 ||
            s->oam_slot >= 128 || s->palette_base < 128 || (s->palette_base & 15) ||
            s->math_eligible != (s->palette_base >= 192) || r->begin > r->end || r->end > 8 ||
            r->overlay_begin < r->begin || r->overlay_begin > r->overlay_end || r->overlay_end > r->end ||
            r->flags > 7 || r->reserved ||
            ((r->flags & SNESRECOMP_OBJ_RUN_REMOVE_OVERLAY) && !(r->flags & SNESRECOMP_OBJ_RUN_OVERLAY)) ||
            (!(r->flags & SNESRECOMP_OBJ_RUN_OVERLAY) && r->overlay_begin != r->overlay_end) ||
            !(pending.qualified_lines[s->line >> 5] & (1u << (s->line & 31))) ||
            (i && s->line < pending.obj_runs[i - 1].sliver.line))
            return SNESRECOMP_PPU_INVALID;
    }
    for (uint32_t i = 0; i < pending.claim_count; ++i) {
        const SnesRecompPpuIndexedClaim *c = pending.claims + i;
        if (c->plane >= pending.plane_count || c->coverage > 1 || !c->width || !c->height ||
            (uint32_t)c->x + c->width > pending.width || (uint32_t)c->y + c->height > pending.height)
            return SNESRECOMP_PPU_INVALID;
    }
    for (uint32_t i = 0; i < pending.object_count; ++i) {
        const SnesRecompPpuIndexedObject *o = pending.objects + i;
        if (o->reserved || o->plane >= pending.plane_count ||
            !IndexedAxisValid(&pending, o->x_first, o->x_count, o->x, o->source_x, pending.width) ||
            !IndexedAxisValid(&pending, o->y_first, o->y_count, o->y, o->source_y, pending.height))
            return SNESRECOMP_PPU_INVALID;
    }
    /* Unreferenced runs must also be canonical, so later backend grouping
     * cannot accidentally treat reserved or invalid trailing data as geometry. */
    for (uint32_t i = 0; i < pending.axis_count; ++i)
        if (!pending.axes[i].count || pending.axes[i].reserved || pending.axes[i].step > 1)
            return SNESRECOMP_PPU_INVALID;
    const SnesRecompPpuIndexedLayout *previous = &job->indexed;
    const bool same_objects =
        job->indexed_valid && pending.obj_run_count == previous->obj_run_count &&
        !memcmp(pending.qualified_lines, previous->qualified_lines, sizeof pending.qualified_lines) &&
        (!pending.obj_run_count ||
         snesrecomp_u8_equal((const uint8_t *)pending.obj_runs, (const uint8_t *)previous->obj_runs,
                             (size_t)pending.obj_run_count * sizeof(*pending.obj_runs)));
    const bool same_geometry =
        job->indexed_valid && pending.width == previous->width && pending.height == previous->height &&
        pending.plane_count == previous->plane_count && pending.owner_planes == previous->owner_planes &&
        pending.claim_count == previous->claim_count && pending.object_count == previous->object_count &&
        pending.axis_count == previous->axis_count && pending.material_count == previous->material_count &&
        pending.band_count == previous->band_count &&
        (!pending.material_count ||
         (!memcmp(pending.materials, previous->materials,
                  (size_t)pending.material_count * sizeof(*pending.materials)) &&
          !memcmp(pending.band_materials, previous->band_materials,
                  (size_t)pending.band_count * pending.plane_count * sizeof(*pending.band_materials)))) &&
        !memcmp(pending.source_layers, previous->source_layers, sizeof pending.source_layers) &&
        !memcmp(pending.oam_owners, previous->oam_owners, 128) &&
        (!pending.claim_count ||
         snesrecomp_u8_equal((const uint8_t *)pending.claims, (const uint8_t *)previous->claims,
                             (size_t)pending.claim_count * sizeof(*pending.claims))) &&
        (!pending.object_count ||
         snesrecomp_u8_equal((const uint8_t *)pending.objects, (const uint8_t *)previous->objects,
                             (size_t)pending.object_count * sizeof(*pending.objects))) &&
        (!pending.axis_count ||
         snesrecomp_u8_equal((const uint8_t *)pending.axes, (const uint8_t *)previous->axes,
                             (size_t)pending.axis_count * sizeof(*pending.axes)));
    if (!same_geometry && job->view.indexed_geometry_version == UINT64_MAX)
        return SNESRECOMP_PPU_RESOURCE_LIMIT;
    if (!same_objects && job->view.indexed_obj_version == UINT64_MAX)
        return SNESRECOMP_PPU_RESOURCE_LIMIT;
    const unsigned next_geometry = same_geometry ? job->indexed_active : job->indexed_active ^ 1u;
    const unsigned next_objects = same_objects ? job->indexed_run_active : job->indexed_run_active ^ 1u;
    if (!same_objects && pending.obj_run_count)
        memmove(job->indexed_runs[next_objects], pending.obj_runs,
                (size_t)pending.obj_run_count * sizeof(*pending.obj_runs));
    if (!same_geometry) {
        if (pending.claim_count)
            memmove(job->indexed_claims[next_geometry], pending.claims,
                    (size_t)pending.claim_count * sizeof(*pending.claims));
        if (pending.object_count)
            memmove(job->indexed_objects[next_geometry], pending.objects,
                    (size_t)pending.object_count * sizeof(*pending.objects));
        if (pending.axis_count)
            memmove(job->indexed_axes[next_geometry], pending.axes,
                    (size_t)pending.axis_count * sizeof(*pending.axes));
        memmove(job->indexed_owners[next_geometry], pending.oam_owners, 128);
        if (pending.material_count) {
            memmove(job->indexed_materials[next_geometry], pending.materials,
                    (size_t)pending.material_count * sizeof(*pending.materials));
            memmove(job->indexed_band_materials[next_geometry], pending.band_materials,
                    (size_t)pending.band_count * pending.plane_count * sizeof(*pending.band_materials));
        }
    }
    snesrecomp_ppu_frame_retain(graphics);
    const SnesRecompPpuResult result = snesrecomp_ppu_job_freeze(job, frame, NULL, 0, NULL, 0, sequence);
    if (result != SNESRECOMP_PPU_OK) {
        snesrecomp_ppu_frame_release(graphics);
        return result;
    }
    pending.claims = job->indexed_claims[next_geometry];
    pending.objects = job->indexed_objects[next_geometry];
    pending.axes = job->indexed_axes[next_geometry];
    pending.oam_owners = job->indexed_owners[next_geometry];
    pending.obj_runs = job->indexed_runs[next_objects];
    pending.materials = job->indexed_materials[next_geometry];
    pending.band_materials = job->indexed_band_materials[next_geometry];
    job->indexed = pending;
    job->view.indexed_layout = &job->indexed;
    job->view.graphics_frame = graphics;
    job->view.indexed_geometry_version += !same_geometry;
    job->indexed_active = next_geometry;
    job->indexed_valid = true;
    job->view.indexed_obj_version += !same_objects;
    job->indexed_run_active = next_objects;
    return SNESRECOMP_PPU_OK;
}
