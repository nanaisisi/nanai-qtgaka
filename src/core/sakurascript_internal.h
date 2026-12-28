#ifndef NANAI_QTGAKA_SAKURASCRIPT_INTERNAL_H
#define NANAI_QTGAKA_SAKURASCRIPT_INTERNAL_H

#include "nanai_qtgaka/core.h"

typedef struct {
    uint8_t script_buf[NQG_MAX_SCRIPT_BYTES];
    size_t script_len;
    size_t cursor;
    bool active;
    uint16_t current_scope;
    int32_t surface_ids[2];
    uint8_t balloon_buf[NQG_MAX_BALLOON_BYTES];
    size_t balloon_len;
    uint64_t wait_until_ms;
} nqg_ss_player_t;

void nqg_ss_reset(nqg_ss_player_t *player);

NQG_NODISCARD nqg_status_t nqg_ss_load(
    nqg_ss_player_t *player,
    nqg_slice_t script,
    uint64_t now_ms);

NQG_NODISCARD nqg_status_t nqg_ss_step_bounded(
    nqg_ss_player_t *player,
    uint64_t now_ms,
    uint32_t max_tokens,
    uint32_t *out_tokens_processed);

#endif /* NANAI_QTGAKA_SAKURASCRIPT_INTERNAL_H */
