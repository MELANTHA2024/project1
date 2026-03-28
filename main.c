#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "wifista.h"
#include "blinker.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"

static const char *TAG = "MAIN";

static bool s_wifi_ready = false;

static void ip_event_handler(void *arg, esp_event_base_t base,
                             int32_t event_id, void *event_data)
{
    if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_wifi_ready = true;
    }
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS flash init failed, erasing and retrying...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    wifista_init();

    /* 在 main 中注册 IP 事件，等拿到 IP 后再继续 */
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event_handler, NULL);

    ESP_LOGI(TAG, "等待 WiFi 连接...");
    while (!s_wifi_ready) {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
    /* IP 拿到了, 再等 3 秒让 DNS 等网络服务就绪 */
    ESP_LOGI(TAG, "已获取 IP, 等待网络就绪...");
    vTaskDelay(3000 / portTICK_PERIOD_MS);

    ESP_LOGI(TAG, "正在初始化 Blinker...");
    ret = blinker_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Blinker 初始化失败: %s", esp_err_to_name(ret));
    }

    while (1)
    {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
