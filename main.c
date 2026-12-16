/* File    : main.c
   Purpose : Button board counter practice
configure EXTII9 AMD EXTII9 TP TRIGGER INTERUPTS TO FA;INNG EDGE MAINTAIN AS SIGNED COUNTER VARIABLR INITLITALZE TO 0 AND BOUNDED STICTLYBETWEEN 0 AND 10 PRESSING SW2 INCREMEANTES COUNTER BY 1 XAPPED AT 10 SW1 DECREMENTS COUNTER BY 1
//WHENEVER VOUNTER PRIMT ITS VALUE TP DEBUG ERMINAL AS TWO DIGITS OVERWRITIMG THE SAME LINE
*/

#include <stdio.h>
#include "clock.h"
#include "gpio.h"

/*********************************************************************
Global variables
*********************************************************************/
volatile uint32_t MasterCounter;
volatile int Counter = 0;

/*********************************************************************
Main
*********************************************************************/
int main(void)
{
    int displayed = -1;  // Force the initial 00 to appear.

    __disable_irq();
    Clock_InitMHz(40);
    RCC->IOPENR |= RCC_IOPENR_GPIOBEN;

    // Four-button board. Pressing SW1 or SW2 pulls its input low.
    GPIO_InitInput(GPIOB, 8);
    GPIO_InitInput(GPIOB, 6);
    GPIO_SetPullMode(GPIOB, 8, PullMode_PullUp);
    GPIO_SetPullMode(GPIOB, 6, PullMode_PullUp);

    // Four lines per EXTICR. Port B is 1 in each 8-bit field.
    // Line 8 is field 0 in register 2. Line 6 is field 2 in register 1.
    EXTI->EXTICR[2] = (EXTI->EXTICR[2] & ~7U) | 1U;
    EXTI->EXTICR[1] = (EXTI->EXTICR[1] & ~(7U << 16)) | (1U << 16);

    uint32_t buttons = (1U << 8) | (1U << 6);
    EXTI->RTSR1 &= ~buttons;
    EXTI->FTSR1 |= buttons;
    EXTI->FPR1 = buttons;  // Write ones to clear old falling edges.
    EXTI->IMR1 |= buttons;
    NVIC_EnableIRQ(EXTI4_15_IRQn);

    // 40 MHz / 1000 gives 40,000 core cycles per millisecond.
    SysTick_Config(SystemCoreClock / 1000);
    __enable_irq();

    while (1)
    {
        int value = Counter;
        if (value != displayed)
        {
            // Return to column one and overwrite both digits in RTT.
            printf("\r%02d", value);
            fflush(stdout);
            displayed = value;
        }
    }
}

/*********************************************************************
Interrupts
*********************************************************************/
void SysTick_Handler(void)
{
    MasterCounter++;
}

void EXTI4_15_IRQHandler(void)
{
    // Allow the first press immediately. Each switch has its own 25 ms window.
    static uint32_t lastSW1 = 0U - 25U;
    static uint32_t lastSW2 = 0U - 25U;
    uint32_t now = MasterCounter;
    uint32_t pending = EXTI->FPR1 & ((1U << 8) | (1U << 6));
    EXTI->FPR1 = pending;

    // Check both flags because the switches share one interrupt vector.
    if ((pending & (1U << 8)) && now - lastSW1 >= 25)
    {
        lastSW1 = now;
        if (Counter > 0)
            Counter--;
    }

    if ((pending & (1U << 6)) && now - lastSW2 >= 25)
    {
        lastSW2 = now;
        if (Counter < 10)
            Counter++;
    }
}
