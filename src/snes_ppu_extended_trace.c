#include "snes_ppu_trace_internal.h"
#include "snesrecomp_platform/snes_ppu_frame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* v17 is a bounded envelope around the existing capture codec. Both contexts
 * retain all raster extensions; there are no ABI-dependent structures on disk
 * and no recursive envelopes or temporary files. Diagnostic path only. */
static void PutPrimitive(uint8_t **p, const SnesRecompPpuPrimitive *r) {
    PutU16(p, r->source_x);
    PutU16(p, r->source_y);
    PutU16(p, r->x);
    PutU16(p, r->y);
    PutU16(p, r->width);
    PutU16(p, r->height);
    PutU16(p, r->priority);
    PutU16(p, r->material);
    PutU16(p, r->source);
    PutU16(p, r->owner);
    PutU8(p, r->kind);
    PutU8(p, r->reserved_byte);
    PutU16(p, r->reserved);
}
static void GetPrimitive(const uint8_t **p, SnesRecompPpuPrimitive *r) {
    r->source_x = GetU16(p);
    r->source_y = GetU16(p);
    r->x = GetU16(p);
    r->y = GetU16(p);
    r->width = GetU16(p);
    r->height = GetU16(p);
    r->priority = GetU16(p);
    r->material = GetU16(p);
    r->source = GetU16(p);
    r->owner = GetU16(p);
    r->kind = GetU8(p);
    r->reserved_byte = GetU8(p);
    r->reserved = GetU16(p);
}
static void PutSliver(uint8_t **p, const SnesRecompObjSliver *s) {
    PutU16(p, (uint16_t)s->screen_x);
    PutU16(p, s->line);
    PutU16(p, s->tile);
    PutU8(p, s->row);
    PutU8(p, s->palette_base);
    PutU8(p, s->priority);
    PutU8(p, s->flip_h);
    PutU8(p, s->oam_slot);
    PutU8(p, s->math_eligible);
}
static void GetSliver(const uint8_t **p, SnesRecompObjSliver *s) {
    s->screen_x = (int16_t)GetU16(p);
    s->line = GetU16(p);
    s->tile = GetU16(p);
    s->row = GetU8(p);
    s->palette_base = GetU8(p);
    s->priority = GetU8(p);
    s->flip_h = GetU8(p);
    s->oam_slot = GetU8(p);
    s->math_eligible = GetU8(p);
}
bool snesrecomp_ppu_trace_write_primitives(const char *path, const SnesRecompPpuJobView *v, uint32_t frame_id,
                                           uint32_t accepted, uint32_t reject_reason) {
    if (!path || !v->graphics_frame || v->overlay_count || v->source_count ||
        (v->blits && v->blits->rect_count))
        return false;
    const SnesRecompPpuFrame *frames[2] = {v->frame, v->graphics_frame};
    uint8_t *captures[2] = {NULL, NULL};
    size_t sizes[2] = {0, 0}, bytes = TRACE_PRIMITIVE_HEADER_BYTES;
    const SnesRecompObjFrame *objects[2];
    uint32_t flags = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (!snesrecomp_ppu_trace_encode_capture(captures + i, sizes + i,
                                                 snesrecomp_ppu_frame_capture(frames[i]), frame_id, accepted,
                                                 reject_reason, NULL)) {
            free(captures[0]);
            free(captures[1]);
            return false;
        }
        objects[i] = snesrecomp_ppu_frame_obj(frames[i]);
        if (objects[i]) {
            flags |= (1u | (objects[i]->range_over ? 2u : 0u) | (objects[i]->time_over ? 4u : 0u))
                     << (3u * i);
            bytes +=
                (size_t)objects[i]->count * 12u + snesrecomp_ppu_frame_capture(frames[i])->visible_height;
        }
        bytes += sizes[i];
    }
    bytes += (size_t)v->primitive_count * 24u + (size_t)v->material_count * 8u + (size_t)v->image_count * 8u;
    for (unsigned i = 0; i < v->image_count; ++i)
        bytes += (size_t)v->images[i].width * v->images[i].height * 4u;
    if (bytes > TRACE_PRIMITIVE_MAX_BYTES) {
        free(captures[0]);
        free(captures[1]);
        return false;
    }
    uint8_t *buf = calloc(1, bytes);
    if (!buf) {
        free(captures[0]);
        free(captures[1]);
        return false;
    }
    uint8_t *p = buf + TRACE_PRIMITIVE_HEADER_BYTES;
    for (unsigned i = 0; i < 2; ++i) {
        memcpy(p, captures[i], sizes[i]);
        p += sizes[i];
        free(captures[i]);
    }
    for (uint32_t i = 0; i < v->primitive_count; ++i)
        PutPrimitive(&p, v->primitives + i);
    for (unsigned i = 0; i < v->material_count; ++i) {
        const SnesRecompPpuMaterial *m = v->materials + i;
        PutU8(&p, m->main_enable);
        PutU8(&p, m->occluding_bg);
        PutU8(&p, m->brightness_reduction);
        PutU8(&p, m->flags);
        PutU32(&p, m->reserved);
    }
    for (unsigned i = 0; i < 2; ++i)
        if (objects[i]) {
            for (unsigned k = 0; k < objects[i]->count; ++k)
                PutSliver(&p, objects[i]->slivers + k);
            const unsigned height = snesrecomp_ppu_frame_capture(frames[i])->visible_height;
            memcpy(p, objects[i]->line_priority, height);
            p += height;
        }
    for (unsigned i = 0; i < v->image_count; ++i) {
        const SnesRecompPpuJobImage *image = v->images + i;
        PutU16(&p, image->width);
        PutU16(&p, image->height);
        PutU32(&p, (uint32_t)image->width * image->height);
    }
    for (unsigned i = 0; i < v->image_count; ++i) {
        const SnesRecompPpuJobImage *image = v->images + i;
        for (unsigned y = 0; y < image->height; ++y)
            for (unsigned x = 0; x < image->width; ++x)
                PutU32(&p, image->pixels[(size_t)y * image->pitch + x]);
    }
    const uint64_t hash =
        snesrecomp_ppu_trace_hash(buf + TRACE_PRIMITIVE_HEADER_BYTES, bytes - TRACE_PRIMITIVE_HEADER_BYTES);
    p = buf;
    memcpy(p, SNES_PPU_TRACE_MAGIC, SNES_PPU_TRACE_MAGIC_BYTES);
    p += SNES_PPU_TRACE_MAGIC_BYTES;
    PutU32(&p, SNES_PPU_TRACE_PRIMITIVE_JOB_VERSION);
    PutU32(&p, TRACE_PRIMITIVE_HEADER_BYTES);
    PutU64(&p, bytes);
    PutU32(&p, frame_id);
    PutU32(&p, accepted);
    PutU32(&p, reject_reason);
    PutU32(&p, (uint32_t)sizes[0]);
    PutU32(&p, (uint32_t)sizes[1]);
    PutU32(&p, v->primitive_count);
    PutU32(&p, v->material_count);
    PutU32(&p, v->image_count);
    PutU32(&p, objects[0] ? objects[0]->count : 0);
    PutU32(&p, objects[1] ? objects[1]->count : 0);
    PutU64(&p, v->sequence);
    PutU64(&p, hash);
    PutU32(&p, flags);
    return snesrecomp_ppu_trace_write_buffer(path, buf, bytes);
}
bool snesrecomp_ppu_trace_decode_primitives(uint8_t *buf, size_t bytes, SnesPpuTrace *out,
                                            SnesRecompPpuJob **job, char *error, size_t error_bytes) {
    if (!job) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "primitive trace requires job reader");
    }
    const uint8_t *p = buf + 16;
    const uint32_t header = GetU32(&p);
    const uint64_t total = GetU64(&p);
    if (header != TRACE_PRIMITIVE_HEADER_BYTES || total != bytes || bytes < header) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "primitive header layout mismatch");
    }
    const uint32_t frame_id = GetU32(&p), accepted = GetU32(&p), reason = GetU32(&p);
    const uint32_t sizes[2] = {GetU32(&p), GetU32(&p)};
    const uint32_t primitive_count = GetU32(&p), material_count = GetU32(&p), image_count = GetU32(&p);
    const uint32_t counts[2] = {GetU32(&p), GetU32(&p)};
    const uint64_t sequence = GetU64(&p), hash = GetU64(&p);
    const uint32_t flags = GetU32(&p);
    const size_t fixed = (size_t)sizes[0] + sizes[1] + (size_t)primitive_count * 24u +
                         (size_t)material_count * 8u + (size_t)image_count * 8u +
                         (size_t)(counts[0] + counts[1]) * 12u;
    if (!primitive_count || primitive_count > SNESRECOMP_PPU_JOB_MAX_PRIMITIVES || !material_count ||
        material_count > SNESRECOMP_PPU_JOB_MAX_MATERIALS || image_count > SNESRECOMP_PPU_JOB_MAX_IMAGES ||
        sizes[0] < TRACE_HEADER_V2_BYTES || sizes[1] < TRACE_HEADER_V2_BYTES ||
        sizes[0] > TRACE_LEGACY_MAX_BYTES || sizes[1] > TRACE_LEGACY_MAX_BYTES ||
        counts[0] > SNESRECOMP_OBJ_MAX_SLIVERS || counts[1] > SNESRECOMP_OBJ_MAX_SLIVERS || flags > 63u ||
        (!(flags & 1u) && ((flags & 6u) || counts[0])) || (!(flags & 8u) && ((flags & 48u) || counts[1])) ||
        fixed > bytes - header || snesrecomp_ppu_trace_hash(p, bytes - header) != hash) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "invalid primitive payload");
    }
    SnesPpuTrace traces[2] = {{0}, {0}};
    SnesRecompPpuFrame *frames[2] = {NULL, NULL};
    SnesRecompObjFrame objects[2] = {{0}, {0}};
    SnesRecompPpuPrimitive *primitives = NULL;
    SnesRecompPpuMaterial materials[SNESRECOMP_PPU_JOB_MAX_MATERIALS];
    SnesRecompPpuJobImage images[SNESRECOMP_PPU_JOB_MAX_IMAGES] = {0};
    uint32_t *pixels = NULL;
    SnesRecompPpuJob *decoded = NULL;
    bool ok = false;
    const char *failure = "primitive capture allocation failed";
    char failure_detail[128];
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t *copy = malloc(sizes[i]);
        if (!copy)
            goto cleanup;
        memcpy(copy, p, sizes[i]);
        p += sizes[i];
        if (!snesrecomp_ppu_trace_decode_capture(copy, sizes[i], traces + i, NULL, error, error_bytes)) {
            failure = "invalid nested primitive capture";
            goto cleanup;
        }
        failure = "primitive capture metadata mismatch";
        if (traces[i].frame_id != frame_id || traces[i].accepted != accepted ||
            traces[i].reject_reason != reason)
            goto cleanup;
    }
    size_t expected = header + fixed;
    for (unsigned i = 0; i < 2; ++i)
        if (flags & (1u << (3u * i)))
            expected += traces[i].capture.visible_height;
    if (expected > bytes)
        goto cleanup;
    failure = "primitive record allocation failed";
    primitives = calloc(primitive_count, sizeof *primitives);
    if (!primitives)
        goto cleanup;
    for (uint32_t i = 0; i < primitive_count; ++i)
        GetPrimitive(&p, primitives + i);
    for (unsigned i = 0; i < material_count; ++i) {
        SnesRecompPpuMaterial *m = materials + i;
        m->main_enable = GetU8(&p);
        m->occluding_bg = GetU8(&p);
        m->brightness_reduction = GetU8(&p);
        m->flags = GetU8(&p);
        m->reserved = GetU32(&p);
    }
    for (unsigned i = 0; i < 2; ++i)
        if (flags & (1u << (3u * i))) {
            objects[i].count = objects[i].capacity = counts[i];
            objects[i].line_capacity = traces[i].capture.visible_height;
            objects[i].slivers = counts[i] ? calloc(counts[i], sizeof *objects[i].slivers) : NULL;
            objects[i].line_priority = malloc(objects[i].line_capacity);
            if ((counts[i] && !objects[i].slivers) || !objects[i].line_priority)
                goto cleanup;
            for (unsigned k = 0; k < counts[i]; ++k)
                GetSliver(&p, objects[i].slivers + k);
            memcpy(objects[i].line_priority, p, objects[i].line_capacity);
            p += objects[i].line_capacity;
            objects[i].range_over = (flags & (2u << (3u * i))) != 0;
            objects[i].time_over = (flags & (4u << (3u * i))) != 0;
        }
    unsigned pixel_count = 0;
    for (unsigned i = 0; i < image_count; ++i) {
        images[i].width = GetU16(&p);
        images[i].height = GetU16(&p);
        images[i].pitch = images[i].width;
        const uint32_t count = GetU32(&p);
        if (!images[i].width || images[i].width > SNESRECOMP_PPU_MAX_WIDTH || !images[i].height ||
            images[i].height > SNES_PPU_MAX_BANDS || count != (uint32_t)images[i].width * images[i].height ||
            count > SNESRECOMP_PPU_JOB_MAX_PIXELS - pixel_count)
            goto cleanup;
        pixel_count += count;
    }
    failure = "primitive image payload size mismatch";
    if (expected + (size_t)pixel_count * 4u != bytes)
        goto cleanup;
    pixels = pixel_count ? malloc((size_t)pixel_count * sizeof *pixels) : NULL;
    if (pixel_count && !pixels)
        goto cleanup;
    unsigned at = 0;
    for (unsigned i = 0; i < image_count; ++i) {
        images[i].pixels = pixels + at;
        for (unsigned k = 0; k < (unsigned)images[i].width * images[i].height; ++k)
            pixels[at++] = GetU32(&p);
    }
    for (unsigned i = 0; i < 2; ++i) {
        frames[i] = snesrecomp_ppu_frame_create();
        failure = "primitive frame allocation failed";
        if (!frames[i])
            goto cleanup;
        const SnesRecompPpuResult result = snesrecomp_ppu_frame_freeze(
            frames[i], &traces[i].capture, flags & (1u << (3u * i)) ? objects + i : NULL, sequence);
        if (result != SNESRECOMP_PPU_OK) {
            failure = i ? "invalid primitive graphics frame" : "invalid primitive base frame";
            goto cleanup;
        }
    }
    decoded = snesrecomp_ppu_job_create_primitives(pixel_count, primitive_count);
    failure = "primitive job allocation failed";
    if (!decoded)
        goto cleanup;
    const SnesRecompPpuResult result = snesrecomp_ppu_job_freeze_primitives(
        decoded, frames[0], frames[1], images, (uint16_t)image_count, primitives, primitive_count, materials,
        (uint16_t)material_count, sequence);
    if (result != SNESRECOMP_PPU_OK) {
        snprintf(failure_detail, sizeof failure_detail,
                 "primitive records: %s (%u); count=%lu materials=%lu first=%u,%u/%u,%u z=%04x kind=%u "
                 "material=%u",
                 snesrecomp_ppu_result_text(result), (unsigned)result, (unsigned long)primitive_count,
                 (unsigned long)material_count, primitives[0].x, primitives[0].y, primitives[0].width,
                 primitives[0].height, primitives[0].priority, primitives[0].kind, primitives[0].material);
        failure = failure_detail;
        goto cleanup;
    }
    *out = traces[0];
    memset(traces, 0, sizeof traces[0]);
    out->format_version = SNES_PPU_TRACE_PRIMITIVE_JOB_VERSION;
    *job = decoded;
    decoded = NULL;
    ok = true;
