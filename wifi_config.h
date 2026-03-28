#ifndef WIFI_CONFIG_H
#define WIFI_CONFIG_H

#include "esp_event.h"
#include "esp_wifi.h"

/**
 * @brief WiFi 错误代码定义
 */
typedef enum {
    WIFI_SUCCESS = 0,                      // WiFi连接成功
    WIFI_ERR_INIT_FAILED = 1,             // WiFi初始化失败
    WIFI_ERR_CONFIG_FAILED = 2,           // WiFi配置失败
    WIFI_ERR_START_FAILED = 3,            // WiFi启动失败
    WIFI_ERR_CONNECT_FAILED = 4,          // WiFi连接失败
    WIFI_ERR_SSID_NOT_FOUND = 5,          // 未找到指定SSID
    WIFI_ERR_WRONG_PASSWORD = 6,          // WiFi密码错误
    WIFI_ERR_NO_IP = 7,                   // 未获取到IP地址
} wifi_error_code_t;

/**
 * @brief WiFi连接状态枚举
 */
typedef enum {
    WIFI_STATE_IDLE = 0,                  // 空闲状态
    WIFI_STATE_CONNECTING = 1,            // 正在连接
    WIFI_STATE_CONNECTED = 2,             // 已连接到AP
    WIFI_STATE_GOT_IP = 3,                // 已获得IP地址
    WIFI_STATE_FAILED = 4,                // 连接失败
} wifi_state_t;

/**
 * @brief 初始化WiFi并连接到指定SSID
 * 
 * @param ssid WiFi网络名称
 * @param password WiFi密码
 * @return wifi_error_code_t 错误代码
 */
wifi_error_code_t wifi_connect(const char *ssid, const char *password);

/**
 * @brief 获取WiFi当前连接状态
 * 
 * @return wifi_state_t 当前状态
 */
wifi_state_t wifi_get_state(void);

/**
 * @brief 获取已连接的本地IP地址字符串
 * 
 * @return const char* IP地址字符串 (如无IP则返回NULL)
 */
const char* wifi_get_ip_address(void);

/**
 * @brief 断开WiFi连接
 */
void wifi_disconnect(void);

#endif
