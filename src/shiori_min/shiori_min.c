#include "nanai_qtgaka/shiori_min.h"
#include "nanai_qtgaka/mem_bounded.h"

static bool nqg_slice_equals_lit(nqg_slice_t s, const char *lit, size_t lit_len) {
    if ((s.len != lit_len) || (s.ptr == NULL)) {
        return false;
    }
    return nqg_mem_equal(s.ptr, lit, lit_len);
}

static nqg_status_t nqg_write_script(
    const char *text,
    size_t text_len,
    uint8_t *out_buf,
    size_t out_cap,
    size_t *out_len) {
    if (!nqg_mem_copy_checked(out_buf, out_cap, text, text_len)) {
        return NQG_ERR_OUT_OF_MEMORY;
    }
    *out_len = text_len;
    return NQG_OK;
}

static nqg_status_t nqg_shiori_min_on_event(
    void *user_ctx,
    nqg_slice_t event_id,
    const nqg_telemetry_snapshot_t *telemetry,
    uint8_t *out_script_buf,
    size_t out_script_cap,
    size_t *out_script_len) {
    nqg_shiori_min_state_t *st = (nqg_shiori_min_state_t *)user_ctx;

    if ((st == NULL) || (telemetry == NULL) || (out_script_buf == NULL) || (out_script_len == NULL)) {
        return NQG_ERR_INVALID_ARG;
    }

    *out_script_len = 0U;

    if (st->inject_budget_fault) {
        return NQG_ERR_SHIORI_BUDGET;
    }

    if (nqg_slice_equals_lit(event_id, "OnBoot", 6U)) {
        static const char kBoot[] = "\\0\\s[0]nanai-qtgaka ready.\\w2\\nEmbedded baseware online.\\e";
        st->boot_count += 1U;
        return nqg_write_script(kBoot, sizeof(kBoot) - 1U, out_script_buf, out_script_cap, out_script_len);
    }

    if (nqg_slice_equals_lit(event_id, "OnMouseClick", 12U)) {
        static const char kClick[] = "\\0\\s[1]Click acknowledged.\\e";
        st->click_count += 1U;
        return nqg_write_script(kClick, sizeof(kClick) - 1U, out_script_buf, out_script_cap, out_script_len);
    }

    if (nqg_slice_equals_lit(event_id, "OnMouseDoubleClick", 18U)) {
        static const char kDbl[] = "\\0\\s[0]Double tap acknowledged.\\e";
        st->click_count += 1U;
        return nqg_write_script(kDbl, sizeof(kDbl) - 1U, out_script_buf, out_script_cap, out_script_len);
    }

    if (nqg_slice_equals_lit(event_id, "OnTelemetrySpeedDelta", 21U)) {
        static const char kSpeed[] = "\\0\\s[2]Speed delta detected.\\e";
        st->telemetry_event_count += 1U;
        return nqg_write_script(kSpeed, sizeof(kSpeed) - 1U, out_script_buf, out_script_cap, out_script_len);
    }

    return NQG_OK;
}

void nqg_shiori_min_init(
    nqg_shiori_min_state_t *state,
    nqg_shiori_vtable_t *out_vtable) {
    if ((state == NULL) || (out_vtable == NULL)) {
        return;
    }
    nqg_mem_zero(state, sizeof(*state));
    out_vtable->user_ctx = state;
    out_vtable->on_event = nqg_shiori_min_on_event;
}
