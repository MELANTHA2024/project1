#include "wifi_config.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_ip_addr.h"
#include "esp_wifi_types.h"

static const char *TAG = "WIFI_CONFIG";

// 静态变量保存WiFi状态和IP地址
static wifi_state_t current_state = WIFI_STATE_IDLE;
static char ip_address[16] = {0};

/**
 * @brief WiFi事件处理函数
 */
static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "[UART] WiFi STA启动");
                printf("[UART] WiFi STA启动\n");
                current_state = WIFI_STATE_CONNECTING;
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_CONNECTED:
                ESP_LOGI(TAG, "[UART] 成功连接到AP");
                printf("[UART] 成功连接到AP\n");
                current_state = WIFI_STATE_CONNECTED;
                break;

            case WIFI_EVENT_STA_DISCONNECTED: {
                wifi_event_sta_disconnected_t *disconnected = 
                    (wifi_event_sta_disconnected_t *)event_data;
                
                printf("[UART] WiFi连接断开\n");
                printf("[ERROR_CODE] %d - ", disconnected->reason);
                
                // 根据断开原因打印错误信息
                switch (disconnected->reason) {
                    case WIFI_REASON_UNSPECIFIED:
                        printf("未指定的原因\n");
                        break;
                    case WIFI_REASON_AUTH_EXPIRE:
                        printf("认证过期\n");
                        break;
                    case WIFI_REASON_AUTH_LEAVE:
                        printf("认证离开\n");
                        break;
                    case WIFI_REASON_ASSOC_EXPIRE:
                        printf("关联过期\n");
                        break;
                    case WIFI_REASON_ASSOC_TOOMANY:
                        printf("关联过多\n");
                        break;
                    case WIFI_REASON_NOT_AUTHED:
                        printf("未认证\n");
                        break;
                    case WIFI_REASON_NOT_ASSOCED:
                        printf("未关联\n");
                        break;
                    case WIFI_REASON_ASSOC_LEAVE:
                        printf("关联离开\n");
                        break;
                    case WIFI_REASON_ASSOC_NOT_AUTHED:
                        printf("关联未认证\n");
                        break;
                    case WIFI_REASON_DISASSOC_PWRCAP_BAD:
                        printf("电源管理断开\n");
                        break;
                    case WIFI_REASON_BEACON_TIMEOUT:
                        printf("信标超时\n");
                        break;
                    case WIFI_REASON_NO_AP_FOUND:
                        printf("未找到AP\n");
                        break;
                    case WIFI_REASON_AUTH_FAIL:
                        printf("认证失败 (密码可能错误)\n");
                        break;
                    case WIFI_REASON_ASSOC_FAIL:
                        printf("关联失败\n");
                        break;
                    case WIFI_REASON_HANDSHAKE_TIMEOUT:
                        printf("握手超时\n");
                        break;
                    default:
                        printf("其他原因\n");
                        break;
                }
                
                current_state = WIFI_STATE_FAILED;
                // 重新连接
                esp_wifi_connect();
                break;
            }

            default:
                break;
        }
    } 
    else if (event_base == IP_EVENT) {
        switch (event_id) {
            case IP_EVENT_STA_GOT_IP: {
                ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
                
                // 保存IP地址
                esp_ip4_addr_t ip_addr = event->ip_info.ip;
                snprintf(ip_address, sizeof(ip_address), 
                        "%d.%d.%d.%d",
                        IP2STR(&ip_addr));
                
                ESP_LOGI(TAG, "[UART] 获得IP地址: %s", ip_address);
                printf("[UART] 获得IP地址: %s\n", ip_address);
                printf("[UART] WiFi连接成功！连接状态: [%d]\n", WIFI_SUCCESS);
                
                current_state = WIFI_STATE_GOT_IP;
                break;
            }

            case IP_EVENT_STA_LOST_IP:
                ESP_LOGW(TAG, "[UART] 失去IP地址");
                printf("[UART] 失去IP地址\n");
                memset(ip_address, 0, sizeof(ip_address));
                break;

            default:
                break;
        }
    }
}

/**
 * @brief 初始化WiFi并连接到指定SSID
 */
wifi_error_code_t wifi_connect(const char *ssid, const char *password)
{
    if (!ssid || !password) {
        printf("[UART] 错误: SSID或密码为空！\n");
        printf("[ERROR_CODE] %d\n", WIFI_ERR_INIT_FAILED);
        return WIFI_ERR_INIT_FAILED;
    }

    // 初始化网络接口
    esp_netif_init();
    
    // 创建事件循环
    esp_event_loop_create_default();
    
    // 注册WiFi和IP事件
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, &event_handler, NULL);

    // 创建WiFi Netif
    esp_netif_create_default_wifi_sta();

    // WiFi配置结构体
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    
    // 初始化WiFi
    esp_err_t ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        printf("[UART] WiFi初始化失败！\n");
        printf("[ERROR_CODE] %d\n", WIFI_ERR_INIT_FAILED);
        return WIFI_ERR_INIT_FAILED;
    }

    // 设置WiFi模式为STA
    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        printf("[UART] 设置WiFi模式失败！\n");
        printf("[ERROR_CODE] %d\n", WIFI_ERR_CONFIG_FAILED);
        return WIFI_ERR_CONFIG_FAILED;
    }

    // 配置WiFi连接参数
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = {0},
            .password = {0},
            .scan_method = WIFI_FAST_SCAN,
            .bssid_set = false,
        }
    };
    
    // 安全地复制SSID和密码
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);

    // 设置WiFi配置
    ret = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (ret != ESP_OK) {
        printf("[UART] 配置WiFi参数失败！\n");
        printf("[ERROR_CODE] %d\n", WIFI_ERR_CONFIG_FAILED);
        return WIFI_ERR_CONFIG_FAILED;
    }

    // 启动WiFi
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        printf("[UART] 启动WiFi失败！\n");
        printf("[ERROR_CODE] %d\n", WIFI_ERR_START_FAILED);
        return WIFI_ERR_START_FAILED;
    }

    printf("[UART] WiFi初始化完成，正在连接到: %s ...\n", ssid);
    
    return WIFI_SUCCESS;
}

/**
 * @brief 获取WiFi当前连接状态
 */
wifi_state_t wifi_get_state(void)
{
    return current_state;
}

/**
 * @brief 获取已连接的本地IP地址字符串
 */
const char* wifi_get_ip_address(void)
{
    if (current_state == WIFI_STATE_GOT_IP && ip_address[0] != '\0') {
        return ip_address;
    }
    return NULL;
}

/**
 * @brief 断开WiFi连接
 */
void wifi_disconnect(void)
{
    esp_wifi_disconnect();
    esp_wifi_stop();
    current_state = WIFI_STATE_IDLE;
    memset(ip_address, 0, sizeof(ip_address));
    printf("[UART] WiFi已断开连接\n");
}
