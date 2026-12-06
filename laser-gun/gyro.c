#include "gyro.h"

void init_gyro() {
    uint8_t buffer[2] = {0x20, 0b01100111};
    i2c_write_bytes(GYRO_I2C_HW, I2C_GYRO_DEV_ADDR, buffer, 2);
}

void get_gs(float g_buf[]) {
    uint8_t x_sub_low = 0b10101000;
    int8_t accel[6];
    i2c_write_bytes(GYRO_I2C_HW, I2C_GYRO_DEV_ADDR, &x_sub_low, 1);
    i2c_read_bytes(GYRO_I2C_HW, I2C_GYRO_DEV_ADDR, accel, 6);

    for(int i = 0; i < 3; ++i)
    {
        int16_t output = (accel[i*2 + 1] << 8) + accel[i*2];
        g_buf[i] = output/G_CONVERSION;
    }
}

bool exceeds_thresholds(float thresh_buf[]) {
    float g_buf[3];
    get_gs(g_buf);
    
    for(int i = 0; i < 3; i++) {
        float lower_thresh = thresh_buf[i * 2], upper_thresh = thresh_buf[i * 2 + 1];

        if(lower_thresh == 0 && upper_thresh == 0) continue;

        if(g_buf[i] < lower_thresh || g_buf[i] > upper_thresh) return true;
    }
    return false;
}
