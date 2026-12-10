/*********************************************************************
File    : main.c
Program : Index-11 Function Generator
Purpose : Drive both channels of an external MCP4812 from SPI2.
*********************************************************************/
#include "clock.h"
#include "gpio.h"
#include "uart.h"

typedef enum { Sawtooth, OffsetCosine, Triangle, AdcFollower } Waveform;

static void WriteDAC(uint16_t command, uint16_t sample);
static Waveform ReadButtons(Waveform current);
static void ShowMode(Waveform mode);

/*********************************************************************
  Global variables
*********************************************************************/
// SW1 to SW4 connect to these GPIOB pins and short to ground when pressed.
static const uint16_t buttonPins[] = {8, 6, 7, 9};
static const uint16_t dacMax = 1023;
// round(1023 * (1 + cos(i * pi / 32)) / 2), one cycle of 64 samples.
static const uint16_t cosine[] = {
    1023, 1021, 1013, 1001, 984, 963, 937, 907,
    873, 836, 796, 753, 707, 660, 611, 562,
    512, 461, 412, 363, 316, 270, 227, 187,
    150, 116, 86, 60, 39, 22, 10, 2,
    0, 2, 10, 22, 39, 60, 86, 116,
    150, 187, 227, 270, 316, 363, 412, 461,
    512, 562, 611, 660, 707, 753, 796, 836,
    873, 907, 937, 963, 984, 1001, 1013, 1021
};

/*********************************************************************
  Main entry
*********************************************************************/
int main(void)
{
    Waveform mode = Triangle;
    uint16_t phase = 0;
    uint16_t sample = 0;

    // One-time initializations
    __disable_irq();
    Clock_InitPll(PLL_40MHZ);
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN | RCC_IOPENR_GPIOCEN;
    RCC->APBENR1 |= RCC_APBENR1_SPI2EN | RCC_APBENR1_USART2EN;
    RCC->APBENR2 |= RCC_APBENR2_ADCEN;

    GPIO_InitAlternateF(GPIOA, 2, 1);       // USART2 TX to Tera Term
    UART_Init(USART2, 115200, 0);
    for (unsigned i = 0; i < 4; ++i)
    {
        GPIO_InitInput(GPIOB, buttonPins[i]);
        GPIO_SetPullMode(GPIOB, buttonPins[i], PullMode_PullUp);
    }

    GPIO_Set(GPIOB, 10);
    GPIO_InitOutput(GPIOB, 10);             // CS, active low; tie LDAC low
    GPIO_InitAlternateF(GPIOB, 13, 0);      // SPI2 SCK
    GPIO_InitAlternateF(GPIOC, 3, 1);       // SPI2 MOSI -> DAC SDI
    GPIO_SetSpeed(GPIOB, 13, Speed_High);
    GPIO_SetSpeed(GPIOC, 3, Speed_High);
    SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
                SPI_CR1_BR_0 | SPI_CR1_CPOL | SPI_CR1_CPHA; // Mode 3, 40/4 MHz
    SPI2->CR2 = 15U << SPI_CR2_DS_Pos;     // One full DAC frame per write
    SPI2->CR1 |= SPI_CR1_SPE;

    GPIOA->MODER |= GPIO_MODER_MODE0;       // PA0 = ADC_IN0
    GPIO_SetPullMode(GPIOA, 0, PullMode_None);
    ADC1->CFGR2 = ADC_CFGR2_CKMODE_1;      // ADC clock = PCLK/4 = 10 MHz
    ADC1->CR |= ADC_CR_ADVREGEN;
    for (unsigned i = 0; i < 1000; ++i) { __NOP(); }
    ADC1->CR |= ADC_CR_ADCAL;
    while (ADC1->CR & ADC_CR_ADCAL) {}
    for (unsigned i = 0; i < 32; ++i) { __NOP(); }
    ADC1->ISR = ADC_ISR_CCRDY | ADC_ISR_ADRDY;
    ADC1->CHSELR = ADC_CHSELR_CHSEL0;
    while (!(ADC1->ISR & ADC_ISR_CCRDY)) {}
    ADC1->SMPR = 6U << ADC_SMPR_SMP1_Pos;
    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY)) {}
    __enable_irq();

    UART_TxStr(USART2, "\033[2J\033[HFunction Generator");
    ShowMode(mode);

    // Infinite loop: produce exactly one pair of DAC samples per pass.
    while (1)
    {
        Waveform selected = ReadButtons(mode);
        if (selected != mode)
        {
            mode = selected;
            phase = 0;
            ShowMode(mode);
        }

        switch (mode)
        {
        case Sawtooth:
            sample = phase;
            phase = (phase + 1U) & dacMax;
            break;
        case OffsetCosine:
            sample = cosine[phase];
            phase = (phase + 1U) % 64U;
            break;
        case Triangle:
            sample = phase <= dacMax ? phase : 2U * dacMax - phase;
            if (++phase == 2U * dacMax) { phase = 0; }
            break;
        case AdcFollower:
            ADC1->CR |= ADC_CR_ADSTART;
            while (!(ADC1->ISR & ADC_ISR_EOC)) {}
            sample = ADC1->DR >> 2;         // 12-bit ADC to 10-bit DAC
            break;
        }

        WriteDAC(0x1000, sample);           // A active, gain 2x
        WriteDAC(0xB000, dacMax - sample);  // B active, gain 1x, inverted
    }
}

/*********************************************************************
  Functions
*********************************************************************/
static void WriteDAC(uint16_t command, uint16_t sample)
{
    GPIO_Clear(GPIOB, 10);
    while (!(SPI2->SR & SPI_SR_TXE)) {}
    *(volatile uint16_t *)&SPI2->DR = command | (sample << 2);
    while (!(SPI2->SR & SPI_SR_RXNE)) {}
    (void)*(volatile uint16_t *)&SPI2->DR;
    while (SPI2->SR & SPI_SR_BSY) {}
    GPIO_Set(GPIOB, 10);
}

static Waveform ReadButtons(Waveform current)
{
    for (unsigned i = 0; i < 4; ++i)
    {
        if (!GPIO_Read(GPIOB, buttonPins[i])) { return (Waveform)i; }
    }
    return current;
}

static void ShowMode(Waveform mode)
{
    static const char *const names[] = {
        "Sawtooth", "Offset Cosine", "Triangle", "ADC Follower"
    };
    UART_TxStr(USART2, "\033[2;1H\033[2K");
    UART_TxStr(USART2, names[mode]);
}
