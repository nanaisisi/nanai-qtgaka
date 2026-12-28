#include "nanai_qtgaka/core.h"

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

typedef struct {
    const char *script;
    size_t len;
} stub_shiori_t;

static nqg_status_t stub_on_event(
    void *user_ctx,
    nqg_slice_t event_id,
    const nqg_telemetry_snapshot_t *telemetry,
    uint8_t *out_buf,
    size_t out_cap,
    size_t *out_len) {
    const stub_shiori_t *s = (const stub_shiori_t *)user_ctx;
    (void)event_id;
    (void)telemetry;
    if (s->len > out_cap) {
        return NQG_ERR_OUT_OF_MEMORY;
    }
    (void)memcpy(out_buf, s->script, s->len);
    *out_len = s->len;
    return NQG_OK;
}

int main(void) {
    alignas(16) static uint8_t s_mem[4096];
    static const char kScript[] = "\\0\\s[5]Hello\\w2\\nWorld\\cClean\\e";
    stub_shiori_t stub;
    nqg_shiori_vtable_t vtable;
    nqg_ctx_t *ctx = NULL;
    nqg_telemetry_snapshot_t snap;
    const nqg_draw_list_t *draw = NULL;

    stub.script = kScript;
    stub.len = sizeof(kScript) - 1U;
    vtable.user_ctx = &stub;
    vtable.on_event = stub_on_event;

    (void)memset(&snap, 0, sizeof(snap));
    snap.monotonic_ms = 1000ULL;

    CHECK(nqg_init(s_mem, sizeof(s_mem), &vtable, &ctx) == NQG_OK);
    CHECK(nqg_start(ctx, &snap) == NQG_OK);

    /* Tick 1: executes up to \w2 (100 ms wait), sets surface 5 and text "Hello" */
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_draw_list(ctx, &draw) == NQG_OK);
    CHECK(draw->cmd_count == 2U);
    CHECK(draw->cmds[0].surface_id == 5);
    CHECK(draw->cmds[1].text_len == 5U);
    CHECK(memcmp(draw->text_pool, "Hello", 5U) == 0);

    /* Tick 2: still inside wait window (1050 < 1100), text unchanged */
    snap.monotonic_ms = 1050ULL;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_draw_list(ctx, &draw) == NQG_OK);
    CHECK(draw->cmds[1].text_len == 5U);

    /* Tick 3: after wait window (1120 >= 1100), \c clears and outputs "Clean" */
    snap.monotonic_ms = 1120ULL;
    CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
    CHECK(nqg_get_draw_list(ctx, &draw) == NQG_OK);
    CHECK(draw->cmds[1].text_len == 5U);
    CHECK(memcmp(draw->text_pool, "Clean", 5U) == 0);

    /* REQ-NQG-005: truncated / malformed escape sequence handled safely */
    static const char kBroken[] = "\\0\\s[999999999999999\\";
    stub.script = kBroken;
    stub.len = sizeof(kBroken) - 1U;
    {
        nqg_input_event_t ev;
        ev.kind = NQG_INPUT_TAP;
        ev.x = 10;
        ev.y = 10;
        ev.scope_id = 0U;
        CHECK(nqg_push_input(ctx, &ev) == NQG_OK);
        snap.monotonic_ms = 1200ULL;
        CHECK(nqg_step_tick(ctx, &snap) == NQG_OK);
        CHECK(nqg_get_state(ctx) == NQG_STATE_RUNNING);
    }

    CHECK(nqg_shutdown(ctx) == NQG_OK);
    printf("test_sakurascript: PASS\n");
    return 0;
}
