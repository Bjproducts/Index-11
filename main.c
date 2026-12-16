/*********************************************************************

File    : main.c
Program : Exam #4 Solution
Author  : [***PUT YOUR NAME HERE***]
Purpose : 
Date    : Dec-15-2026
Revision History:

Details:
* STM32G0B1RE @ 64 MHz PLL | USART2 @ 230,400 bps 
* Q1: TIM3_CH1 (PB4) Both-Edge Input Capture (Period & Duty Cycle) + Stopwatch (250 ms)
* Q2: DAC1_CH1 (PA4) & CH2 (PA5) 64-step Triangle via TIM6 (1600 us default)
* Q3: EXTI8 (PD8, SW1) & EXTI9 (PD9, SW2) Dynamic DAC Period Sweep (800..6400 us)
* Q4: ADC1_IN1 (PA1, /16 = 4 MHz) via TIM15 TRGO (200 us) + PA7 EOC + TIM14_CH1 (PB1) 25 kHz Inv PWM
* Q5: USART2 RTO (500 us) Binary Rx [0xA5, 0x01, PER_L, PER_H] & Tx [0x5A, 0x01, ...]
* Q6: TIM16_CH1 (PB8) Hardware OC Toggle @ f_in / 2

*/

/********************************************************************
  Defines
********************************************************************/
#define BUFFER_SIZE 32
#define TIMEOUT_MS 115 //(230400)^-1 * 115 = ~500[us]
#define DAC_STEP_SIZE 128
/********************************************************************
  Default includes
********************************************************************/
#include "stm32g0b1xx.h"
#include "clock.h"
#include "gpio.h"
#include "timer.h"
#include "uart.h"
#include "dma.h"
#include "stopwatch.h"

#include <stdio.h>
#include <string.h>

/*********************************************************************
  Local Prototypes
*********************************************************************/

/*********************************************************************
  Global variables 
*********************************************************************/
volatile uint16_t rEdge = 0, fEdge = 0, perdiodTicks = 0;
volatile uint16_t msCounter = 0;
volatile uint8_t update = 0;
volatile uint16_t pulseWidthTicks = 0;
volatile uint32_t MasterCounter = 0;
volatile uint32_t frequencyHz;
/*********************************************************************
  Main entry
*********************************************************************/
int main(void) 
{
  
  /********************************************************************
    One-time Initializations
  ********************************************************************/  
  __disable_irq();
  /*Connect peripherals to RCC*/
  StopwatchTypedef sw;
  SW_Init(&sw);
  SW_Start(&sw);
   RCC->IOPENR |= RCC_IOPENR_GPIOBEN;
    RCC->APBENR1 |= RCC_APBENR1_TIM3EN;
    RCC-> APBENR2 |= RCC_APBENR2_TIM16EN;
    GPIO_InitAlternateF(GPIOB, 4, 1);
    GPIO_InitAlternateF(GPIOB, 8, 2);
    Timer_InitIC(TIM3, TimCCR1, 64);
    Timer_InitOC(TIM16, TimCCR1, 64,100);
    Timer_EnableInterrupt(TIM16, TIM16_FDCAN_IT0_IRQn, TimCC1IE);

    Timer_EnableInterrupt(TIM3, TIM3_TIM4_IRQn, TimCC1IE);
  /*Configure Clock*/
  Clock_InitMHz(64);
  SysTick_Config(SystemCoreClock / 1000U);
  UART_Init(USART2, 230400, 1);

  /*Systick for tracking*/

  // Enable interrupts globally
  __enable_irq();
  Timer_SetEnable(TIM3, 1);
   Timer_SetEnable(TIM16, 1);



  /********************************************************************
    Infinite Loop
  ********************************************************************/
  while(1)
  {
   if(SW_Elapsed(&sw, 250)){
      printf("Period: %05u [us]\n", perdiodTicks);
      float frequency = perdiodTicks > 0?1000000.0 / perdiodTicks:0;
     
      printf("PUlse width: %05u [us]\n", pulseWidthTicks);
       printf("Duty cycle: %05u [us]\n", Timer_GetDutyCycle(pulseWidthTicks, perdiodTicks));
   
   }
  }
}

/********************************************************************
  Functions
********************************************************************/
/*  This event Handler gets called every 1[ms] according to Systick Configuration
    This is technically not an ISR, therefore it requires no flag clearing
*/
void SysTick_Handler(void)
{
  ++MasterCounter;
}

void TIM3_TIM4_IRQHandler(void)
{
 
  TIM3->SR &= ~TIM_SR_CC1IF;

  //A rising edge was detected 
  if(GPIOB->IDR & GPIO_IDR_ID1)
  {//We calculate period here
    perdiodTicks = TIM3->CCR1 - rEdge;  //current capture - last capture
    rEdge = TIM3->CCR1;
  }
  else
  {//A falling edge was detected
    //Pulse width is calculated here
    fEdge = TIM3->CCR1;
    pulseWidthTicks = fEdge - rEdge;
    
}

/*Other Interrupts*/
}

void TIM16_FDCAN_IT0_IRQHandler(void)
{
  TIM16->SR = ~TIM_SR_CC1IF;
    
    volatile uint16_t newF = perdiodTicks * 2;
    TIM16->CCR1 += newF;
    GPIO_Clear(GPIOA, 6);
}
//FIX TRHIS