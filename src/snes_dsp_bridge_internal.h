#ifndef SNESRECOMP_DSP_BRIDGE_INTERNAL_H
#define SNESRECOMP_DSP_BRIDGE_INTERNAL_H

#include "dsp.h"

int sr_dsp_bridge_export_state(const Dsp *dsp, uint16_t *words);
int sr_dsp_bridge_import_state(Dsp *dsp, const uint16_t *words);

Dsp *sr_reference_dsp_init(uint8_t *ram);
void sr_reference_dsp_free(Dsp *dsp);
void sr_reference_dsp_reset(Dsp *dsp);
void sr_reference_dsp_cycle(Dsp *dsp);
uint8_t sr_reference_dsp_read(Dsp *dsp, uint8_t address);
void sr_reference_dsp_write(Dsp *dsp, uint8_t address, uint8_t value);
void sr_reference_dsp_saveload(Dsp *dsp, SaveLoadInfo *sli);
uint32_t sr_reference_dsp_available(const Dsp *dsp);
uint32_t sr_reference_dsp_getSamples(Dsp *dsp, int16_t *samples, int frames);
uint32_t sr_reference_dsp_trimSamples(Dsp *dsp, uint32_t keep);
void sr_reference_dsp_output_ring_save(const Dsp *dsp, DspOutputRing *out);
void sr_reference_dsp_output_ring_restore(Dsp *dsp, const DspOutputRing *in);
void sr_reference_dsp_output_ring_set_write(Dsp *dsp, uint32_t write);
uint32_t sr_reference_dsp_output_ring_write(const Dsp *dsp);

#endif
