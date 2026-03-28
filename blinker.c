#include "blinker.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "mqtt_client.h"
#include "cJSON.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "BLINKER";

/* ========== 内部状态 ========== */
static char s_mqtt_host[128]     = {0};
static int  s_mqtt_port          = 1883;
static char s_mqtt_clientid[128] = {0};
static char s_mqtt_username[128] = {0};
static char s_mqtt_password[128] = {0};

static esp_mqtt_client_handle_t s_mqtt_client   = NULL;
static blinker_callback_t       s_data_callback  = NULL;
static bool                      s_connected      = false;
static esp_timer_handle_t        s_hb_timer       = NULL;

/* LWT 遗嘱主题 & 消息 (必须是 static const) */
static char s_lwt_topic[128] = {0};
static const char *s_lwt_msg = "{\"state\":\"offline\"}";

/* ========== HTTP 注册 (获取 MQTT broker 信息) ========== */

/* HTTP 响应缓冲 */
static char  s_http_buf[2048] = {0};
static int   s_http_len       = 0;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    if (evt->event_id == HTTP_EVENT_ON_DATA) {
        int copy = evt->data_len;
        if (s_http_len + copy >= (int)sizeof(s_http_buf)) {
            copy = (int)sizeof(s_http_buf) - s_http_len - 1;
        }
        if (copy > 0) {
            memcpy(s_http_buf + s_http_len, evt->data, copy);
            s_http_len += copy;
        }
    }
    return ESP_OK;
}

static esp_err_t blinker_register(void)
{
    ESP_LOGI(TAG, "正在向 Blinker 服务器注册...");

    char url[256];
    snprintf(url, sizeof(url), "%s", BLINKER_REG_URL);

    char post_body[256];
    snprintf(post_body, sizeof(post_body),
             "{\"deviceName\":\"%s\",\"deviceType\":\"%s\"}",
             BLINKER_AUTH_KEY, BLINKER_DEVICE_TYPE);

    s_http_len = 0;
    memset(s_http_buf, 0, sizeof(s_http_buf));

    esp_http_client_config_t cfg = {
        .url            = url,
        .method         = HTTP_METHOD_POST,
        .event_handler  = http_event_handler,
        .timeout_ms     = 10000,
        .buffer_size    = 2048,
        .buffer_size_tx = 512,
    };
    /* 尝试使用系统 CA 证书包验证 HTTPS; 如果 menuconfig 中未启用则跳过 */
#ifdef CONFIG_ESP_TLS_USING_MBEDTLS
    cfg.skip_cert_common_name_check = true;
#endif

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "HTTP client init 失败");
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, post_body, (int)strlen(post_body));

    esp_err_t err = esp_http_client_perform(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP 请求失败: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    s_http_buf[s_http_len] = '\0';
    ESP_LOGI(TAG, "注册响应 [%d]: %s", status, s_http_buf);

    if (status != 200) {
        ESP_LOGE(TAG, "注册失败, HTTP 状态码: %d", status);
        return ESP_FAIL;
    }

    /* 解析 JSON: 从 detail 中提取 MQTT broker 信息 */
    cJSON *root = cJSON_Parse(s_http_buf);
    if (!root) {
        ESP_LOGE(TAG, "JSON 解析失败");
        return ESP_FAIL;
    }

    cJSON *detail = cJSON_GetObjectItem(root, "detail");
    if (!detail) {
        /* 某些版本返回格式不同, 尝试直接在根节点查找 */
        detail = root;
    }

    const char *fields[] = {"brokerhost", "brokerport", "clientid", "username", "password"};
    char      *targets[] = {s_mqtt_host,   NULL,         s_mqtt_clientid, s_mqtt_username, s_mqtt_password};
    int        lens[]    = {128,            0,            128,             128,              128};

    for (int i = 0; i < 5; i++) {
        cJSON *item = cJSON_GetObjectItem(detail, fields[i]);
        if (item) {
            if (i == 1) { /* port */
                s_mqtt_port = item->valueint;
            } else if (item->valuestring) {
                strncpy(targets[i], item->valuestring, (size_t)(lens[i] - 1));
            }
        }
    }

    /* 如果 response 中字段名不同, 也尝试其他常见命名 */
    if (s_mqtt_host[0] == '\0') {
        cJSON *h = cJSON_GetObjectItem(detail, "host");
        if (h && h->valuestring) strncpy(s_mqtt_host, h->valuestring, sizeof(s_mqtt_host) - 1);
    }
    if (s_mqtt_clientid[0] == '\0') {
        cJSON *cid = cJSON_GetObjectItem(detail, "clientId");
        if (cid && cid->valuestring) strncpy(s_mqtt_clientid, cid->valuestring, sizeof(s_mqtt_clientid) - 1);
    }

    cJSON_Delete(root);

    if (s_mqtt_host[0] == '\0') {
        ESP_LOGE(TAG, "未获取到 broker 地址, 请检查 AuthKey 是否正确");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "MQTT Broker: %s:%d", s_mqtt_host, s_mqtt_port);
    ESP_LOGI(TAG, "Client ID : %s", s_mqtt_clientid);

    return ESP_OK;
}

