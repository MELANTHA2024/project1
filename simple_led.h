#pragma once

#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Opaque handle design - 驱动句柄，隐藏内部实现
typedef struct simple_led_t *led_handle_t;

// LED 有效电平配置
typedef enum {
    LED_ACTIVE_LOW = 0, // 低电平点亮 (很多开发板的板载 LED 是这种)
    LED_ACTIVE_HIGH = 1  // 高电平点亮
} led_active_level_t;

// LED 初始化配置结构体
typedef struct {
    gpio_num_t gpio_num;            // 连接 LED 的 GPIO 引脚
    led_active_level_t active_level; // 有效点亮电平
    bool with_pwm;                  // 是否启用 PWM 控制亮度 (LEDC)
} led_config_t;

/**
 * @brief 初始化 LED 灯
 * * @param config 初始化配置
 * @param ret_handle 返回的 LED 句柄
 * @return esp_err_t ESP_OK 成功
 */
esp_err_t led_init(const led_config_t *config, led_handle_t *ret_handle);

/**
 * @brief 点亮 LED
 * * @param handle LED 句柄
 * @return esp_err_t 
 */
esp_err_t led_turn_on(led_handle_t handle);

/**
 * @brief 熄灭 LED
 * * @param handle LED 句柄
 * @return esp_err_t 
 */
esp_err_t led_turn_off(led_handle_t handle);

/**
 * @brief 翻转 LED 状态
 * * @param handle LED 句柄
 * @return esp_err_t 
 */
esp_err_t led_toggle(led_handle_t handle);

/**
 * @brief 设置 LED 亮度 (仅当初始化时配置了 with_pwm 为 true 时有效)
 * * @param handle LED 句柄
 * @param brightness_percent 亮度百分比 (0-100)
 * @return esp_err_t 
 */
esp_err_t led_set_brightness(led_handle_t handle, uint8_t brightness_percent);

/**
 * @brief 卸载 LED 驱动，释放内存
 * * @param handle LED 句柄
 * @return esp_err_t 
 */
esp_err_t led_deinit(led_handle_t handle);

#ifdef __cplusplus
}
#endif