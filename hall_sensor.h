#ifndef HALL_SENSOR_H
#define HALL_SENSOR_H

#include "driver/gpio.h"

// 定义霍尔传感器连接的引脚 (避开 0, 1, 2，使用 5)
#define HALL_SENSOR_GPIO     GPIO_NUM_4

// 初始化函数
void hall_sensor_init(void);

// 获取当前状态：返回 1 表示检测到磁铁（药盒关），0 表示未检测到（药盒开）
// 注意：大部分霍尔模块是低电平触发，所以逻辑可能需要反转
int hall_sensor_get_state(void);

#endif