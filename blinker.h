#ifndef BLINKER_H
#define BLINKER_H

#include "esp_err.h"
#include <stdbool.h>

/*
 * Blinker (点灯科技) MQTT 接入组件
 *
 * 使用流程:
 *   1. 先确保 WiFi 已连接 (wifista_init + wifista_wait_connected)
 *   2. 调用 blinker_init() 完成注册与 MQTT 连接
 *   3. 用 blinker_notify() 向手机推送通知
 *   4. 用 blinker_print() 向 App 发送数据
 *   5. 用 blinker_attach_data() 注册回调接收 App 下发指令
 */

/* ---- 请在此处填入你的 Blinker 设备密钥 ---- */
#define BLINKER_AUTH_KEY     "a9ca381b6ad8"

/* ---- 可选配置 ---- */
#define BLINKER_REG_URL      "https://iot.diandeng.tech/api/v1/user/device/diy/register"
#define BLINKER_DEVICE_TYPE  "DiyESP32"
#define BLINKER_HEARTBEAT_S  60          /* 心跳间隔(秒) */
#define BLINKER_KEEPALIVE_S  300         /* MQTT KeepAlive(秒) */

/**
 * @brief App -> 设备 数据回调函数类型
 * @param data Blinker 下发的 JSON 字符串
 */
typedef void (*blinker_callback_t)(const char *data);

/**
 * @brief 初始化 Blinker: HTTP 注册 + 连接 MQTT + 启动心跳
 *        必须在 WiFi 已连接后调用
 */
esp_err_t blinker_init(void);

/**
 * @brief 向手机推送通知 (会触发手机系统通知栏提醒)
 * @param msg 通知内容, 如 "该吃药了"
 */
esp_err_t blinker_notify(const char *msg);

/**
 * @brief 向 Blinker App 发送数据
 * @param data JSON 格式字符串, 如 "{\"temp\":25.5}"
 */
esp_err_t blinker_print(const char *data);

/**
 * @brief 注册接收 App 下发数据的回调
 * @param cb  回调函数
 */
void blinker_attach_data(blinker_callback_t cb);

/**
 * @brief 查询 Blinker MQTT 是否已连接
 */
bool blinker_is_connected(void);

#endif /* BLINKER_H */
