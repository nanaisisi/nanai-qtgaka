#ifndef NANAI_QTGAKA_SHIORI_MIN_H
#define NANAI_QTGAKA_SHIORI_MIN_H

#include "nanai_qtgaka/core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t boot_count;
    uint32_t click_count;
    uint32_t telemetry_event_count;
    bool inject_budget_fault;
} nqg_shiori_min_state_t;

void nqg_shiori_min_init(
    nqg_shiori_min_state_t *state,
    nqg_shiori_vtable_t *out_vtable);

#ifdef __cplusplus
}
#endif

#endif /* NANAI_QTGAKA_SHIORI_MIN_H */
