#include "sdkconfig.h"
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_check.h"
#include "simple_led.h"

static const char *TAG = "led_drv";
static ledc_channel_t next_free_channel = LEDC_CHANNEL_0;

// 驱动的内部状态结构体，被句柄隐藏
struct simple_led_t {
    gpio_num_t gpio_num;
    led_active_level_t active_level;
    bool is_on;
    bool pwm_enabled;
    // 固定的 LEDC 参数，在驱动内部管理
    ledc_channel_t ledc_channel;
    ledc_timer_t ledc_timer;
};

// 内部宏：获取实际物理电平 (考虑有效电平设置)
// 比如：低电平有效，要 ON，则物理输出 0；OFF，则物理输出 1
#define LED_GET_PHYSICAL_LEVEL(logic_on, active_lvl) \
    ((active_lvl == LED_ACTIVE_LOW) ? !(logic_on) : (logic_on))

// 内部静态：在 C2 上配置一个可用的 LEDC 通道
static esp_err_t internal_configure_pwm(struct simple_led_t *led) {
    // 检查通道是否用完了（ESP32-C2 总共有 6 个通道）
    if (next_free_channel >= LEDC_CHANNEL_MAX) {
        ESP_LOGE(TAG, "没有可用的 LEDC 通道了！");
        return ESP_ERR_NO_MEM;
    }

    led->ledc_timer = LEDC_TIMER_0; // 多个通道可以共用同一个定时器
    led->ledc_channel = next_free_channel++; // 分配当前空闲通道，然后指向下一个

    ESP_LOGI(TAG, "配置 LEDC (PWM) 用于 GPIO %d", led->gpio_num);

    // 1. 配置定时器 (C2 上使用低速模式)
    led->ledc_timer = LEDC_TIMER_0; // 我们使用 Timer0
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE, // ESP32-C2 只有低速模式
        .timer_num        = led->ledc_timer,
        .duty_resolution  = LEDC_TIMER_10_BIT,    // 10位分辨率 (0-1023)
        .freq_hz          = 5000,                // PWM 频率 5kHz (普通指示灯呼吸够用)
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&ledc_timer), TAG, "Timer config failed");

    // 2. 配置通道
    led->ledc_channel = LEDC_CHANNEL_0; // 我们使用 Channel0
    ledc_channel_config_t ledc_channel = {
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = led->ledc_channel,
        .timer_sel      = led->ledc_timer,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = led->gpio_num,
        .duty           = 0, // 初始亮度 0
        .hpoint         = 0,
        // 如果是低电平有效，PWM 需要反相
        .flags.output_invert = (led->active_level == LED_ACTIVE_LOW) ? 1 : 0
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ledc_channel), TAG, "Channel config failed");

    return ESP_OK;
}

esp_err_t led_init(const led_config_t *config, led_handle_t *ret_handle) {
    if (config == NULL) {
        ESP_LOGE(TAG, "Config NULL");
        return ESP_ERR_INVALID_ARG;
    }

    // 第二行 Check：检查 GPIO 引脚是否合法
    if (!GPIO_IS_VALID_OUTPUT_GPIO(config->gpio_num)) {
        ESP_LOGE(TAG, "Invalid GPIO: %d", config->gpio_num);
        return ESP_ERR_INVALID_ARG;
    }

    // 1. 分配内部状态结构体内存
    struct simple_led_t *led = calloc(1, sizeof(struct simple_led_t));
    if (led == NULL) return ESP_ERR_NO_MEM;

    led->gpio_num = config->gpio_num;
    led->active_level = config->active_level;
    led->pwm_enabled = config->with_pwm;
    led->is_on = false;

    // 2. 根据模式进行硬件初始化
    if (config->with_pwm) {
        // 模式 B: PWM 控制
        esp_err_t err = internal_configure_pwm(led);
        if (err != ESP_OK) {
            free(led);
            return err;
        }
    } else {
        // 模式 A: 基础 GPIO
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << config->gpio_num),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        esp_err_t err = gpio_config(&io_conf);
        if (err != ESP_OK) {
            free(led);
            return err;
        }
        // 初始设为灭
        gpio_set_level(led->gpio_num, LED_GET_PHYSICAL_LEVEL(false, led->active_level));
    }

    *ret_handle = (led_handle_t)led; // 转换为透明句柄
    ESP_LOGI(TAG, "LED (GPIO:%d, AL:%d, PWM:%d) 初始化成功。", 
             config->gpio_num, config->active_level, config->with_pwm);
    return ESP_OK;
}

esp_err_t led_turn_on(led_handle_t handle) {
    if (handle == NULL) return ESP_ERR_INVALID_ARG;
    struct simple_led_t *led = (struct simple_led_t *)handle;

    if (led->pwm_enabled) {
        // PWM 模式：设为全亮 (10-bit 对应 1023)
        ledc_set_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel, 1023);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel);
    } else {
        // GPIO 模式
        gpio_set_level(led->gpio_num, LED_GET_PHYSICAL_LEVEL(true, led->active_level));
    }
    led->is_on = true;
    return ESP_OK;
}

esp_err_t led_turn_off(led_handle_t handle) {
    if (handle == NULL) return ESP_ERR_INVALID_ARG;
    struct simple_led_t *led = (struct simple_led_t *)handle;

    if (led->pwm_enabled) {
        // PWM 模式：设为全灭
        ledc_set_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel);
    } else {
        // GPIO 模式
        gpio_set_level(led->gpio_num, LED_GET_PHYSICAL_LEVEL(false, led->active_level));
    }
    led->is_on = false;
    return ESP_OK;
}

esp_err_t led_toggle(led_handle_t handle) {
    if (handle == NULL) return ESP_ERR_INVALID_ARG;
    struct simple_led_t *led = (struct simple_led_t *)handle;
    return (led->is_on) ? led_turn_off(handle) : led_turn_on(handle);
}

esp_err_t led_set_brightness(led_handle_t handle, uint8_t brightness_percent) {
    if (handle == NULL) return ESP_ERR_INVALID_ARG;
    struct simple_led_t *led = (struct simple_led_t *)handle;
    if (!led->pwm_enabled) {
    ESP_LOGE(TAG, "LED not init with PWM");
    return ESP_ERR_INVALID_STATE;
    }

    if (brightness_percent > 100) brightness_percent = 100;

    // 将 0-100% 映射到 0-1023 (10-bit)
    uint32_t duty = (brightness_percent * 1023) / 100;

    ledc_set_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, led->ledc_channel);

    led->is_on = (brightness_percent > 0);
    return ESP_OK;
}

esp_err_t led_deinit(led_handle_t handle) {
    if (handle == NULL) return ESP_OK;
    struct simple_led_t *led = (struct simple_led_t *)handle;

    if (led->pwm_enabled) {
        ledc_stop(LEDC_LOW_SPEED_MODE, led->ledc_channel, 0);
    } else {
        gpio_reset_pin(led->gpio_num);
    }

    free(led);
    return ESP_OK;
}