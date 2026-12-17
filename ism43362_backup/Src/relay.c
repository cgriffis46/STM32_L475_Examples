/* relay.c: see relay.h. */
#include "relay.h"

void relay_ring_init(relay_ring_t *r) {
    r->head = 0;
    r->tail = 0;
}

uint32_t relay_count(const relay_ring_t *r) {
    return r->head - r->tail;
}

int relay_push(relay_ring_t *r, uint8_t b) {
    uint32_t h = r->head;
    if (h - r->tail >= RELAY_RING_BYTES) return 0;
    r->buf[h & (RELAY_RING_BYTES - 1u)] = b;
    r->head = h + 1u; /* published after the byte is stored */
    return 1;
}

int relay_pop(relay_ring_t *r) {
    uint32_t t = r->tail;
    if (r->head == t) return -1;
    int b = r->buf[t & (RELAY_RING_BYTES - 1u)];
    r->tail = t + 1u;
    return b;
}

void seq_init(seq_t *s, const seq_pins_t *pins) {
    s->pins = *pins;
    s->state = SEQ_IDLE;
    s->t0 = 0;
    s->bootloader = 0;
}

void seq_start(seq_t *s, int bootloader, uint32_t nowMs) {
    s->bootloader = bootloader ? 1 : 0;
    s->pins.discard(s->pins.ctx, 1);
    s->pins.reset(s->pins.ctx, 1);
    /* BOOT0 is sampled as reset is released; set it while reset is held */
    s->pins.boot0(s->pins.ctx, s->bootloader);
    s->state = SEQ_RESET;
    s->t0 = nowMs;
}

void seq_step(seq_t *s, uint32_t nowMs) {
    switch (s->state) {
    case SEQ_RESET:
        if (nowMs - s->t0 >= SEQ_RESET_MS) {
            s->pins.reset(s->pins.ctx, 0);
            s->state = SEQ_SETTLE;
            s->t0 = nowMs;
        }
        break;
    case SEQ_SETTLE:
        if (nowMs - s->t0 >= SEQ_SETTLE_MS) {
            s->pins.discard(s->pins.ctx, 0);
            s->state = SEQ_READY;
        }
        break;
    default:
        break;
    }
}
