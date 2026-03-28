#include "hall_sensor.h"
#include "esp_log.h"

static const char *TAG = "HALL_DRIVER";

void hall_sensor_init(void) {
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << HALL_SENSOR_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,   // 开启上拉电阻，防止引脚悬空乱跳
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE      // 先使用简单的轮询方式
    };
    gpio_config(&io_conf);
    ESP_LOGI(TAG, "霍尔传感器初始化完成 (GPIO %d)", HALL_SENSOR_GPIO);
}

int hall_sensor_get_state(void) {
    // 假设：磁铁靠近时输出低电平(0)，磁铁离开时输出高电平(1)
    // 我们返回 1 代表“检测到磁铁”，0 代表“离开”
    return (gpio_get_level(HALL_SENSOR_GPIO) == 0) ? 1 : 0;
}