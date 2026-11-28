/*
 * Minimal QMI8658 driver: accelerometer only. Register map: QMI8658A datasheet.
 */
#include "imu.h"

#include "esp_check.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bsp/esp-bsp.h"

static const char *TAG = "imu";

#define REG_WHO_AM_I    0x00  /* reads 0x05 */
#define REG_CTRL1       0x02  /* bit6 = register address auto-increment */
#define REG_CTRL2       0x03  /* accel: bits6:4 full scale, bits3:0 output data rate */
#define REG_CTRL7       0x08  /* bit0 accel enable, bit1 gyro enable */
#define REG_AX_L        0x35  /* AX_L, AX_H, AY_L, AY_H, AZ_L, AZ_H (little endian) */
#define REG_RESET       0x60  /* write 0xB0 = soft reset */

#define WHO_AM_I_VALUE  0x05
#define CTRL2_4G_LP21HZ ((0x1 << 4) | 0xD) /* +/-4 g, 21 Hz low-power accel-only mode */
#define LSB_PER_G_4G    8192

#define I2C_TIMEOUT_MS  50

static i2c_master_dev_handle_t s_dev;

static esp_err_t write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t read_regs(uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, out, len, I2C_TIMEOUT_MS);
}

esp_err_t imu_init(void)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    ESP_RETURN_ON_FALSE(bus, ESP_ERR_INVALID_STATE, TAG, "no I2C bus");

    const uint8_t addrs[] = {0x6B, 0x6A}; /* depends on the SA0 strap */
    uint8_t addr = 0;
    for (size_t i = 0; i < sizeof(addrs) && !addr; i++) {
        if (i2c_master_probe(bus, addrs[i], I2C_TIMEOUT_MS) == ESP_OK) {
            addr = addrs[i];
        }
    }
    ESP_RETURN_ON_FALSE(addr, ESP_ERR_NOT_FOUND, TAG, "QMI8658 not found at 0x6B/0x6A");

    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &s_dev), TAG, "add device");

    uint8_t id = 0;
    ESP_RETURN_ON_ERROR(read_regs(REG_WHO_AM_I, &id, 1), TAG, "read WHO_AM_I");
    ESP_RETURN_ON_FALSE(id == WHO_AM_I_VALUE, ESP_ERR_INVALID_RESPONSE, TAG,
                        "unexpected WHO_AM_I 0x%02x at 0x%02x", id, addr);

    write_reg(REG_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(write_reg(REG_CTRL1, 1 << 6), TAG, "CTRL1");      /* auto-increment */
    ESP_RETURN_ON_ERROR(write_reg(REG_CTRL2, CTRL2_4G_LP21HZ), TAG, "CTRL2");
    ESP_RETURN_ON_ERROR(write_reg(REG_CTRL7, 0), TAG, "CTRL7");           /* all sensors off */
    ESP_LOGI(TAG, "QMI8658 found at 0x%02x", addr);
    return ESP_OK;
}

esp_err_t imu_accel_enable(bool on)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    return write_reg(REG_CTRL7, on ? 0x01 : 0x00);
}

esp_err_t imu_read_mg(int16_t *x, int16_t *y, int16_t *z)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t d[6];
    ESP_RETURN_ON_ERROR(read_regs(REG_AX_L, d, sizeof(d)), TAG, "read accel");
    int16_t raw[3];
    for (int i = 0; i < 3; i++) {
        raw[i] = (int16_t)(d[2 * i] | (d[2 * i + 1] << 8));
    }
    *x = (int16_t)(raw[0] * 1000 / LSB_PER_G_4G);
    *y = (int16_t)(raw[1] * 1000 / LSB_PER_G_4G);
    *z = (int16_t)(raw[2] * 1000 / LSB_PER_G_4G);
    return ESP_OK;
}