/* ========== MQTT 事件处理 ========== */

static void mqtt_event_handler(void *handler_args, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t evt = event_data;

    switch (event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "已连接到 Blinker MQTT Broker");
        /* 订阅下行 topic */
        {
            char topic[128];
            snprintf(topic, sizeof(topic), "/%s/r", BLINKER_AUTH_KEY);
            esp_mqtt_client_subscribe(s_mqtt_client, topic, 1);
            ESP_LOGI(TAG, "已订阅: %s", topic);
        }
        s_connected = true;
        /* 立即发一次心跳 */
        blinker_notify(NULL);   /* 发 state:online */
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT 已断开");
        s_connected = false;
        break;

    case MQTT_EVENT_DATA: {
        char topic[256]  = {0};
        char payload[1024] = {0};
        if (evt->topic && evt->topic_len > 0) {
            int len = evt->topic_len < (int)sizeof(topic) - 1 ? evt->topic_len : (int)sizeof(topic) - 1;
            memcpy(topic, evt->topic, len);
        }
        if (evt->data && evt->data_len > 0) {
            int len = evt->data_len < (int)sizeof(payload) - 1 ? evt->data_len : (int)sizeof(payload) - 1;
            memcpy(payload, evt->data, len);
        }
        ESP_LOGI(TAG, "收到数据 [%s]: %s", topic, payload);

        if (s_data_callback) {
            s_data_callback(payload);
        }
        break;
    }

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT 错误");
        if (evt->error_handle) {
            ESP_LOGE(TAG, "  错误类型: %d, errno: %d",
                     evt->error_handle->error_type,
                     evt->error_handle->esp_tls_last_esp_err);
        }
        break;

    default:
        break;
    }
}

/* ========== 心跳 ========== */

static void heartbeat_timer_cb(void *arg)
{
    if (!s_connected || !s_mqtt_client) return;

    char topic[128];
    snprintf(topic, sizeof(topic), "/%s/s", BLINKER_AUTH_KEY);

    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"state\":\"online\",\"deviceName\":\"%s\"}", BLINKER_AUTH_KEY);

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, topic, payload, 0, 1, false);
    if (msg_id >= 0) {
        ESP_LOGD(TAG, "心跳已发送 (msg_id=%d)", msg_id);
    }
}

/* ========== 公共 API ========== */

