#include "nanai_qtgaka/core.h"
#include "nanai_qtgaka/mem_bounded.h"
#include "sakurascript_internal.h"

#include <stdalign.h>

struct nqg_ctx {
    nqg_fsm_state_t state;
    nqg_shiori_vtable_t shiori;
    nqg_ss_player_t player;
    nqg_input_event_t input_ring[NQG_MAX_INPUT_QUEUE];
    uint32_t input_head;
    uint32_t input_count;
    nqg_draw_list_t draw_list;
    nqg_tick_metrics_t metrics;
    uint64_t last_telemetry_event_ms;
    bool has_last_telemetry_event;
    int32_t last_speed_mm_per_s;
    int32_t viewport_w;
    int32_t viewport_h;
};

static nqg_slice_t nqg_make_lit(const char *lit, size_t len) {
    nqg_slice_t s;
    s.ptr = (const uint8_t *)lit;
    s.len = len;
    return s;
}

static void nqg_emit_safe_clear(nqg_ctx_t *ctx) {
    ctx->draw_list.cmd_count = 1U;
    ctx->draw_list.text_used = 0U;
    ctx->draw_list.cmds[0].kind = NQG_DRAW_CLEAR_SAFE;
    ctx->draw_list.cmds[0].scope_id = 0U;
    ctx->draw_list.cmds[0].surface_id = -1;
    ctx->draw_list.cmds[0].x = 0;
    ctx->draw_list.cmds[0].y = 0;
    ctx->draw_list.cmds[0].text_offset = 0U;
    ctx->draw_list.cmds[0].text_len = 0U;
}

static void nqg_rebuild_draw_list(nqg_ctx_t *ctx) {
    uint32_t count = 0U;

    if ((ctx->state == NQG_STATE_DEGRADED_SAFE) ||
        (ctx->state == NQG_STATE_FAULT_SAFE)) {
        nqg_emit_safe_clear(ctx);
        return;
    }

    ctx->draw_list.text_used = 0U;

    /* Scope 0 (sakura) surface command */
    ctx->draw_list.cmds[count].kind = NQG_DRAW_SURFACE;
    ctx->draw_list.cmds[count].scope_id = 0U;
    ctx->draw_list.cmds[count].surface_id = ctx->player.surface_ids[0];
    ctx->draw_list.cmds[count].x = (ctx->viewport_w > 240) ? (ctx->viewport_w - 240) : 0;
    ctx->draw_list.cmds[count].y = (ctx->viewport_h > 300) ? (ctx->viewport_h - 300) : 0;
    ctx->draw_list.cmds[count].text_offset = 0U;
    ctx->draw_list.cmds[count].text_len = 0U;
    count += 1U;

    /* Balloon text command if non-empty */
    if ((ctx->player.balloon_len > 0U) &&
        (ctx->player.balloon_len <= NQG_MAX_BALLOON_BYTES) &&
        (count < NQG_MAX_DRAW_CMDS)) {
        (void)nqg_mem_copy_checked(
            ctx->draw_list.text_pool,
            sizeof(ctx->draw_list.text_pool),
            ctx->player.balloon_buf,
            ctx->player.balloon_len);
        ctx->draw_list.text_used = (uint32_t)ctx->player.balloon_len;

        ctx->draw_list.cmds[count].kind = NQG_DRAW_BALLOON_TEXT;
        ctx->draw_list.cmds[count].scope_id = ctx->player.current_scope;
        ctx->draw_list.cmds[count].surface_id = ctx->player.surface_ids[ctx->player.current_scope & 1U];
        ctx->draw_list.cmds[count].x = 16;
        ctx->draw_list.cmds[count].y = 16;
        ctx->draw_list.cmds[count].text_offset = 0U;
        ctx->draw_list.cmds[count].text_len = (uint16_t)ctx->player.balloon_len;
        count += 1U;
    }

    ctx->draw_list.cmd_count = count;
}

