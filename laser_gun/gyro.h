#ifndef GYRO_H
#define GYRO_H
#include "cy_utils.h"
#include "cybsp.h"
#include "i2c.h"

static const uint8_t I2C_GYRO_DEV_ADDR = 0b00111100;
static const float G_CONVERSION = 16534;

void init_gyro();
void get_gs(float g_buf[]); // buf must be size of 3 or greater

// must be of size 6 -- formatted as x_lower, x_upper, y_lower, y_upper, z_lower, z_upper. set lower and upper to 0 if there is no threshold
bool exceeds_thresholds(float thresh_buf[]); 

#endif