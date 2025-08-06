#ifndef IMAGE_DATA_H
#define IMAGE_DATA_H

#include <cstddef>
#include <cstdint>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <fstream>
#include <string>

#define WIDTH 1920
#define HEIGHT 1080

// IMU数据结构
struct imu_data {
    uint64_t timestamp_ms;  // 毫秒时间戳
    int16_t gx, gy, gz;     // 陀螺仪数据
    int16_t ax, ay, az;     // 加速度计数据
};

static inline uint64_t _tick_get(void)
{
    struct timespec ts1;
    clock_gettime(CLOCK_REALTIME, &ts1);
    return (uint64_t)((ts1.tv_sec * 1000) + (ts1.tv_nsec / 1000000));
}

#endif
