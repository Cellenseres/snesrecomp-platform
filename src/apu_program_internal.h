#ifndef SNESRECOMP_APU_PROGRAM_INTERNAL_H
#define SNESRECOMP_APU_PROGRAM_INTERNAL_H

#include "apu.h"
#include "snesrecomp_platform/apu_program.h"

typedef struct SnesRecompApuProgramControl {
    const SnesRecompApuProgram *program;
    uint32_t capabilities;
    bool poked;
} SnesRecompApuProgramControl;

extern SnesRecompApuProgramControl sr_apu_program_control;

static inline void sr_apu_program_poke(void) {
    sr_apu_program_control.poked = true;
}

uint8_t sr_apu_program_step_opcode(Apu *apu);
bool sr_apu_program_take_over(Apu *apu);
void sr_apu_program_saveload(Apu *apu, SaveLoadInfo *sli);
uint32_t sr_apu_program_skip_until(Apu *apu, uint64_t target, uint32_t max_cycles);

#if defined(SNESRECOMP_PLATFORM_APU_CPU_SPANS)
extern Apu *sr_apu_program_span_owner;
void sr_apu_program_finish_span_before_access(void);
static inline void sr_apu_program_span_before_access(const Apu *apu) {
    (void)apu;
    if (sr_apu_program_span_owner)
        sr_apu_program_finish_span_before_access();
}
bool sr_apu_program_span_target(Apu *apu, uint64_t target, uint32_t maximum);
#else
static inline void sr_apu_program_span_before_access(const Apu *apu) {
    (void)apu;
}
#endif

#endif
