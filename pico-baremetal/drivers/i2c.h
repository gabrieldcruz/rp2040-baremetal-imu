#ifndef I2C0_H
#define I2C0_H
#include <stdint.h>
#include <stdbool.h>

#define I2C0_OK 0
#define I2C0_ERR_ABORT (-1)
#define I2C0_ERR_TIMEOUT (-2)

bool i2c0_init(void);
int i2c0_read_reg(uint8_t addr, uint8_t reg, uint8_t *out);

#endif