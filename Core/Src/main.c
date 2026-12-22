#include "stm32f4xx.h"
#include <stdint.h>

/* Onboard hardware on STM32F411CEU6 Black Pill */
#define LED_PIN             13U  /* PC13: Active LOW */
#define BTN_PIN             0U   /* PA0:  KEY button to GND (needs Pull-Up) */

/* Timing constants (TIM2 runs at 10 kHz -> 10 ticks = 1 ms) */
#define TICKS_PER_MS        10U
#define DEBOUNCE_MS         30U
#define PERIOD_MIN_MS       100U
#define PERIOD_MAX_MS       1500U
#define PERIOD_STEP_MS      50U

/* Volatile globals for easy inspection in SWD Live Expressions */
volatile uint32_t g_blink_period_ms = 1000U;
volatile uint32_t g_button_presses  = 0U;
volatile uint8_t  g_led_is_on       = 0U;

static uint32_t g_rng_state = 0x12345678U;

static void gpio_init_registers(void)
{
    /* 1. Enable GPIOA and GPIOC clocks on AHB1 bus */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR; /* Dummy read for clock stabilization */

    /* 2. Configure PC13 (LED) as General Purpose Output, Push-Pull, Low Speed */
    GPIOC->MODER   &= ~(3U << (LED_PIN * 2U));
    GPIOC->MODER   |=  (1U << (LED_PIN * 2U)); /* 01: Output mode */
    GPIOC->OTYPER  &= ~(1U << LED_PIN);        /* 0:  Push-Pull */
    GPIOC->OSPEEDR &= ~(3U << (LED_PIN * 2U)); /* 00: Low speed */
    GPIOC->PUPDR   &= ~(3U << (LED_PIN * 2U)); /* 00: No pull */

    /* Turn LED OFF initially (Active LOW -> set bit 13 via BSRR) */
    GPIOC->BSRR = (1U << LED_PIN);
    g_led_is_on = 0U;

    /* 3. Configure PA0 (KEY button) as Input with Internal Pull-Up
     * IMPORTANT: Mask ONLY bits [1:0] so PA13 (SWDIO) and PA14 (SWCLK) stay intact!
     */
    GPIOA->MODER &= ~(3U << (BTN_PIN * 2U));   /* 00: Input mode */
    GPIOA->PUPDR &= ~(3U << (BTN_PIN * 2U));
    GPIOA->PUPDR |=  (1U << (BTN_PIN * 2U));   /* 01: Pull-Up */
}

static void tim2_init_registers(void)
{
    SystemCoreClockUpdate();

    /* Enable TIM2 clock on APB1 bus */
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;

    TIM2->CR1 = 0U;                                   /* Stop counter */
    TIM2->PSC = (SystemCoreClock / 10000U) - 1U;      /* 10 kHz -> 0.1 ms/tick */
    TIM2->ARR = 0xFFFFFFFFU;                          /* 32-bit free-running */
    TIM2->CNT = 0U;
    TIM2->EGR = TIM_EGR_UG;                           /* Load PSC immediately */
    TIM2->SR  = 0U;                                   /* Clear update flag */
    TIM2->CR1 = TIM_CR1_CEN;                          /* Start counter */
}

static inline void led_toggle_registers(void)
{
    /* Atomic toggle via BSRR (same register mechanism as HAL_GPIO_TogglePin) */
    uint32_t odr = GPIOC->ODR;
    if ((odr & (1U << LED_PIN)) != 0U)
    {
        GPIOC->BSRR = (1U << (LED_PIN + 16U)); /* Reset PC13 -> LED ON */
        g_led_is_on = 1U;
    }
    else
    {
        GPIOC->BSRR = (1U << LED_PIN);         /* Set PC13 -> LED OFF */
        g_led_is_on = 0U;
    }
}

static uint8_t button_pressed_event(void)
{
    static uint8_t  stable_state   = 1U; /* 1 = released, 0 = pressed */
    static uint8_t  last_raw_state = 1U;
    static uint32_t debounce_tick  = 0U;

    uint8_t  raw_state = ((GPIOA->IDR & (1U << BTN_PIN)) != 0U) ? 1U : 0U;
    uint32_t now       = TIM2->CNT;

    if (raw_state != last_raw_state)
    {
        last_raw_state = raw_state;
        debounce_tick  = now;
    }

    if ((uint32_t)(now - debounce_tick) >= (DEBOUNCE_MS * TICKS_PER_MS))
    {
        if (raw_state != stable_state)
        {
            stable_state = raw_state;
            if (stable_state == 0U) /* Falling edge detected */
            {
                return 1U;
            }
        }
    }

    return 0U;
}

static uint32_t generate_random_period_ms(uint32_t current_period)
{
    /* Mix hardware timer jitter (exact human press moment) into xorshift32 */
    g_rng_state ^= TIM2->CNT;
    g_rng_state ^= g_rng_state << 13;
    g_rng_state ^= g_rng_state >> 17;
    g_rng_state ^= g_rng_state << 5;

    uint32_t steps_count = ((PERIOD_MAX_MS - PERIOD_MIN_MS) / PERIOD_STEP_MS) + 1U;
    uint32_t next_period = PERIOD_MIN_MS + (g_rng_state % steps_count) * PERIOD_STEP_MS;

    /* Ensure the visual difference is clearly noticeable */
    if (next_period == current_period)
    {
        next_period = (current_period >= 800U) ? 200U : 1200U;
    }

    return next_period;
}

int main(void)
{
    gpio_init_registers();
    tim2_init_registers();

    uint32_t last_toggle_tick = TIM2->CNT;

    while (1)
    {
        uint32_t now = TIM2->CNT;

        /* Toggle LED every half-period so full ON+OFF cycle equals g_blink_period_ms */
        uint32_t half_period_ticks = (g_blink_period_ms / 2U) * TICKS_PER_MS;
        if ((uint32_t)(now - last_toggle_tick) >= half_period_ticks)
        {
            last_toggle_tick = now;
            led_toggle_registers();
        }

        if (button_pressed_event())
        {
            g_button_presses++;
            g_blink_period_ms = generate_random_period_ms(g_blink_period_ms);
            last_toggle_tick  = TIM2->CNT;
        }
    }
}
