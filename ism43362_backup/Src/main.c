/*
 * ism43362_backup: the B-L475E-IOT01A as a serial passthrough to its Wi-Fi
 * module's ROM bootloader, so a PC tool (stm32flash, STM32CubeProgrammer) can
 * read the module's flash for a backup before its firmware is changed.
 *
 * The board, from ST's UM2153 (Rev 5) pin table and schematic:
 *   USART1  PB6 TX, PB7 RX (AF7)   the ST-LINK's virtual COM port (the PC)
 *   USART3  PD8 TX, PD9 RX (AF7)   INTERNAL-UART3, to the module's UART
 *   PB12    ISM43362-BOOT0         high: the module's STM32F205 starts its
 *                                  ROM bootloader at the next reset
 *   PE8     ISM43362-RST           low: the module held in reset
 *   PB14    LED2 (green)           on: bootloader ready; blinks off on traffic
 *                                  slow blink: the module runs its own firmware
 *   PC13    B1 (blue, low pressed) toggles bootloader / the module's firmware
 *
 * At start the module is reset into its bootloader. Bytes are relayed both
 * ways at BACKUP_BAUD, 8 data bits, even parity on the module's side (the
 * ROM bootloader's framing, general knowledge of ST's AN2606) and on the PC's
 * side unless HOST_8N1 is set (then the PC uses 8N1 and the parity is made
 * here). Nothing else is ever sent to the PC: a banner would confuse the
 * tools. Whatever either side sends while the module resets and settles is
 * dropped, so the bootloader's first byte (0x7F, its baud detection) is the
 * PC's own.
 *
 * Read only by intent: this program never writes or erases anything; what
 * the PC tool does is up to the person (README.md: never remove read
 * protection, which mass-erases the module).
 *
 * Bare metal, registers only (CMSIS device header), HSI16 as the clock.
 * Receives and transmits by interrupt; main() sleeps (WFI) between SysTicks.
 */
#include "stm32l4xx.h"
#include "relay.h"

#ifndef BACKUP_BAUD
#define BACKUP_BAUD 115200u
#endif
#ifndef HOST_8N1
#define HOST_8N1 0
#endif

#define CLOCK_HZ 16000000u

typedef struct {
    uint32_t toModule, toHost;               /* bytes relayed */
    uint32_t droppedHost, droppedModule;     /* thrown away while settling */
    uint32_t overflowHost, overflowModule;   /* rings full */
    uint32_t errHost, errModule;             /* overrun, parity, framing, noise */
    uint32_t resets;
} stats_t;

/* volatile so a debugger can read them (there is no other way out) */
volatile stats_t g_stats;
static volatile uint32_t g_ms;
static volatile uint8_t g_discard = 1;

static relay_ring_t g_toModule, g_toHost;
static seq_t g_seq;

void SysTick_Handler(void) { g_ms++; }

/* --- pins ------------------------------------------------------------------- */

static void gpioMode(GPIO_TypeDef *g, unsigned pin, unsigned mode, unsigned af, unsigned pull) {
    g->MODER = (g->MODER & ~(3u << (pin * 2))) | (mode << (pin * 2));
    g->PUPDR = (g->PUPDR & ~(3u << (pin * 2))) | (pull << (pin * 2));
    g->OSPEEDR = (g->OSPEEDR & ~(3u << (pin * 2))) | (1u << (pin * 2)); /* medium */
    if (mode == 2u) {
        volatile uint32_t *afr = &g->AFR[pin >> 3];
        unsigned sh = (pin & 7u) * 4u;
        *afr = (*afr & ~(15u << sh)) | (af << sh);
    }
}

static void pinSet(GPIO_TypeDef *g, unsigned pin, int high) {
    g->BSRR = high ? (1u << pin) : (1u << (pin + 16u));
}

static void pinBoot0(void *ctx, int high) { (void)ctx; pinSet(GPIOB, 12, high); }
static void pinReset(void *ctx, int asserted) {
    (void)ctx;
    pinSet(GPIOE, 8, !asserted);
    if (asserted) g_stats.resets++;
}
static void pinDiscard(void *ctx, int on) {
    (void)ctx;
    __disable_irq();
    g_discard = (uint8_t)on;
    if (on) { /* nothing half-relayed from before the reset */
        relay_ring_init(&g_toModule);
        relay_ring_init(&g_toHost);
        USART1->CR1 &= ~USART_CR1_TXEIE;
        USART3->CR1 &= ~USART_CR1_TXEIE;
    }
    __enable_irq();
}

/* --- clocks, USARTs ----------------------------------------------------------- */