esp_err_t blinker_init(void)
{
    ESP_LOGI(TAG, "初始化 Blinker (AuthKey: %s)", BLINKER_AUTH_KEY);

    /* 1. HTTP 注册, 获取 MQTT broker 信息 */
    esp_err_t err = blinker_register();
    if (err != ESP_OK) {
        return err;
    }

    /* 2. 配置遗嘱 topic */
    snprintf(s_lwt_topic, sizeof(s_lwt_topic), "/%s/s", BLINKER_AUTH_KEY);

    /* 3. 启动 MQTT 客户端 */
    char uri[300];
    snprintf(uri, sizeof(uri), "mqtt://%s:%d", s_mqtt_host, s_mqtt_port);

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri   = uri,
        .credentials.client_id = s_mqtt_clientid,
        .credentials.username = s_mqtt_username,
        /* 如果 broker 不需要用户名密码, 传空字符串即可 */
        .session.keepalive     = BLINKER_KEEPALIVE_S,
        .session.last_will = {
            .topic  = s_lwt_topic,
            .msg    = s_lwt_msg,
            .retain = true,
        },
    };
    /* 只有密码非空时才设置 */
    if (s_mqtt_password[0] != '\0') {
        mqtt_cfg.credentials.authentication.password = s_mqtt_password;
    }

    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (!s_mqtt_client) {
        ESP_LOGE(TAG, "MQTT client init 失败");
        return ESP_FAIL;
    }

    esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID,
                                   mqtt_event_handler, NULL);
    err = esp_mqtt_client_start(s_mqtt_client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MQTT start 失败: %s", esp_err_to_name(err));
        return err;
    }

    /* 4. 启动周期心跳定时器 */
    esp_timer_create_args_t timer_args = {
        .callback = heartbeat_timer_cb,
        .name     = "blinker_hb",
    };
    err = esp_timer_create(&timer_args, &s_hb_timer);
    if (err == ESP_OK) {
        esp_timer_start_periodic(s_hb_timer, BLINKER_HEARTBEAT_S * 1000000ULL);
    }

    ESP_LOGI(TAG, "Blinker 初始化完成, 等待 MQTT 连接...");
    return ESP_OK;
}

esp_err_t blinker_notify(const char *msg)
{
    if (!s_connected || !s_mqtt_client) {
        ESP_LOGW(TAG, "MQTT 未连接, 无法发送通知");
        return ESP_ERR_INVALID_STATE;
    }

    char topic[128];
    snprintf(topic, sizeof(topic), "/%s/s", BLINKER_AUTH_KEY);

    char payload[512];

    if (msg == NULL || msg[0] == '\0') {
        /* 无消息时发纯心跳 */
        snprintf(payload, sizeof(payload),
                 "{\"state\":\"online\",\"deviceName\":\"%s\"}", BLINKER_AUTH_KEY);
    } else {
        /* 发送通知: 格式兼容 Blinker App */
        snprintf(payload, sizeof(payload),
                 "{\"fromDevice\":\"%s\",\"toDevice\":\"\",\"deviceType\":\"%s\","
                 "\"data\":{\"notice\":\"%s\"}}",
                 BLINKER_AUTH_KEY, BLINKER_DEVICE_TYPE, msg);
    }

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, topic, payload, 0, 1, false);
    ESP_LOGI(TAG, "通知已发送: %s (msg_id=%d)", msg ? msg : "heartbeat", msg_id);
    return (msg_id >= 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t blinker_print(const char *data)
{
    if (!s_connected || !s_mqtt_client) {
        ESP_LOGW(TAG, "MQTT 未连接, 无法发送数据");
        return ESP_ERR_INVALID_STATE;
    }

    char topic[128];
    snprintf(topic, sizeof(topic), "/%s/s", BLINKER_AUTH_KEY);

    /* 将用户数据包装在 Blinker 协议格式中 */
    char payload[1024];
    snprintf(payload, sizeof(payload),
             "{\"fromDevice\":\"%s\",\"toDevice\":\"\",\"deviceType\":\"%s\","
             "\"data\":%s}",
             BLINKER_AUTH_KEY, BLINKER_DEVICE_TYPE, data);

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, topic, payload, 0, 1, false);
    ESP_LOGI(TAG, "数据已发送 (msg_id=%d)", msg_id);
    return (msg_id >= 0) ? ESP_OK : ESP_FAIL;
}

void blinker_attach_data(blinker_callback_t cb)
{
    s_data_callback = cb;
}

bool blinker_is_connected(void)
{
    return s_connected;
}
