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
    nqg_tick_metrics_t metrics;

    nqg_shiori_min_init(&shiori_state, &vtable);
    (void)memset(&snap, 0, sizeof(snap));
    snap.monotonic_ms = 0ULL;

    CHECK(nqg_init(s_mem, sizeof(s_mem), &vtable, &ctx) == NQG_OK);
    CHECK(nqg_start(ctx, &snap) == NQG_OK);

    /* REQ-NQG-004: Fill entire input queue (32 events) -> tick must process at most 16 */
    for (uint32_t i = 0U; i < NQG_MAX_INPUT_QUEUE; ++i) {
        nqg_input_event_t ev;
        ev.kind = NQG_INPUT_TAP;
        ev.x = (int32_t)i;
        ev.y = 0;
        ev.scope_id = 0U;
        CHECK(nqg_push_input(ctx, &ev) == NQG_OK);
    }
    /* Overflow push must fail cleanly with NQG_ERR_QUEUE_FULL */
    {
        nqg_input_event_t extra;
        extra.kind = NQG_INPUT_TAP;
        extra.x = 0;
        extra.y = 0;
        extra.scope_id = 0U;
        CHECK(nqg_push_input(ctx, &extra) == NQG_ERR_QUEUE_FULL);
    }

    snap.monotonic_ms = 16ULL;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_metrics(ctx, &metrics) == NQG_OK);
    CHECK(metrics.last_events_processed == NQG_MAX_EVENTS_PER_TICK);
    CHECK(metrics.last_tokens_processed <= NQG_MAX_TOKENS_PER_TICK);

    /* Second tick drains remaining 16 events */
    snap.monotonic_ms = 32ULL;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_metrics(ctx, &metrics) == NQG_OK);
    CHECK(metrics.last_events_processed == NQG_MAX_EVENTS_PER_TICK);

    /* REQ-NQG-006: Rapid speed deltas must be rate-limited to >= 1000 ms interval */
    snap.valid_mask = NQG_TELEMETRY_VALID_SPEED;
    snap.monotonic_ms = 100ULL;
    snap.speed_mm_per_s = 10000;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(shiori_state.telemetry_event_count == 1U);

    snap.monotonic_ms = 200ULL;
    snap.speed_mm_per_s = 25000;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(shiori_state.telemetry_event_count == 1U);

    snap.monotonic_ms = 1200ULL;
    snap.speed_mm_per_s = 25000;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(shiori_state.telemetry_event_count == 2U);

    CHECK(nqg_shutdown(ctx) == NQG_OK);
    printf("test_wcet_budget: PASS\n");
    return 0;
}