static void clockInit(void) {
    RCC->CR |= RCC_CR_HSION;
    for (uint32_t i = 0; i < 1000000u && !(RCC->CR & RCC_CR_HSIRDY); ++i) {}
    if (RCC->CR & RCC_CR_HSIRDY) {
        RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
        for (uint32_t i = 0; i < 1000000u && (RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI; ++i) {}
    }
    /* HSI16: no flash wait states needed (range 1, up to 16 MHz). If HSI never
     * came up the MSI's 4 MHz stays and the baud rate is wrong: the tools then
     * get no answer, which is safe. */
    SystemCoreClockUpdate();
}

static void usartInit(USART_TypeDef *u, int parity) {
    u->CR1 = 0;
    u->CR2 = 0; /* one stop bit */
    u->CR3 = 0;
    u->BRR = (CLOCK_HZ + BACKUP_BAUD / 2u) / BACKUP_BAUD;
    u->ICR = 0xFFFFFFFFu;
    uint32_t cr1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    if (parity) cr1 |= USART_CR1_M0 | USART_CR1_PCE; /* 9 bits: 8 data + even parity */
    u->CR1 = cr1;
    u->CR1 = cr1 | USART_CR1_UE;
}

/* --- the relay, in the two USART interrupts (same priority: never nested) ----- */

#define USART_ERRS (USART_ISR_ORE | USART_ISR_PE | USART_ISR_FE | USART_ISR_NE)
#define USART_ERRC (USART_ICR_ORECF | USART_ICR_PECF | USART_ICR_FECF | USART_ICR_NECF)

static void relayIrq(USART_TypeDef *rx, USART_TypeDef *other, relay_ring_t *in, relay_ring_t *out,
                     volatile uint32_t *relayed, volatile uint32_t *dropped,
                     volatile uint32_t *overflow, volatile uint32_t *errors) {
    uint32_t isr = rx->ISR;
    if (isr & USART_ERRS) {
        (*errors)++;
        rx->ICR = USART_ERRC;
    }
    if (isr & USART_ISR_RXNE) {
        uint8_t b = (uint8_t)rx->RDR; /* the parity bit, if any, is above bit 7 */
        if (g_discard) {
            (*dropped)++;
        } else if (relay_push(in, b)) {
            other->CR1 |= USART_CR1_TXEIE;
        } else {
            (*overflow)++;
        }
    }
    if ((rx->CR1 & USART_CR1_TXEIE) && (isr & USART_ISR_TXE)) {
        int b = relay_pop(out);
        if (b < 0) {
            rx->CR1 &= ~USART_CR1_TXEIE;
        } else {
            rx->TDR = (uint8_t)b;
            (*relayed)++;
        }
    }
}

void USART1_IRQHandler(void) { /* the PC */
    relayIrq(USART1, USART3, &g_toModule, &g_toHost, &g_stats.toHost, &g_stats.droppedHost,
             &g_stats.overflowHost, &g_stats.errHost);
}

void USART3_IRQHandler(void) { /* the module */
    relayIrq(USART3, USART1, &g_toHost, &g_toModule, &g_stats.toModule, &g_stats.droppedModule,
             &g_stats.overflowModule, &g_stats.errModule);
}

/* --- main ------------------------------------------------------------------------ */

int main(void) {
    clockInit();
    SysTick_Config(CLOCK_HZ / 1000u);

    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN | RCC_AHB2ENR_GPIODEN | RCC_AHB2ENR_GPIOEEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART3EN;
    (void)RCC->APB1ENR1; /* the clock is on before the registers are touched */

    /* the module held in reset first, BOOT0 low, before anything else moves */
    pinSet(GPIOE, 8, 0);
    gpioMode(GPIOE, 8, 1u, 0u, 0u);
    pinSet(GPIOB, 12, 0);
    gpioMode(GPIOB, 12, 1u, 0u, 0u);
    pinSet(GPIOB, 14, 0);
    gpioMode(GPIOB, 14, 1u, 0u, 0u);          /* LED2 */
    gpioMode(GPIOC, 13, 0u, 0u, 1u);          /* B1, pull-up as well as the board's */
    gpioMode(GPIOB, 6, 2u, 7u, 0u);           /* USART1 TX */
    gpioMode(GPIOB, 7, 2u, 7u, 1u);           /* USART1 RX, pull-up */
    gpioMode(GPIOD, 8, 2u, 7u, 0u);           /* USART3 TX */
    gpioMode(GPIOD, 9, 2u, 7u, 1u);           /* USART3 RX, pull-up: the module's TX floats in reset */

    relay_ring_init(&g_toModule);
    relay_ring_init(&g_toHost);
    usartInit(USART1, !HOST_8N1);
    usartInit(USART3, 1);
    NVIC_SetPriority(USART1_IRQn, 2);
    NVIC_SetPriority(USART3_IRQn, 2);
    NVIC_EnableIRQ(USART1_IRQn);
    NVIC_EnableIRQ(USART3_IRQn);

    const seq_pins_t pins = { pinBoot0, pinReset, pinDiscard, 0 };
    seq_init(&g_seq, &pins);
    seq_start(&g_seq, 1, g_ms);

    uint32_t btnSince = 0, lastTraffic = 0, ledOffUntil = 0;
    int btnRaw = 0, btnStable = 0;
    for (;;) {
        uint32_t now = g_ms;
        seq_step(&g_seq, now);

        /* B1: 50 ms stable to count; a press toggles bootloader / firmware */
        int raw = (GPIOC->IDR & (1u << 13)) == 0u;
        if (raw != btnRaw) { btnRaw = raw; btnSince = now; }
        if (raw != btnStable && now - btnSince >= 50u) {
            btnStable = raw;
            if (btnStable && (g_seq.state == SEQ_READY || g_seq.state == SEQ_IDLE))
                seq_start(&g_seq, !g_seq.bootloader, now);
        }

        uint32_t traffic = g_stats.toModule + g_stats.toHost;
        if (traffic != lastTraffic) { lastTraffic = traffic; ledOffUntil = now + 30u; }
        int led;
        if (g_seq.state != SEQ_READY) led = 0;
        else if (g_seq.bootloader) led = (int32_t)(now - ledOffUntil) >= 0;
        else led = (now / 500u) & 1u;
        pinSet(GPIOB, 14, led);

        __WFI(); /* SysTick (1 ms) or a USART wakes it */
    }
}
