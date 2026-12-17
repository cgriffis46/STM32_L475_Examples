/*
 * Host test of relay.c (the rings and the reset sequence).
 *   cc -std=c99 -Wall -Wextra -I../Inc relay_test.c ../Src/relay.c -o relay_test && ./relay_test
 */
#include <stdio.h>
#include <string.h>
#include "relay.h"

static int failures, checks;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct {
    int boot0, reset, discard;
    int resetEdges;    /* asserted -> released */
    int boot0AtRelease; /* BOOT0 as reset was released */
} pins_t;

static void p_boot0(void *c, int v) { ((pins_t *)c)->boot0 = v; }
static void p_reset(void *c, int v) {
    pins_t *p = (pins_t *)c;
    if (p->reset && !v) { p->resetEdges++; p->boot0AtRelease = p->boot0; }
    p->reset = v;
}
static void p_discard(void *c, int v) { ((pins_t *)c)->discard = v; }

static void testRing(void) {
    static relay_ring_t r;
    relay_ring_init(&r);
    CHECK(relay_pop(&r) == -1);
    CHECK(relay_count(&r) == 0);
    for (unsigned i = 0; i < RELAY_RING_BYTES; ++i) CHECK(relay_push(&r, (uint8_t)i));
    CHECK(!relay_push(&r, 0xAA)); /* full: dropped */
    CHECK(relay_count(&r) == RELAY_RING_BYTES);
    for (unsigned i = 0; i < RELAY_RING_BYTES; ++i) CHECK(relay_pop(&r) == (int)(i & 0xFF));
    CHECK(relay_pop(&r) == -1);
    /* every byte value, through the wrap, many times, in uneven runs */
    unsigned in = 0, out = 0;
    int ok = 1;
    for (unsigned round = 0; round < 5000; ++round) {
        unsigned n = (round * 37u) % 300u;
        for (unsigned k = 0; k < n; ++k) if (relay_push(&r, (uint8_t)(in & 0xFF))) ++in; else break;
        unsigned m = (round * 53u) % 300u;
        for (unsigned k = 0; k < m; ++k) {
            int b = relay_pop(&r);
            if (b < 0) break;
            if (b != (int)(out & 0xFF)) ok = 0;
            ++out;
        }
    }
    CHECK(ok);
    CHECK(in - out == relay_count(&r));
    /* indices past 2^32 */
    r.head = r.tail = 0xFFFFFFF0u;
    for (unsigned i = 0; i < 40; ++i) CHECK(relay_push(&r, (uint8_t)i));
    for (unsigned i = 0; i < 40; ++i) CHECK(relay_pop(&r) == (int)i);
    CHECK(relay_count(&r) == 0);
}

static void runSeq(int bootloader, uint32_t start) {
    pins_t p;
    memset(&p, 0, sizeof p);
    p.boot0 = !bootloader; /* the opposite of what it should end as */
    seq_pins_t sp = { p_boot0, p_reset, p_discard, &p };
    seq_t s;
    seq_init(&s, &sp);
    CHECK(s.state == SEQ_IDLE);
    uint32_t now = start;
    seq_start(&s, bootloader, now);
    CHECK(p.reset == 1 && p.discard == 1 && p.boot0 == bootloader);
    uint32_t released = 0, ready = 0;
    for (uint32_t i = 0; i < 1000; ++i, ++now) {
        seq_step(&s, now);
        if (!released && !p.reset) released = now;
        if (!ready && s.state == SEQ_READY) ready = now;
        if (s.state != SEQ_READY) CHECK(p.discard == 1);
    }
    CHECK(released - start == SEQ_RESET_MS);
    CHECK(ready - released == SEQ_SETTLE_MS);
    CHECK(p.resetEdges == 1);
    CHECK(p.boot0AtRelease == bootloader);
    CHECK(p.discard == 0);
    /* a second start resets again */
    seq_start(&s, !bootloader, now);
    for (uint32_t i = 0; i < 1000; ++i, ++now) seq_step(&s, now);
    CHECK(p.resetEdges == 2 && p.boot0AtRelease == !bootloader && s.state == SEQ_READY);
}

static void testSeq(void) {
    runSeq(1, 0);
    runSeq(0, 1234);
    runSeq(1, 0xFFFFFFFFu - 50u); /* the ms counter wraps during the sequence */
    /* a step skipped for longer than a phase still ends right */
    pins_t p;
    memset(&p, 0, sizeof p);
    seq_pins_t sp = { p_boot0, p_reset, p_discard, &p };
    seq_t s;
    seq_init(&s, &sp);
    seq_start(&s, 1, 100);
    seq_step(&s, 100 + 5000);
    CHECK(s.state == SEQ_SETTLE && !p.reset && p.discard);
    seq_step(&s, 100 + 5000 + SEQ_SETTLE_MS - 1);
    CHECK(s.state == SEQ_SETTLE);
    seq_step(&s, 100 + 5000 + SEQ_SETTLE_MS);
    CHECK(s.state == SEQ_READY && !p.discard);
}

int main(void) {
    testRing();
    testSeq();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
