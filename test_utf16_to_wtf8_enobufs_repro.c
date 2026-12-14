/*
 * Standalone regression test for uv_utf16_to_wtf8() returning an inflated
 * *target_len_ptr on UV_ENOBUFS when the first UTF-16 code point does not fit
 * into the caller-supplied buffer.
 *
 * In src/idna.c:uv_utf16_to_wtf8(), target_len is initialized to the caller's
 * buffer capacity (*target_len_ptr) to compute target_end, but is never reset
 * to 0 before the loop. If the very first character (a 2-, 3-, or 4-byte WTF-8
 * sequence) triggers early break on target == target_end, line 541 never runs,
 * so *target_len_ptr is set to (initial_capacity + full_required_length).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uv.h"

void* uv__malloc(size_t size) { return malloc(size); }
void uv__free(void* ptr) { free(ptr); }

static int check_case(const char *label, const uint16_t *u16, ssize_t slen, size_t cap) {
    size_t exact = uv_utf16_length_as_wtf8(u16, slen);
    char buf[64];
    memset(buf, 0xAA, sizeof(buf));
    char *p = buf;
    size_t tlen = cap;
    int rc = uv_utf16_to_wtf8(u16, slen, &p, &tlen);
    if (rc != UV_ENOBUFS) {
        fprintf(stderr, "FAIL %s (cap=%zu): rc=%d, want UV_ENOBUFS (%d)\n", label, cap, rc, UV_ENOBUFS);
        return 1;
    }
    if (tlen != exact) {
        fprintf(stderr, "FAIL %s (cap=%zu): *target_len_ptr=%zu, want %zu\n", label, cap, tlen, exact);
        return 1;
    }
    if ((unsigned char)buf[cap + 1] != 0xAA) {
        fprintf(stderr, "FAIL %s (cap=%zu): canary overwritten\n", label, cap);
        return 1;
    }
    return 0;
}

int main(void) {
    int failures = 0;

    /* 1. 2-byte UTF-8 char U+00E9 (exact=2) with cap=1 */
    {
        const uint16_t u16[] = { 0x00E9, 0 };
        failures += check_case("2-byte explicit", u16, 1, 1);
        failures += check_case("2-byte NUL-term", u16, -1, 1);
    }

    /* 2. 3-byte UTF-8 char U+4E2D (exact=3) with cap=1 and cap=2 */
    {
        const uint16_t u16[] = { 0x4E2D, 0 };
        failures += check_case("3-byte cap=1", u16, 1, 1);
        failures += check_case("3-byte cap=2", u16, 1, 2);
        failures += check_case("3-byte NUL cap=2", u16, -1, 2);
    }

    /* 3. 4-byte surrogate pair U+1F600 (exact=4) with cap=1,2,3 */
    {
        const uint16_t u16[] = { 0xD83D, 0xDE00, 0 };
        failures += check_case("4-byte cap=1", u16, 2, 1);
        failures += check_case("4-byte cap=2", u16, 2, 2);
        failures += check_case("4-byte cap=3", u16, 2, 3);
    }

    /* 4. Multi-char string starting with 3-byte char (exact=5) with cap=2 */
    {
        const uint16_t u16[] = { 0x4E2D, 'a', 'b', 0 };
        failures += check_case("3-byte+ascii cap=2", u16, 3, 2);
    }

    /* 5. Sanity: exact-fit and oversized buffers succeed with exact length */
    {
        const uint16_t u16[] = { 0x4E2D, 'a', 0 };
        char buf[16];
        char *p = buf;
        size_t tlen = 4;
        int rc = uv_utf16_to_wtf8(u16, 2, &p, &tlen);
        if (rc != 0 || tlen != 4 || strcmp(buf, "\xE4\xB8\xAD" "a") != 0) {
            fprintf(stderr, "FAIL sanity exact fit: rc=%d tlen=%zu\n", rc, tlen);
            failures++;
        }
        p = buf;
        tlen = 10;
        rc = uv_utf16_to_wtf8(u16, -1, &p, &tlen);
        if (rc != 0 || tlen != 4 || strcmp(buf, "\xE4\xB8\xAD" "a") != 0) {
            fprintf(stderr, "FAIL sanity oversized: rc=%d tlen=%zu\n", rc, tlen);
            failures++;
        }
    }

    if (failures != 0) {
        fprintf(stderr, "TOTAL FAILURES: %d\n", failures);
        return 1;
    }
    printf("PASS: uv_utf16_to_wtf8 reports exact required length on UV_ENOBUFS\n");
    return 0;
}
