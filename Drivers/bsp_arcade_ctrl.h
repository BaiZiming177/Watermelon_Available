/**
 * @file bsp_arcade_ctrl.h
 * @brief Arcade joystick (ADC) + drop button (GPIO) 
 * [Reference Version] Perfectly adapted to the GD32H7xx development board hardware!
 */

#ifndef BSP_ARCADE_CTRL_H
#define BSP_ARCADE_CTRL_H

#include <stdint.h>
#include "gd32h7xx_gpio.h"
#include "gd32h7xx_adc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/* Hardware mapping - Using the golden pins verified by the reference code    */
/* -------------------------------------------------------------------------- */

/** * Joystick ADC: Using ADC2, Channel 1, corresponding to pin PC2 
 */
#define BSP_ARCADE_ADC_PERIPH           ADC2
#define BSP_ARCADE_ADC_JOY_CHANNEL      ADC_CHANNEL_1
#define BSP_ARCADE_JOY_GPIO_PORT        GPIOC
#define BSP_ARCADE_JOY_GPIO_PIN         GPIO_PIN_2

/** Joystick Y: 使用 ADC2, 通道 0, 对应引脚 PC3 */
#define BSP_ARCADE_ADC_JOY_Y_CHANNEL    ADC_CHANNEL_0
#define BSP_ARCADE_JOY_Y_GPIO_PORT      GPIOC
#define BSP_ARCADE_JOY_Y_GPIO_PIN       GPIO_PIN_3

/** * Drop button: Using PC13 
 * (Corresponds to KEY_PARRY_PIN / S2 button in the reference code) 
 */
#define BSP_ARCADE_BTN_GPIO_PORT        GPIOC
#define BSP_ARCADE_BTN_GPIO_PIN         GPIO_PIN_13

void bsp_arcade_ctrl_init(void);

uint16_t board_get_joystick_x(void);
uint16_t board_get_joystick_y(void);
uint8_t board_get_drop_button(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ARCADE_CTRL_H */
