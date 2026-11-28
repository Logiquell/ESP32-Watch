#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/*
 * Minimal QMI8658 accelerometer driver (gyro unused) on the board's shared I2C bus.
 * The IMU's interrupt line isn't available to the ESP32 in the BSP, so it is polled.
 */

/* Find the QMI8658 (0x6B or 0x6A), reset it, and leave the accelerometer off. */
esp_err_t imu_init(void);

/* Accelerometer on (low-power mode, ~21 Hz, +/-4 g) or off (lowest IMU current). */
esp_err_t imu_accel_enable(bool on);

/* Latest acceleration in milli-g, sensor axes. */
esp_err_t imu_read_mg(int16_t *x, int16_t *y, int16_t *z);
