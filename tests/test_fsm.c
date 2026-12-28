#include "nanai_qtgaka/core.h"
#include "nanai_qtgaka/shiori_min.h"

#include <stdalign.h>
#include <stdio.h>
#include <string.h>

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                   \
        }                                                               \
    } while (0)

int main(void) {
    alignas(16) static uint8_t s_mem[4096];
    nqg_shiori_min_state_t shiori_state;
    nqg_shiori_vtable_t vtable;
    nqg_ctx_t *ctx = NULL;
    nqg_telemetry_snapshot_t snap;
    const nqg_draw_list_t *draw = NULL;

    nqg_shiori_min_init(&shiori_state, &vtable);
    (void)memset(&snap, 0, sizeof(snap));

    /* REQ-NQG-002: insufficient memory rejected safely */
    CHECK(nqg_init(s_mem, 16U, &vtable, &ctx) == NQG_ERR_OUT_OF_MEMORY);
    CHECK(nqg_init(NULL, sizeof(s_mem), &vtable, &ctx) == NQG_ERR_INVALID_ARG);
    CHECK(nqg_get_state(NULL) == NQG_STATE_UNINIT);

    /* REQ-NQG-003: UNINIT -> IDLE -> RUNNING */
    CHECK(nqg_ctx_required_bytes() <= sizeof(s_mem));
    CHECK(nqg_init(s_mem, sizeof(s_mem), &vtable, &ctx) == NQG_OK);
    CHECK(nqg_get_state(ctx) == NQG_STATE_IDLE);

    snap.monotonic_ms = 100ULL;
    CHECK(nqg_start(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_state(ctx) == NQG_STATE_RUNNING);
    CHECK(shiori_state.boot_count == 1U);

    /* REQ-NQG-007: 3 consecutive SHIORI faults -> DEGRADED_SAFE + NQG_DRAW_CLEAR_SAFE */
    shiori_state.inject_budget_fault = true;
    for (uint32_t i = 0U; i < NQG_MAX_CONSECUTIVE_ERRS; ++i) {
        nqg_input_event_t ev;
        ev.kind = NQG_INPUT_TAP;
        ev.x = 50;
        ev.y = 50;
        ev.scope_id = 0U;
        CHECK(nqg_push_input(ctx, &ev) == NQG_OK);
        snap.monotonic_ms += 16ULL;
        CHECK(nqg_step_tick(ctx, &snap) == NQG_ERR_SHIORI_BUDGET);
    }

    CHECK(nqg_get_state(ctx) == NQG_STATE_DEGRADED_SAFE);
    CHECK(nqg_get_draw_list(ctx, &draw) == NQG_OK);
    CHECK(draw->cmd_count == 1U);
    CHECK(draw->cmds[0].kind == NQG_DRAW_CLEAR_SAFE);

    /* Explicit recovery -> RUNNING */
    shiori_state.inject_budget_fault = false;
    CHECK(nqg_recover(ctx) == NQG_OK);
    CHECK(nqg_get_state(ctx) == NQG_STATE_RUNNING);

    /* Shutdown -> SHUTDOWN */
    CHECK(nqg_shutdown(ctx) == NQG_OK);
    CHECK(nqg_get_state(ctx) == NQG_STATE_SHUTDOWN);

    printf("test_fsm: PASS\n");
    return 0;
}
