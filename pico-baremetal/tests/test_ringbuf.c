#include <stdio.h>      /* printf: OK here, this runs on the Mac, not the Pico */
#include "../lib/ringbuf.h"

static int failures = 0;

/* Prints PASS/FAIL for one check and counts failures. */
#define CHECK(cond, name) \
    do { \
        if (cond) { printf("PASS  %s\n", name); } \
        else      { printf("FAIL  %s\n", name); failures++; } \
    } while (0)

int main(void)
{
    ringbuf_t rb;
    uint8_t c;

    /* 1. Empty */
    ringbuf_init(&rb);
    CHECK(ringbuf_is_empty(&rb), "new buffer is empty");
    CHECK(!ringbuf_get(&rb, &c), "get on empty returns false");

    /* 2. One byte */
    CHECK(ringbuf_put(&rb, 'A'), "put 'A' succeeds");
    CHECK(ringbuf_get(&rb, &c) && c == 'A', "get returns 'A'");
    CHECK(ringbuf_is_empty(&rb), "empty again after get");

    /* 3. Full: holds SIZE-1 bytes */
    ringbuf_init(&rb);
    int count = 0;
    while (ringbuf_put(&rb, (uint8_t)count)) {
        count++;
    }
    CHECK(count == RINGBUF_SIZE - 1, "holds exactly SIZE-1 bytes");

    /* 4. Wraparound: data stays in order across the 255 -> 0 wrap */
    ringbuf_init(&rb);
    int ok = 1;
    for (int i = 0; i < 1000; i++) {           /* 1000 > 256, so head/tail wrap several times */
        ringbuf_put(&rb, (uint8_t)i);
        if (!ringbuf_get(&rb, &c) || c != (uint8_t)i) {
            ok = 0;
        }
    }
    CHECK(ok, "1000 bytes in order through wraparound");

    printf("\n%s (%d failures)\n", failures ? "SOME TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures;
}