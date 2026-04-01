/**
 * @file bsp_arcade_ctrl.c
 * @brief Strong HAL for arcade controls.
 *
 * GD32H7xx SPL. Joystick uses PC2 (ADC2_CH1), Button uses PC13.
 * Includes the critical SYSCFG analog switch fix to remove ADC noise!
 */

#include "bsp_arcade_ctrl.h"
#include "gd32h7xx_gpio.h"
#include "gd32h7xx_rcu.h"
#include "gd32h7xx_adc.h"
#include "gd32h7xx_syscfg.h" /* CRITICAL: Required for internal analog switch! */

#define BSP_ADC_EOC_SPIN_MAX            200000U
#define JOYSTICK_ADC_INDEX              IDX_ADC2

static void bsp_adc_gpio_analog(void)
{
    /* 1. Enable clocks for SYSCFG and GPIOC */
    rcu_periph_clock_enable(RCU_SYSCFG);
    rcu_periph_clock_enable(RCU_GPIOC);

    /* Configure PC2 (X) and PC3 (Y) as analog mode */
    gpio_mode_set(BSP_ARCADE_JOY_GPIO_PORT, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, BSP_ARCADE_JOY_GPIO_PIN);
    gpio_mode_set(BSP_ARCADE_JOY_Y_GPIO_PORT, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, BSP_ARCADE_JOY_Y_GPIO_PIN);

    /* Turn on the internal analog switches for PC2 and PC3! */
    SYSCFG_PMCFG |= (SYSCFG_PC2_ANALOG_SWITCH | SYSCFG_PC3_ANALOG_SWITCH);
}

static void bsp_drop_button_gpio(void)
{
    /* Enable clock for GPIOC and set PC13 as input with pull-up */
    rcu_periph_clock_enable(RCU_GPIOC);
    gpio_mode_set(BSP_ARCADE_BTN_GPIO_PORT, GPIO_MODE_INPUT, GPIO_PUPD_PULLUP, BSP_ARCADE_BTN_GPIO_PIN);
}

void bsp_arcade_ctrl_init(void)
{
    /* Initialize GPIO pins */
    bsp_adc_gpio_analog();
    bsp_drop_button_gpio();

    /* Enable clock for ADC2 */
    rcu_periph_clock_enable(RCU_ADC2);

    /* Apply the ADC asynchronous clock configuration from the reference code */
    rcu_adc_clock_config(JOYSTICK_ADC_INDEX, RCU_ADCSRC_PLL2R);
    adc_clock_config(BSP_ARCADE_ADC_PERIPH, ADC_CLK_ASYNC_DIV16);
    
    adc_deinit(BSP_ARCADE_ADC_PERIPH);
    adc_data_alignment_config(BSP_ARCADE_ADC_PERIPH, ADC_DATAALIGN_RIGHT);
    adc_resolution_config(BSP_ARCADE_ADC_PERIPH, ADC_RESOLUTION_12B);
    
    adc_channel_length_config(BSP_ARCADE_ADC_PERIPH, ADC_REGULAR_CHANNEL, 1U);
    adc_external_trigger_config(BSP_ARCADE_ADC_PERIPH, ADC_REGULAR_CHANNEL, EXTERNAL_TRIGGER_DISABLE);
    adc_special_function_config(BSP_ARCADE_ADC_PERIPH, ADC_CONTINUOUS_MODE, DISABLE);
    
    adc_enable(BSP_ARCADE_ADC_PERIPH);
    
    /* GD32H7 specific calibration process */
    adc_calibration_mode_config(BSP_ARCADE_ADC_PERIPH, ADC_CALIBRATION_OFFSET);
    adc_calibration_number(BSP_ARCADE_ADC_PERIPH, ADC_CALIBRATION_NUM8);
    adc_calibration_enable(BSP_ARCADE_ADC_PERIPH);
}

uint16_t board_get_joystick_x(void)
{
    uint32_t spin = 0U;

    /* 247U is the optimal sample time verified in the reference code */
    adc_regular_channel_config(BSP_ARCADE_ADC_PERIPH, 0U, BSP_ARCADE_ADC_JOY_CHANNEL, 247U);
    adc_flag_clear(BSP_ARCADE_ADC_PERIPH, ADC_FLAG_EOC);
    
    /* Software trigger conversion */
    adc_software_trigger_enable(BSP_ARCADE_ADC_PERIPH, ADC_REGULAR_CHANNEL);

    /* Wait for End Of Conversion (EOC) flag */
    while((RESET == adc_flag_get(BSP_ARCADE_ADC_PERIPH, ADC_FLAG_EOC)) && (spin < BSP_ADC_EOC_SPIN_MAX)) {
        spin++;
    }

    if(spin >= BSP_ADC_EOC_SPIN_MAX) {
        /* Timeout protection, return middle value */
        return 2048U; 
    }

    /* Read 12-bit data */
    return (uint16_t)(adc_regular_data_read(BSP_ARCADE_ADC_PERIPH) & 0x0FFFU);
}

uint16_t board_get_joystick_y(void)
{
    uint32_t spin = 0U;

    /* Read Y channel */
    adc_regular_channel_config(BSP_ARCADE_ADC_PERIPH, 0U, BSP_ARCADE_ADC_JOY_Y_CHANNEL, 247U);
    adc_flag_clear(BSP_ARCADE_ADC_PERIPH, ADC_FLAG_EOC);

    adc_software_trigger_enable(BSP_ARCADE_ADC_PERIPH, ADC_REGULAR_CHANNEL);

    while((RESET == adc_flag_get(BSP_ARCADE_ADC_PERIPH, ADC_FLAG_EOC)) && (spin < BSP_ADC_EOC_SPIN_MAX)) {
        spin++;
    }

    if(spin >= BSP_ADC_EOC_SPIN_MAX) {
        return 2048U;
    }
    return (uint16_t)(adc_regular_data_read(BSP_ARCADE_ADC_PERIPH) & 0x0FFFU);
}

uint8_t board_get_drop_button(void)
{
    /* PC13 pulled down (RESET) means the button is pressed */
    if(gpio_input_bit_get(BSP_ARCADE_BTN_GPIO_PORT, BSP_ARCADE_BTN_GPIO_PIN) == RESET) {
        return 1U;
    }
    return 0U;
}