static nqg_status_t nqg_dispatch_shiori_event(
    nqg_ctx_t *ctx,
    nqg_slice_t event_id,
    const nqg_telemetry_snapshot_t *telemetry) {
    uint8_t script_buf[NQG_MAX_SCRIPT_BYTES];
    size_t script_len = 0U;
    nqg_status_t st = NQG_OK;

    if (ctx->shiori.on_event == NULL) {
        return NQG_ERR_INVALID_STATE;
    }

    st = ctx->shiori.on_event(
        ctx->shiori.user_ctx,
        event_id,
        telemetry,
        script_buf,
        sizeof(script_buf),
        &script_len);

    if (st != NQG_OK) {
        ctx->metrics.consecutive_errors += 1U;
        if (ctx->metrics.consecutive_errors >= NQG_MAX_CONSECUTIVE_ERRS) {
            ctx->state = NQG_STATE_DEGRADED_SAFE;
            nqg_emit_safe_clear(ctx);
        }
        return st;
    }

    if (script_len > sizeof(script_buf)) {
        ctx->metrics.consecutive_errors += 1U;
        if (ctx->metrics.consecutive_errors >= NQG_MAX_CONSECUTIVE_ERRS) {
            ctx->state = NQG_STATE_DEGRADED_SAFE;
            nqg_emit_safe_clear(ctx);
        }
        return NQG_ERR_PARSE_LIMIT;
    }

    ctx->metrics.consecutive_errors = 0U;
    if (script_len > 0U) {
        nqg_slice_t slice;
        slice.ptr = script_buf;
        slice.len = script_len;
        st = nqg_ss_load(&ctx->player, slice, telemetry->monotonic_ms);
        if (st != NQG_OK) {
            ctx->state = NQG_STATE_DEGRADED_SAFE;
            nqg_emit_safe_clear(ctx);
            return st;
        }
    }

    return NQG_OK;
}

size_t nqg_ctx_required_bytes(void) {
    return sizeof(struct nqg_ctx);
}

size_t nqg_ctx_required_align(void) {
    return alignof(struct nqg_ctx);
}