cleanup:
    for (unsigned i = 0; i < 2; ++i) {
        snesrecomp_ppu_trace_free(traces + i);
        snesrecomp_ppu_frame_release(frames[i]);
        free(objects[i].slivers);
        free(objects[i].line_priority);
    }
    snesrecomp_ppu_job_release(decoded);
    free(primitives);
    free(pixels);
    free(buf);
    return ok || snesrecomp_ppu_trace_fail(out, error, error_bytes, failure);
}

/* Bounded field serialization; no SDK/host structure layout on disk. */
enum { TRACE_INDEXED_HEADER_BYTES = 152 };
static void PutIndexedClaim(uint8_t **p, const SnesRecompPpuIndexedClaim *r) {
    PutU16(p, r->x);
    PutU16(p, r->y);
    PutU16(p, r->width);
    PutU16(p, r->height);
    PutU16(p, r->owner);
    PutU8(p, r->plane);
    PutU8(p, r->coverage);
}
static void GetIndexedClaim(const uint8_t **p, SnesRecompPpuIndexedClaim *r) {
    r->x = GetU16(p);
    r->y = GetU16(p);
    r->width = GetU16(p);
    r->height = GetU16(p);
    r->owner = GetU16(p);
    r->plane = GetU8(p);
    r->coverage = GetU8(p);
}
static void PutIndexedObject(uint8_t **p, const SnesRecompPpuIndexedObject *r) {
    PutU32(p, (uint32_t)r->x);
    PutU32(p, (uint32_t)r->y);
    PutU32(p, r->x_first);
    PutU32(p, r->y_first);
    PutU16(p, r->source_x);
    PutU16(p, r->source_y);
    PutU16(p, r->owner);
    PutU16(p, r->x_count);
    PutU16(p, r->y_count);
    PutU8(p, r->plane);
    PutU8(p, r->reserved);
}
static void GetIndexedObject(const uint8_t **p, SnesRecompPpuIndexedObject *r) {
    r->x = (int32_t)GetU32(p);
    r->y = (int32_t)GetU32(p);
    r->x_first = GetU32(p);
    r->y_first = GetU32(p);
    r->source_x = GetU16(p);
    r->source_y = GetU16(p);
    r->owner = GetU16(p);
    r->x_count = GetU16(p);
    r->y_count = GetU16(p);
    r->plane = GetU8(p);
    r->reserved = GetU8(p);
}
bool snesrecomp_ppu_trace_write_indexed(const char *path, const SnesRecompPpuJobView *v, uint32_t frame_id,
                                        uint32_t accepted, uint32_t reason) {
    const SnesRecompPpuIndexedLayout *l = v->indexed_layout;
    if (!path || !l || !v->graphics_frame || v->image_count || v->overlay_count || v->source_count ||
        v->primitive_count || v->blits)
        return false;
    const SnesRecompPpuFrame *frames[] = {v->frame, v->graphics_frame};
    uint8_t *captures[2] = {NULL, NULL};
    size_t sizes[2] = {0, 0}, bytes = TRACE_INDEXED_HEADER_BYTES;
    const SnesRecompObjFrame *objects[2];
    uint32_t flags = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (!snesrecomp_ppu_trace_encode_capture(captures + i, sizes + i,
                                                 snesrecomp_ppu_frame_capture(frames[i]), frame_id, accepted,
                                                 reason, NULL)) {
            free(captures[0]);
            free(captures[1]);
            return false;
        }
        objects[i] = snesrecomp_ppu_frame_obj(frames[i]);
        if (objects[i]) {
            flags |= (1u | (objects[i]->range_over ? 2u : 0u) | (objects[i]->time_over ? 4u : 0u))
                     << (i * 3u);
            bytes +=
                (size_t)objects[i]->count * 12u + snesrecomp_ppu_frame_capture(frames[i])->visible_height;
        }
        bytes += sizes[i];
    }
    bytes += 128u + (size_t)l->claim_count * 12u + (size_t)l->object_count * 28u +
             (size_t)l->axis_count * 8u + (size_t)l->obj_run_count * 20u + (size_t)l->material_count * 8u +
             (size_t)l->band_count * l->plane_count * 2u;
    if (bytes > TRACE_PRIMITIVE_MAX_BYTES) {
        free(captures[0]);
        free(captures[1]);
        return false;
    }
    uint8_t *buf = calloc(1, bytes);
    if (!buf) {
        free(captures[0]);
        free(captures[1]);
        return false;
    }
    uint8_t *p = buf + TRACE_INDEXED_HEADER_BYTES;
    for (unsigned i = 0; i < 2; ++i) {
        memcpy(p, captures[i], sizes[i]);
        p += sizes[i];
        free(captures[i]);
    }
    for (unsigned i = 0; i < 2; ++i)
        if (objects[i]) {
            for (unsigned k = 0; k < objects[i]->count; ++k)
                PutSliver(&p, objects[i]->slivers + k);
            const unsigned height = snesrecomp_ppu_frame_capture(frames[i])->visible_height;
            memcpy(p, objects[i]->line_priority, height);
            p += height;
        }
    memcpy(p, l->oam_owners, 128);
    p += 128;
    for (uint32_t i = 0; i < l->claim_count; ++i)
        PutIndexedClaim(&p, l->claims + i);
    for (uint32_t i = 0; i < l->object_count; ++i)
        PutIndexedObject(&p, l->objects + i);
    for (uint32_t i = 0; i < l->axis_count; ++i) {
        const SnesRecompPpuAxisRun *r = l->axes + i;
        PutU16(&p, r->destination);
        PutU16(&p, r->source);
        PutU16(&p, r->count);
        PutU8(&p, r->step);
        PutU8(&p, r->reserved);
    }
    for (uint32_t i = 0; i < l->obj_run_count; ++i) {
        const SnesRecompPpuObjRun *r = l->obj_runs + i;
        PutSliver(&p, &r->sliver);
        PutU16(&p, r->owner);
        PutU8(&p, r->begin);
        PutU8(&p, r->end);
        PutU8(&p, r->overlay_begin);
        PutU8(&p, r->overlay_end);
        PutU8(&p, r->flags);
        PutU8(&p, r->reserved);
    }
    for (unsigned i = 0; i < l->material_count; ++i) {
        const SnesRecompPpuMaterial *m = l->materials + i;
        PutU8(&p, m->main_enable);
        PutU8(&p, m->occluding_bg);
        PutU8(&p, m->brightness_reduction);
        PutU8(&p, m->flags);
        PutU32(&p, m->reserved);
    }
    for (unsigned i = 0; i < (unsigned)l->band_count * l->plane_count; ++i)
        PutU16(&p, l->band_materials[i]);
    if ((size_t)(p - buf) != bytes) {
        free(buf);
        return false;
    }
    const uint64_t hash =
        snesrecomp_ppu_trace_hash(buf + TRACE_INDEXED_HEADER_BYTES, bytes - TRACE_INDEXED_HEADER_BYTES);
    p = buf;
    memcpy(p, SNES_PPU_TRACE_MAGIC, SNES_PPU_TRACE_MAGIC_BYTES);
    p += SNES_PPU_TRACE_MAGIC_BYTES;
    PutU32(&p, SNES_PPU_TRACE_INDEXED_JOB_VERSION);
    PutU32(&p, TRACE_INDEXED_HEADER_BYTES);
    PutU64(&p, bytes);
    PutU32(&p, frame_id);
    PutU32(&p, accepted);
    PutU32(&p, reason);
    PutU32(&p, (uint32_t)sizes[0]);
    PutU32(&p, (uint32_t)sizes[1]);
    PutU32(&p, l->claim_count);
    PutU32(&p, l->object_count);
    PutU32(&p, l->axis_count);
    PutU32(&p, l->obj_run_count);
    PutU32(&p, l->material_count);
    PutU32(&p, l->band_count);
    PutU32(&p, objects[0] ? objects[0]->count : 0);
    PutU32(&p, objects[1] ? objects[1]->count : 0);
    PutU64(&p, v->sequence);
    PutU64(&p, hash);
    PutU32(&p, flags);
    PutU16(&p, l->width);
    PutU16(&p, l->height);
    PutU8(&p, l->plane_count);
    PutU8(&p, l->owner_planes);
    PutU16(&p, l->reserved);
    for (unsigned i = 0; i < 5; ++i)
        PutU8(&p, l->source_layers[i]);
    PutU8(&p, 0);
    PutU16(&p, 0);
    for (unsigned i = 0; i < 8; ++i)
        PutU32(&p, l->qualified_lines[i]);
    PutU32(&p, 0);
    if ((size_t)(p - buf) != TRACE_INDEXED_HEADER_BYTES) {
        free(buf);
        return false;
    }
    return snesrecomp_ppu_trace_write_buffer(path, buf, bytes);
}
bool snesrecomp_ppu_trace_decode_indexed(uint8_t *buf, size_t bytes, SnesPpuTrace *out,
                                         SnesRecompPpuJob **job, char *error, size_t error_bytes) {
    if (!job || bytes < TRACE_INDEXED_HEADER_BYTES) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "indexed trace requires job reader/header");
    }
    const uint8_t *p = buf + 16;
    const uint32_t header = GetU32(&p);
    const uint64_t total = GetU64(&p);
    const uint32_t id = GetU32(&p), accepted = GetU32(&p), reason = GetU32(&p),
                   sizes[2] = {GetU32(&p), GetU32(&p)};
    SnesRecompPpuIndexedLayout l = {0};
    l.claim_count = GetU32(&p);
    l.object_count = GetU32(&p);
    l.axis_count = GetU32(&p);
    l.obj_run_count = GetU32(&p);
    const uint32_t materials = GetU32(&p), bands = GetU32(&p), counts[2] = {GetU32(&p), GetU32(&p)};
    const uint64_t sequence = GetU64(&p), hash = GetU64(&p);
    const uint32_t flags = GetU32(&p);
    l.width = GetU16(&p);
    l.height = GetU16(&p);
    l.plane_count = GetU8(&p);
    l.owner_planes = GetU8(&p);
    const uint16_t reserved = GetU16(&p);
    for (unsigned i = 0; i < 5; ++i)
        l.source_layers[i] = GetU8(&p);
    const uint8_t padding_byte = GetU8(&p);
    const uint16_t padding_word = GetU16(&p);
    for (unsigned i = 0; i < 8; ++i)
        l.qualified_lines[i] = GetU32(&p);
    const uint32_t trailing = GetU32(&p);
    if (header != TRACE_INDEXED_HEADER_BYTES || total != bytes || reserved || padding_byte || padding_word ||
        trailing || l.claim_count > SNESRECOMP_PPU_INDEXED_MAX_CLAIMS ||
        l.object_count > SNESRECOMP_PPU_INDEXED_MAX_OBJECTS ||
        l.axis_count > SNESRECOMP_PPU_INDEXED_MAX_AXES || l.obj_run_count > SNESRECOMP_OBJ_MAX_SLIVERS ||
        materials > SNESRECOMP_PPU_JOB_MAX_MATERIALS || bands > SNES_PPU_MAX_BANDS || !l.plane_count ||
        l.plane_count > 5 || counts[0] > SNESRECOMP_OBJ_MAX_SLIVERS ||
        counts[1] > SNESRECOMP_OBJ_MAX_SLIVERS || sizes[0] < TRACE_HEADER_V2_BYTES ||
        sizes[1] < TRACE_HEADER_V2_BYTES || sizes[0] > TRACE_LEGACY_MAX_BYTES ||
        sizes[1] > TRACE_LEGACY_MAX_BYTES || flags > 63 || (!(flags & 1) && ((flags & 6) || counts[0])) ||
        (!(flags & 8) && ((flags & 48) || counts[1])) ||
        snesrecomp_ppu_trace_hash(p, bytes - header) != hash) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "invalid indexed envelope");
    }
    l.material_count = (uint16_t)materials;
    l.band_count = (uint16_t)bands;
    size_t fixed = header + (size_t)sizes[0] + sizes[1] + 128u + (size_t)l.claim_count * 12u +
                   (size_t)l.object_count * 28u + (size_t)l.axis_count * 8u + (size_t)l.obj_run_count * 20u +
                   (size_t)materials * 8u + (size_t)bands * l.plane_count * 2u +
                   (size_t)(counts[0] + counts[1]) * 12u;
    if (fixed > bytes) {
        free(buf);
        return snesrecomp_ppu_trace_fail(out, error, error_bytes, "indexed payload size mismatch");
    }
    SnesPpuTrace traces[2] = {{0}, {0}};
    SnesRecompPpuFrame *frames[2] = {NULL, NULL};
    SnesRecompObjFrame objects[2] = {{0}, {0}};
    SnesRecompPpuJob *decoded = NULL;
    bool ok = false;
    SnesRecompPpuIndexedClaim *claims = NULL;
    SnesRecompPpuIndexedObject *placements = NULL;
    SnesRecompPpuAxisRun *axes = NULL;
    SnesRecompPpuObjRun *runs = NULL;
    SnesRecompPpuMaterial m[SNESRECOMP_PPU_JOB_MAX_MATERIALS];
    uint16_t mapping[SNES_PPU_MAX_BANDS * 5];
    uint8_t owners[128];
    const char *failure = "invalid indexed capture or payload";
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t *copy = malloc(sizes[i]);
        if (!copy)
            goto cleanup;
        memcpy(copy, p, sizes[i]);
        p += sizes[i];
        if (!snesrecomp_ppu_trace_decode_capture(copy, sizes[i], traces + i, NULL, error, error_bytes))
            goto cleanup;
        if (traces[i].frame_id != id || traces[i].accepted != accepted || traces[i].reject_reason != reason)
            goto cleanup;
        if (flags & (1u << (i * 3u)))
            fixed += traces[i].capture.visible_height;
    }
    if (fixed != bytes)
        goto cleanup;
    for (unsigned i = 0; i < 2; ++i)
        if (flags & (1u << (i * 3u))) {
            objects[i].count = objects[i].capacity = counts[i];
            objects[i].line_capacity = traces[i].capture.visible_height;
            objects[i].slivers = counts[i] ? calloc(counts[i], sizeof(*objects[i].slivers)) : NULL;
            objects[i].line_priority = malloc(objects[i].line_capacity);
            if ((counts[i] && !objects[i].slivers) || !objects[i].line_priority)
                goto cleanup;
            for (unsigned k = 0; k < counts[i]; ++k)
                GetSliver(&p, objects[i].slivers + k);
            memcpy(objects[i].line_priority, p, objects[i].line_capacity);
            p += objects[i].line_capacity;
            objects[i].range_over = (flags & (2u << (i * 3u))) != 0;
            objects[i].time_over = (flags & (4u << (i * 3u))) != 0;
        }
    memcpy(owners, p, 128);
    p += 128;
    claims = l.claim_count ? calloc(l.claim_count, sizeof(*claims)) : NULL;
    placements = l.object_count ? calloc(l.object_count, sizeof(*placements)) : NULL;
    axes = l.axis_count ? calloc(l.axis_count, sizeof(*axes)) : NULL;
    runs = l.obj_run_count ? calloc(l.obj_run_count, sizeof(*runs)) : NULL;
    if ((l.claim_count && !claims) || (l.object_count && !placements) || (l.axis_count && !axes) ||
        (l.obj_run_count && !runs))
        goto cleanup;
    for (unsigned i = 0; i < l.claim_count; ++i)
        GetIndexedClaim(&p, claims + i);
    for (unsigned i = 0; i < l.object_count; ++i)
        GetIndexedObject(&p, placements + i);
    for (unsigned i = 0; i < l.axis_count; ++i) {
        axes[i].destination = GetU16(&p);
        axes[i].source = GetU16(&p);
        axes[i].count = GetU16(&p);
        axes[i].step = GetU8(&p);
        axes[i].reserved = GetU8(&p);
    }
    for (unsigned i = 0; i < l.obj_run_count; ++i) {
        SnesRecompPpuObjRun *r = runs + i;
        GetSliver(&p, &r->sliver);
        r->owner = GetU16(&p);
        r->begin = GetU8(&p);
        r->end = GetU8(&p);
        r->overlay_begin = GetU8(&p);
        r->overlay_end = GetU8(&p);
        r->flags = GetU8(&p);
        r->reserved = GetU8(&p);
    }
    for (unsigned i = 0; i < materials; ++i) {
        m[i].main_enable = GetU8(&p);
        m[i].occluding_bg = GetU8(&p);
        m[i].brightness_reduction = GetU8(&p);
        m[i].flags = GetU8(&p);
        m[i].reserved = GetU32(&p);
    }
    for (unsigned i = 0; i < bands * l.plane_count; ++i)
        mapping[i] = GetU16(&p);
    l.claims = claims;
    l.objects = placements;
    l.axes = axes;
    l.obj_runs = runs;
    l.oam_owners = owners;
    l.materials = m;
    l.band_materials = mapping;
    for (unsigned i = 0; i < 2; ++i) {
        frames[i] = snesrecomp_ppu_frame_create();
        if (!frames[i])
            goto cleanup;
        if (snesrecomp_ppu_frame_freeze(frames[i], &traces[i].capture,
                                        flags & (1u << (i * 3u)) ? objects + i : NULL,
                                        sequence) != SNESRECOMP_PPU_OK)
            goto cleanup;
    }
    decoded = snesrecomp_ppu_job_create_indexed(l.claim_count ? l.claim_count : 1,
                                                l.object_count ? l.object_count : 1,
                                                l.axis_count ? l.axis_count : 1);
    if (!decoded ||
        snesrecomp_ppu_job_freeze_indexed(decoded, frames[0], frames[1], &l, sequence) != SNESRECOMP_PPU_OK)
        goto cleanup;
    *out = traces[0];
    memset(traces, 0, sizeof traces[0]);
    out->format_version = SNES_PPU_TRACE_INDEXED_JOB_VERSION;
    *job = decoded;
    decoded = NULL;
    ok = true;
cleanup:
    for (unsigned i = 0; i < 2; ++i) {
        snesrecomp_ppu_trace_free(traces + i);
        snesrecomp_ppu_frame_release(frames[i]);
        free(objects[i].slivers);
        free(objects[i].line_priority);
    }
    snesrecomp_ppu_job_release(decoded);
    free(claims);
    free(placements);
    free(axes);
    free(runs);
    free(buf);
    return ok || snesrecomp_ppu_trace_fail(out, error, error_bytes, failure);
}
