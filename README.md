# Модуль 4.7 — SWD Debug (STM32F411CEU6 Black Pill)

Домашнє завдання до модуля 4, уроку 7: неблокуюче мигання світлодіодом зі зміною періоду по кнопці через прямий доступ до регістрів (без HAL у бізнес-логіці) та налагодження через **SWD**.

## Завдання

- Світлодіод загоряється і гасне через рівні проміжки часу (`blink`).
- Кнопка довільно змінює період мигання.
- Платформа: **STM32F411CEU6 (WeAct Studio Black Pill)**.
- Бізнес-логіка реалізована напряму через регістри CMSIS (`stm32f4xx.h`), без HAL.
- Проведено налагодження через **SWD** (Live Expressions, брейкпоінти, перегляд регістрів SFRs).

## Схема підключення SWD

Використано вбудовану периферію плати: синій світлодіод **`PC13`** (Active LOW), кнопку **`KEY` (`PA0`)** та програматор **WeAct Studio Mini Debugger V1.0 (ST-Link V2.1)**.

| Mini Debugger (`SWD`) | STM32F411 Black Pill | Розташування на Black Pill | Призначення |
| --- | --- | --- | --- |
| `3V3` | `3V3` | Нижня SWD-гребінка | Живлення 3.3 В |
| `SWDIO` | `DIO` (`PA13`) | Нижня SWD-гребінка | Лінія даних SWD |
| `SWCLK` | `SCK` (`PA14`) | Нижня SWD-гребінка | Тактування SWD |
| `GND` | `GND` | Нижня SWD-гребінка | Спільна земля |
| `NRST` | `R` (`NRST`) | Бічний ряд GPIO (між `C15` і `A0`) | Апаратний скид (`Connect under reset`) |

> Живлення подається лише з `3V3` дебагера (USB-C до Black Pill та лінія `5V` не підключаються).

## Реалізація (Direct Register Access)

Код знаходиться в [`Core/Src/main.c`](Core/Src/main.c):

- **`RCC->AHB1ENR` / `RCC->APB1ENR`** — тактування `GPIOA`, `GPIOC` і таймера `TIM2`.
- **`GPIOC` (`PC13`)** — Push-Pull Output; атомарне перемикання через `GPIOC->BSRR` (`1 << 29` — LED ON, `1 << 13` — LED OFF).
- **`GPIOA` (`PA0`)** — Input із внутрішнім Pull-Up; бітова маска чіпає лише біти `[1:0]`, не зачіпаючи `PA13`/`PA14` (SWD).
- **`TIM2`** — 32-бітний лічильник на `10 кГц` (`0.1 мс`/тік) для неблокуючого blink та debounce кнопки (`30 мс`).
- **Зміна періоду** — `xorshift32` із підмішуванням `TIM2->CNT` у момент натискання (`100–1500 мс`, крок `50 мс`).
- **`volatile`-змінні для Live Expressions:** `g_blink_period_ms`, `g_button_presses`, `g_led_is_on`.

## Демонстрація роботи (SWD Debug)

### 1. Покрокова перевірка регістрів у SFRs

Брейкпоінт на рядку `146` (`led_toggle_registers();`), відкрито `GPIOC -> ODR`.

- **До виклику `led_toggle_registers()` (рядок `146`):** `GPIOC->ODR = 0x0`, `ODR13 = 0x0` — світлодіод світиться.

<img width="1943" height="732" alt="image_2026-12-22_17-28-41" src="https://github.com/user-attachments/assets/e4cba9cd-e9e0-417a-8b1f-733b7483e475" />

- **Після кроку `Step Over (F6)` (рядок `149`):** `GPIOC->ODR = 0x2000` (`1 << 13`), `ODR13 = 0x1` — світлодіод вимкнувся.

<img width="1887" height="759" alt="image_2026-12-22_17-37-54" src="https://github.com/user-attachments/assets/e908e294-59a4-48c8-9f8d-106d0074893e" />

### 2. Live Expressions та робота на платі

Перемикання періоду кнопкою `KEY` на Black Pill із відстеженням `g_blink_period_ms`, `g_button_presses` та `g_led_is_on` у реальному часі (відео без звуку):

[[ВІДЕО ДЕМОНСТРАЦІЇ]](https://github.com/user-attachments/assets/83b45efb-1c4d-4399-971b-df62f152fa3d)
