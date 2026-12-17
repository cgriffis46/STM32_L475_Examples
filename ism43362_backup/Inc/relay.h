/*
 * relay.h: the platform-free parts of the ISM43362 backup passthrough.
 *
 *  - relay_ring_t: a byte ring with one producer and one consumer. Here both
 *    are interrupt handlers at the same priority (one USART's receive, the
 *    other's transmit), so neither interrupts the other; main() only reads
 *    the counts.
 *  - seq_t: the module's reset sequence, BOOT0 first, then reset held low,
 *    released, and the module's bytes thrown away until it has settled.
 *    Times are in ms from a free running counter; differences are unsigned,
 *    so the counter may wrap.
 *
 * Built for the L475 by main.c and for the PC by test/relay_test.c.
 */
#ifndef ISM43362_BACKUP_RELAY_H
#define ISM43362_BACKUP_RELAY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RELAY_RING_BYTES 512u /* a power of two */

typedef struct {
    volatile uint32_t head; /* written by the producer only */
    volatile uint32_t tail; /* written by the consumer only */
    uint8_t buf[RELAY_RING_BYTES];
} relay_ring_t;

void relay_ring_init(relay_ring_t *r);
/* 1 if the byte went in, 0 if the ring was full (the byte is dropped). */
int relay_push(relay_ring_t *r, uint8_t b);
/* The next byte (0..255), or -1 if the ring is empty. */
int relay_pop(relay_ring_t *r);
uint32_t relay_count(const relay_ring_t *r);

/* --- the reset sequence ------------------------------------------------------ */

#define SEQ_RESET_MS 20u   /* reset held low (ST's es_wifi_io.c holds it 10 ms) */
#define SEQ_SETTLE_MS 200u /* after reset, the module's bytes are dropped this long */

typedef struct {
    void (*boot0)(void *ctx, int high);    /* the module's BOOT0 */
    void (*reset)(void *ctx, int asserted); /* asserted: the reset line low */
    void (*discard)(void *ctx, int on);    /* drop what the module sends */
    void *ctx;
} seq_pins_t;

typedef enum { SEQ_IDLE = 0, SEQ_RESET, SEQ_SETTLE, SEQ_READY } seq_state_t;

typedef struct {
    seq_pins_t pins;
    seq_state_t state;
    uint32_t t0;
    int bootloader; /* 1: the ROM bootloader; 0: the module's own firmware */
} seq_t;

void seq_init(seq_t *s, const seq_pins_t *pins);
/* Starts a reset into the bootloader (1) or the module's firmware (0). */
void seq_start(seq_t *s, int bootloader, uint32_t nowMs);
/* Moves the sequence on; call it at least every ms or so. */
void seq_step(seq_t *s, uint32_t nowMs);

#ifdef __cplusplus
}
#endif

#endif
