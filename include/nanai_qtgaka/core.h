#ifndef NANAI_QTGAKA_CORE_H
#define NANAI_QTGAKA_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__) || defined(__clang__)
#define NQG_NODISCARD __attribute__((warn_unused_result))
#else
#define NQG_NODISCARD
#endif

#define NQG_MAX_DRAW_CMDS         (64U)
#define NQG_MAX_BALLOON_BYTES     (512U)
#define NQG_MAX_SCRIPT_BYTES      (512U)
#define NQG_MAX_INPUT_QUEUE       (32U)
#define NQG_MAX_EVENTS_PER_TICK   (16U)
#define NQG_MAX_TOKENS_PER_TICK   (32U)
#define NQG_MAX_CONSECUTIVE_ERRS  (3U)
#define NQG_TELEMETRY_MIN_INTERVAL_MS (1000U)

#define NQG_TELEMETRY_VALID_SPEED    (1U << 0U)
#define NQG_TELEMETRY_VALID_ALTITUDE (1U << 1U)
#define NQG_TELEMETRY_VALID_TEMP     (1U << 2U)

typedef enum {
    NQG_OK = 0,
    NQG_ERR_INVALID_ARG = 1,
    NQG_ERR_OUT_OF_MEMORY = 2,
    NQG_ERR_INVALID_STATE = 3,
    NQG_ERR_QUEUE_FULL = 4,
    NQG_ERR_PARSE_LIMIT = 5,
    NQG_ERR_SHIORI_BUDGET = 6,
    NQG_ERR_BAD_ASSET = 7
} nqg_status_t;

typedef enum {
    NQG_STATE_UNINIT = 0,
    NQG_STATE_IDLE = 1,
    NQG_STATE_RUNNING = 2,
    NQG_STATE_DEGRADED_SAFE = 3,
    NQG_STATE_FAULT_SAFE = 4,
    NQG_STATE_SHUTDOWN = 5
} nqg_fsm_state_t;

typedef struct {
    const uint8_t *ptr;
    size_t len;
} nqg_slice_t;

/* Unidirectional, read-only sanitized telemetry snapshot */
typedef struct {
    uint64_t monotonic_ms;
    int32_t speed_mm_per_s;
    int32_t altitude_mm;
    int16_t ambient_temp_deci_c;
    uint32_t valid_mask;
} nqg_telemetry_snapshot_t;

typedef enum {
    NQG_INPUT_NONE = 0,
    NQG_INPUT_TAP = 1,
    NQG_INPUT_DOUBLE_TAP = 2,
    NQG_INPUT_VIEWPORT_RESIZE = 3
} nqg_input_kind_t;

typedef struct {
    nqg_input_kind_t kind;
    int32_t x;
    int32_t y;
    uint16_t scope_id;
} nqg_input_event_t;

typedef enum {
    NQG_DRAW_CLEAR_SAFE = 0,
    NQG_DRAW_SURFACE = 1,
    NQG_DRAW_BALLOON_TEXT = 2
} nqg_draw_kind_t;

typedef struct {
    nqg_draw_kind_t kind;
    uint16_t scope_id;
    int32_t surface_id;
    int32_t x;
    int32_t y;
    uint16_t text_offset;
    uint16_t text_len;
} nqg_draw_cmd_t;

typedef struct {
    nqg_draw_cmd_t cmds[NQG_MAX_DRAW_CMDS];
    uint32_t cmd_count;
    uint8_t text_pool[NQG_MAX_BALLOON_BYTES];
    uint32_t text_used;
} nqg_draw_list_t;

/* Bounded C ABI extension contract (no arbitrary native DLL loading) */
typedef struct {
    void *user_ctx;
    nqg_status_t (*on_event)(
        void *user_ctx,
        nqg_slice_t event_id,
        const nqg_telemetry_snapshot_t *telemetry,
        uint8_t *out_script_buf,
        size_t out_script_cap,
        size_t *out_script_len);
} nqg_shiori_vtable_t;

typedef struct {
    uint32_t last_events_processed;
    uint32_t last_tokens_processed;
    uint32_t consecutive_errors;
    uint32_t total_ticks;
} nqg_tick_metrics_t;

typedef struct nqg_ctx nqg_ctx_t;

size_t nqg_ctx_required_bytes(void);
size_t nqg_ctx_required_align(void);

NQG_NODISCARD nqg_status_t nqg_init(
    void *mem_block,
    size_t mem_bytes,
    const nqg_shiori_vtable_t *shiori,
    nqg_ctx_t **out_ctx);

NQG_NODISCARD nqg_status_t nqg_start(
    nqg_ctx_t *ctx,
    const nqg_telemetry_snapshot_t *initial_telemetry);

NQG_NODISCARD nqg_status_t nqg_recover(nqg_ctx_t *ctx);

NQG_NODISCARD nqg_status_t nqg_push_input(
    nqg_ctx_t *ctx,
    const nqg_input_event_t *ev);

NQG_NODISCARD nqg_status_t nqg_step_tick(
    nqg_ctx_t *ctx,
    const nqg_telemetry_snapshot_t *telemetry);

NQG_NODISCARD nqg_status_t nqg_get_draw_list(
    const nqg_ctx_t *ctx,
    const nqg_draw_list_t **out_list);

nqg_fsm_state_t nqg_get_state(const nqg_ctx_t *ctx);

NQG_NODISCARD nqg_status_t nqg_get_metrics(
    const nqg_ctx_t *ctx,
    nqg_tick_metrics_t *out_metrics);

NQG_NODISCARD nqg_status_t nqg_shutdown(nqg_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* NANAI_QTGAKA_CORE_H */
