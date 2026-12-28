#include "sakurascript_internal.h"
#include "nanai_qtgaka/mem_bounded.h"

static void nqg_ss_append_byte(nqg_ss_player_t *player, uint8_t ch) {
    if (player->balloon_len < NQG_MAX_BALLOON_BYTES) {
        player->balloon_buf[player->balloon_len] = ch;
        player->balloon_len += 1U;
    }
}

static bool nqg_ss_parse_bracket_i32(
    const uint8_t *buf,
    size_t len,
    size_t *cursor,
    int32_t *out_value) {
    size_t pos = *cursor;
    bool negative = false;
    uint32_t acc = 0U;
    uint32_t digits = 0U;

    if ((pos >= len) || (buf[pos] != (uint8_t)'[')) {
        return false;
    }
    pos += 1U;

    if ((pos < len) && (buf[pos] == (uint8_t)'-')) {
        negative = true;
        pos += 1U;
    }

    while ((pos < len) && (digits < 9U)) {
        const uint8_t c = buf[pos];
        if ((c >= (uint8_t)'0') && (c <= (uint8_t)'9')) {
            acc = (acc * 10U) + (uint32_t)(c - (uint8_t)'0');
            digits += 1U;
            pos += 1U;
        } else {
            break;
        }
    }

    /* Skip until closing bracket within bounded scan */
    {
        uint32_t skip = 0U;
        while ((pos < len) && (buf[pos] != (uint8_t)']') && (skip < 32U)) {
            pos += 1U;
            skip += 1U;
        }
    }

    if ((pos >= len) || (buf[pos] != (uint8_t)']') || (digits == 0U)) {
        return false;
    }

    *cursor = pos + 1U;
    if (negative) {
        *out_value = -(int32_t)acc;
    } else {
        *out_value = (int32_t)acc;
    }
    return true;
}

void nqg_ss_reset(nqg_ss_player_t *player) {
    if (player == NULL) {
        return;
    }
    nqg_mem_zero(player, sizeof(*player));
    player->surface_ids[0] = 0;
    player->surface_ids[1] = 10;
}

nqg_status_t nqg_ss_load(
    nqg_ss_player_t *player,
    nqg_slice_t script,
    uint64_t now_ms) {
    if ((player == NULL) || ((script.len > 0U) && (script.ptr == NULL))) {
        return NQG_ERR_INVALID_ARG;
    }
    if (script.len > NQG_MAX_SCRIPT_BYTES) {
        return NQG_ERR_PARSE_LIMIT;
    }

    if (script.len > 0U) {
        if (!nqg_mem_copy_checked(
                player->script_buf, sizeof(player->script_buf), script.ptr, script.len)) {
            return NQG_ERR_PARSE_LIMIT;
        }
    }
    player->script_len = script.len;
    player->cursor = 0U;
    player->balloon_len = 0U;
    player->current_scope = 0U;
    player->wait_until_ms = now_ms;
    player->active = (script.len > 0U);
    return NQG_OK;
}

nqg_status_t nqg_ss_step_bounded(
    nqg_ss_player_t *player,
    uint64_t now_ms,
    uint32_t max_tokens,
    uint32_t *out_tokens_processed) {
    uint32_t processed = 0U;

    if ((player == NULL) || (out_tokens_processed == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }

    *out_tokens_processed = 0U;

    if (!player->active) {
        return NQG_OK;
    }

    if (now_ms < player->wait_until_ms) {
        return NQG_OK;
    }

    if (max_tokens > NQG_MAX_TOKENS_PER_TICK) {
        max_tokens = NQG_MAX_TOKENS_PER_TICK;
    }

    while ((processed < max_tokens) && (player->cursor < player->script_len)) {
        const uint8_t ch = player->script_buf[player->cursor];
        processed += 1U;

        if (ch != (uint8_t)'\\') {
            nqg_ss_append_byte(player, ch);
            player->cursor += 1U;
            continue;
        }

        /* Escape sequence: require at least one following byte */
        if ((player->cursor + 1U) >= player->script_len) {
            player->cursor = player->script_len;
            player->active = false;
            break;
        }

        const uint8_t tag = player->script_buf[player->cursor + 1U];
        player->cursor += 2U;

        if ((tag == (uint8_t)'0') || (tag == (uint8_t)'h')) {
            player->current_scope = 0U;
        } else if ((tag == (uint8_t)'1') || (tag == (uint8_t)'u')) {
            player->current_scope = 1U;
        } else if (tag == (uint8_t)'n') {
            nqg_ss_append_byte(player, (uint8_t)'\n');
        } else if (tag == (uint8_t)'c') {
            player->balloon_len = 0U;
        } else if (tag == (uint8_t)'e') {
            player->active = false;
            break;
        } else if (tag == (uint8_t)'\\') {
            nqg_ss_append_byte(player, (uint8_t)'\\');
        } else if (tag == (uint8_t)'s') {
            int32_t sid = 0;
            if (nqg_ss_parse_bracket_i32(
                    player->script_buf, player->script_len, &player->cursor, &sid)) {
                player->surface_ids[player->current_scope & 1U] = sid;
            } else if (player->cursor < player->script_len) {
                const uint8_t d = player->script_buf[player->cursor];
                if ((d >= (uint8_t)'0') && (d <= (uint8_t)'9')) {
                    player->surface_ids[player->current_scope & 1U] =
                        (int32_t)(d - (uint8_t)'0');
                    player->cursor += 1U;
                }
            }
        } else if (tag == (uint8_t)'w') {
            if (player->cursor < player->script_len) {
                const uint8_t d = player->script_buf[player->cursor];
                if ((d >= (uint8_t)'1') && (d <= (uint8_t)'9')) {
                    const uint64_t wait_ms = (uint64_t)(d - (uint8_t)'0') * 50ULL;
                    player->cursor += 1U;
                    player->wait_until_ms = now_ms + wait_ms;
                    break;
                }
            }
        } else if (tag == (uint8_t)'_') {
            if ((player->cursor < player->script_len) &&
                (player->script_buf[player->cursor] == (uint8_t)'w')) {
                int32_t wait_ms_i32 = 0;
                player->cursor += 1U;
                if (nqg_ss_parse_bracket_i32(
                        player->script_buf, player->script_len, &player->cursor, &wait_ms_i32)) {
                    if ((wait_ms_i32 > 0) && (wait_ms_i32 <= 10000)) {
                        player->wait_until_ms = now_ms + (uint64_t)wait_ms_i32;
                        break;
                    }
                }
            }
        } else {
            /* Unknown tag ignored safely without failing the frame */
        }
    }

    if (player->cursor >= player->script_len) {
        player->active = false;
    }

    *out_tokens_processed = processed;
    return NQG_OK;
}
