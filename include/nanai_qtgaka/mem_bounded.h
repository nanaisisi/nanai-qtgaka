#ifndef NANAI_QTGAKA_MEM_BOUNDED_H
#define NANAI_QTGAKA_MEM_BOUNDED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline void nqg_mem_zero(void *dst, size_t dst_bytes) {
    uint8_t *p = (uint8_t *)dst;
    if (p == NULL) {
        return;
    }
    for (size_t i = 0U; i < dst_bytes; ++i) {
        p[i] = 0U;
    }
}

static inline bool nqg_mem_copy_checked(
    void *dst,
    size_t dst_cap,
    const void *src,
    size_t len) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (len == 0U) {
        return true;
    }
    if ((d == NULL) || (s == NULL) || (len > dst_cap)) {
        return false;
    }
    for (size_t i = 0U; i < len; ++i) {
        d[i] = s[i];
    }
    return true;
}

static inline bool nqg_mem_equal(const void *a, const void *b, size_t len) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    if (len == 0U) {
        return true;
    }
    if ((pa == NULL) || (pb == NULL)) {
        return false;
    }
    for (size_t i = 0U; i < len; ++i) {
        if (pa[i] != pb[i]) {
            return false;
        }
    }
    return true;
}

#endif /* NANAI_QTGAKA_MEM_BOUNDED_H */
