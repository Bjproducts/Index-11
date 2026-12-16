/*
Configure TIM6 to generate the required DAC trigger.

Calculate the following:
1. Sampling frequency.
2. Time interval between each sample.
3. Prescaler (PSC) value, assuming no prescaling.
4. Auto-reload register (ARR) value.
Configure TIM6 TRGO using the update event and enable ARR preload
*/

/*
Configure the DAC with the following requirements:
- DAC_OUT1 (PA4) generates an increasing ramp waveform.
- DAC_OUT2 (PA5) generates a decreasing ramp waveform.
- Both DAC output buffers must be enabled.
- Both waveforms must be synchronized.
- DAC resolution: 12 bits (0–4095).
- Waveform period: 3200 µs.
- Number of steps per period: 128.
Expected synchronized waveforms
*/

/*********************************************************************
File    : main.c
Purpose : Practice synchronized rising and falling DAC ramps
Build   : Link clock.c, timer.c and dac.c from
          ../1261-cmpe2250-e01-home-bjproducts/Lib/src/
          Add dac.c to the SEGGER project before building there.
*********************************************************************/

#include "clock.h"
#include "timer.h"
#include "dac.h"

// Each word holds the two codes for one TIM6 trigger.
static uint32_t samples[128];

/*********************************************************************
Main
*********************************************************************/
int main(void)
{
    __disable_irq();
    // HSI16 / 4 x 40 / 4 = 40 MHz. APB divisor 1 keeps TIM6 at 40 MHz.
    Clock_InitMHz(40);
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR1 |= RCC_APBENR1_DAC1EN | RCC_APBENR1_TIM6EN;

    // PA4 = DAC_OUT1, PA5 = DAC_OUT2. Analog mode, no pulls.
    GPIOA->MODER |= GPIO_MODER_MODE4 | GPIO_MODER_MODE5;
    GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD4 | GPIO_PUPDR_PUPD5);

    // A 12-bit code runs from 0 to 2^12 - 1 = 4095.
    // 128 points include both endpoints, so there are 127 rising intervals.
    // Prepare both channels here to keep division out of the interrupt.
    for (uint32_t i = 0; i < 128; i++)
    {
        uint32_t up = i * 4095 / 127;
        uint32_t down = 4095 - up;
        // DHR12RD holds channel 1 in bits 0..11 and channel 2 in bits 16..27.
        samples[i] = up | (down << DAC_DHR12RD_DACC2DHR_Pos);
    }

    // Continue the previous 128-step DAC exercise at 40 MHz.
    // 1. Both outputs share one trigger. 128 / 0.0032 s = 40,000 samples/s.
    // 2. Sample interval = 1 / 40,000 Hz = 25 us.
    // 3. No prescaling means divisor 1. PSC = 1 - 1 = 0.
    // 4. Tick = 1 / 40 MHz = 0.025 us. 25 / 0.025 = 1000 ticks.
    //    TIM6 counts 0 through 999, so ARR = 1000 - 1 = 999.
    // Timer_Init takes the divisor and tick count, then loads PSC and ARR.
    Timer_Init(TIM6, 1, 1000);

    // Timer_Init resets CR1. Set ARPE afterwards so future ARR writes
    // take effect at the next update without shortening the current cycle.
    TIM6->CR1 |= TIM_CR1_ARPE;

    // MMS = 010 routes update events to TRGO. Hardware transfers both
    // buffered codes together. The ISR prepares the next pair.
    Timer_EnableTRGO(TIM6);

    // DAC_Init enables each buffered output. Both use TIM6 TRGO (selection 5).
    DAC_Init(DAC1, 1);
    DAC_Init(DAC1, 2);
    DAC_SetTrigger(DAC1, 1, TIM6);
    DAC_SetTrigger(DAC1, 2, TIM6);

    // Both holding registers transfer together on the first timer update.
    DAC_Write(DAC1, 1, 0);
    DAC_Write(DAC1, 2, 4095);
    Timer_EnableInterrupt(TIM6, TIM6_DAC_LPTIM1_IRQn, TimUIE);
    __enable_irq();
    Timer_SetEnable(TIM6, 1);

    // Scope PA4 and PA5 together. Expect opposite steps at the same times.
    // Each ramp repeats at 1 / 0.0032 s = 312.5 Hz. Check the reset edges.
    while (1)
    {
        __WFI();
    }
}

/*********************************************************************
Timer interrupt
*********************************************************************/
void TIM6_DAC_LPTIM1_IRQHandler(void)
{
    static uint32_t next = 1;

    // This vector is shared. UIF identifies a TIM6 update.
    if (TIM6->SR & TIM_SR_UIF)
    {
        TIM6->SR = ~TIM_SR_UIF;  // Writing zero to UIF acknowledges it.
        // Load both channels before the next 25 us trigger.
        DAC_Write(DAC1, 1, samples[next] & 4095U);
        DAC_Write(DAC1, 2, samples[next] >> 16);

        // After loading step 127, restart at 0 without skipping an endpoint.
        next++;
        if (next == 128)
            next = 0;
    }
}