nqg_status_t nqg_init(
    void *mem_block,
    size_t mem_bytes,
    const nqg_shiori_vtable_t *shiori,
    nqg_ctx_t **out_ctx) {
    uintptr_t addr = 0U;
    nqg_ctx_t *ctx = NULL;

    if ((mem_block == NULL) || (shiori == NULL) || (shiori->on_event == NULL) || (out_ctx == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }

    if (mem_bytes < sizeof(struct nqg_ctx)) {
        return NQG_ERR_OUT_OF_MEMORY;
    }

    addr = (uintptr_t)mem_block;
    if ((addr % alignof(struct nqg_ctx)) != 0U) {
        return NQG_ERR_INVALID_ARG;
    }

    ctx = (nqg_ctx_t *)mem_block;
    nqg_mem_zero(ctx, sizeof(*ctx));
    ctx->state = NQG_STATE_IDLE;
    ctx->shiori = *shiori;
    ctx->viewport_w = 800;
    ctx->viewport_h = 480;
    nqg_ss_reset(&ctx->player);
    nqg_rebuild_draw_list(ctx);

    *out_ctx = ctx;
    return NQG_OK;
}

nqg_status_t nqg_start(
    nqg_ctx_t *ctx,
    const nqg_telemetry_snapshot_t *initial_telemetry) {
    nqg_status_t st = NQG_OK;

    if ((ctx == NULL) || (initial_telemetry == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }
    if (ctx->state != NQG_STATE_IDLE) {
        return NQG_ERR_INVALID_STATE;
    }

    ctx->state = NQG_STATE_RUNNING;
    st = nqg_dispatch_shiori_event(
        ctx,
        nqg_make_lit("OnBoot", 6U),
        initial_telemetry);
    if (st != NQG_OK) {
        return st;
    }

    nqg_rebuild_draw_list(ctx);
    return NQG_OK;
}

nqg_status_t nqg_recover(nqg_ctx_t *ctx) {
    if (ctx == NULL) {
        return NQG_ERR_INVALID_ARG;
    }
    if (ctx->state != NQG_STATE_DEGRADED_SAFE) {
        return NQG_ERR_INVALID_STATE;
    }
    ctx->metrics.consecutive_errors = 0U;
    nqg_ss_reset(&ctx->player);
    ctx->state = NQG_STATE_RUNNING;
    nqg_rebuild_draw_list(ctx);
    return NQG_OK;
}

nqg_status_t nqg_push_input(
    nqg_ctx_t *ctx,
    const nqg_input_event_t *ev) {
    uint32_t tail = 0U;

    if ((ctx == NULL) || (ev == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }
    if (ctx->state != NQG_STATE_RUNNING) {
        return NQG_ERR_INVALID_STATE;
    }
    if (ctx->input_count >= NQG_MAX_INPUT_QUEUE) {
        return NQG_ERR_QUEUE_FULL;
    }

    tail = (ctx->input_head + ctx->input_count) % NQG_MAX_INPUT_QUEUE;
    ctx->input_ring[tail] = *ev;
    ctx->input_count += 1U;
    return NQG_OK;
}

nqg_status_t nqg_step_tick(
    nqg_ctx_t *ctx,
    const nqg_telemetry_snapshot_t *telemetry) {
    uint32_t processed_events = 0U;
    uint32_t processed_tokens = 0U;
    nqg_status_t last_st = NQG_OK;

    if ((ctx == NULL) || (telemetry == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }

    if (ctx->state == NQG_STATE_DEGRADED_SAFE) {
        nqg_emit_safe_clear(ctx);
        ctx->metrics.last_events_processed = 0U;
        ctx->metrics.last_tokens_processed = 0U;
        ctx->metrics.total_ticks += 1U;
        return NQG_OK;
    }

    if (ctx->state != NQG_STATE_RUNNING) {
        return NQG_ERR_INVALID_STATE;
    }

    /* 1. Drain bounded input queue */
    while ((processed_events < NQG_MAX_EVENTS_PER_TICK) && (ctx->input_count > 0U)) {
        const nqg_input_event_t ev = ctx->input_ring[ctx->input_head];
        ctx->input_head = (ctx->input_head + 1U) % NQG_MAX_INPUT_QUEUE;
        ctx->input_count -= 1U;
        processed_events += 1U;

        switch (ev.kind) {
            case NQG_INPUT_TAP:
                last_st = nqg_dispatch_shiori_event(
                    ctx, nqg_make_lit("OnMouseClick", 12U), telemetry);
                break;
            case NQG_INPUT_DOUBLE_TAP:
                last_st = nqg_dispatch_shiori_event(
                    ctx, nqg_make_lit("OnMouseDoubleClick", 18U), telemetry);
                break;
            case NQG_INPUT_VIEWPORT_RESIZE:
                if ((ev.x > 0) && (ev.y > 0)) {
                    ctx->viewport_w = ev.x;
                    ctx->viewport_h = ev.y;
                }
                break;
            case NQG_INPUT_NONE:
            default:
                break;
        }

        if (ctx->state != NQG_STATE_RUNNING) {
            break;
        }
    }

    /* 2. Rate-limited read-only telemetry delta check */
    if ((ctx->state == NQG_STATE_RUNNING) &&
        ((telemetry->valid_mask & NQG_TELEMETRY_VALID_SPEED) != 0U)) {
        const bool interval_ok =
            (!ctx->has_last_telemetry_event) ||
            ((telemetry->monotonic_ms >= ctx->last_telemetry_event_ms) &&
             ((telemetry->monotonic_ms - ctx->last_telemetry_event_ms) >= NQG_TELEMETRY_MIN_INTERVAL_MS));

        const int64_t diff64 =
            (int64_t)telemetry->speed_mm_per_s - (int64_t)ctx->last_speed_mm_per_s;
        const int64_t abs_diff = (diff64 < 0) ? -diff64 : diff64;

        if (interval_ok && (abs_diff >= 5000)) {
            ctx->last_speed_mm_per_s = telemetry->speed_mm_per_s;
            ctx->last_telemetry_event_ms = telemetry->monotonic_ms;
            ctx->has_last_telemetry_event = true;
            last_st = nqg_dispatch_shiori_event(
                ctx, nqg_make_lit("OnTelemetrySpeedDelta", 21U), telemetry);
        }
    }

    /* 3. Bounded SakuraScript token step */
    if (ctx->state == NQG_STATE_RUNNING) {
        const nqg_status_t ss_st = nqg_ss_step_bounded(
            &ctx->player,
            telemetry->monotonic_ms,
            NQG_MAX_TOKENS_PER_TICK,
            &processed_tokens);
        if (ss_st != NQG_OK) {
            last_st = ss_st;
            ctx->state = NQG_STATE_DEGRADED_SAFE;
        }
    }

    ctx->metrics.last_events_processed = processed_events;
    ctx->metrics.last_tokens_processed = processed_tokens;
    ctx->metrics.total_ticks += 1U;

    nqg_rebuild_draw_list(ctx);
    return last_st;
}

nqg_status_t nqg_get_draw_list(
    const nqg_ctx_t *ctx,
    const nqg_draw_list_t **out_list) {
    if ((ctx == NULL) || (out_list == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }
    *out_list = &ctx->draw_list;
    return NQG_OK;
}

nqg_fsm_state_t nqg_get_state(const nqg_ctx_t *ctx) {
    if (ctx == NULL) {
        return NQG_STATE_UNINIT;
    }
    return ctx->state;
}

nqg_status_t nqg_get_metrics(
    const nqg_ctx_t *ctx,
    nqg_tick_metrics_t *out_metrics) {
    if ((ctx == NULL) || (out_metrics == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }
    *out_metrics = ctx->metrics;
    return NQG_OK;
}

nqg_status_t nqg_shutdown(nqg_ctx_t *ctx) {
    if (ctx == NULL) {
        return NQG_ERR_INVALID_ARG;
    }
    ctx->input_count = 0U;
    ctx->input_head = 0U;
    nqg_ss_reset(&ctx->player);
    ctx->state = NQG_STATE_SHUTDOWN;
    nqg_emit_safe_clear(ctx);
    return NQG_OK;
}
