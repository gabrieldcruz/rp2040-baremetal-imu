#include <stdint.h>
#include <stdbool.h>

#include "hardware/regs/addressmap.h"   /* must be first of the SDK regs */
#include "hardware/regs/i2c.h"
#include "hardware/regs/io_bank0.h"
#include "hardware/regs/resets.h"

#include "reg.h"
#include "resets.h"
#include "i2c.h"

/* 100 kHz standard mode: 10 us period, split 5 us high / 5 us low.
   I2C block clock = clk_sys = 125 MHz -> 125 * 5 = 625 cycles each.
   Spec minimums: high >= 4.0 us, low >= 4.7 us. Hardware adds a few
   cycles, so the real clock is slightly under 100 kHz (safe). */
#define I2C0_SCL_HCNT 625u
#define I2C0_SCL_LCNT 625u
#define I2C0_TIMEOUT_LOOPS 100000u

/* Set up I2C0 as controller on GP4 (SDA) / GP5 (SCL), 100 kHz.
   Returns false if I2C0 never came out of reset. */
bool i2c0_init(void)
{
    /* Release I2C0 from reset; stop if it times out. */
    if (!resets_release(RESETS_RESET_I2C0_BITS)) {
        return false;
    }

    /* Give GP4 and GP5 to I2C0 (FUNCSEL = 3 on both). */
    reg_write(IO_BANK0_BASE + IO_BANK0_GPIO4_CTRL_OFFSET,
              IO_BANK0_GPIO4_CTRL_FUNCSEL_VALUE_I2C0_SDA);
    reg_write(IO_BANK0_BASE + IO_BANK0_GPIO5_CTRL_OFFSET,
              IO_BANK0_GPIO5_CTRL_FUNCSEL_VALUE_I2C0_SCL);

    /* Disable first: CON and the SCL counts can only be changed while off. */
    reg_write(I2C0_BASE + I2C_IC_ENABLE_OFFSET, 0u);

    /* Controller, standard speed, repeated start allowed, device mode off
       (= 0x63). SPEED is a 2-bit field, so its value is shifted into place. */
    reg_write(I2C0_BASE + I2C_IC_CON_OFFSET,
              I2C_IC_CON_MASTER_MODE_BITS
            | (I2C_IC_CON_SPEED_VALUE_STANDARD << I2C_IC_CON_SPEED_LSB)
            | I2C_IC_CON_IC_RESTART_EN_BITS
            | I2C_IC_CON_IC_SLAVE_DISABLE_BITS);

    /* SCL high/low times for ~100 kHz (see math at top). */
    reg_write(I2C0_BASE + I2C_IC_SS_SCL_HCNT_OFFSET, I2C0_SCL_HCNT);
    reg_write(I2C0_BASE + I2C_IC_SS_SCL_LCNT_OFFSET, I2C0_SCL_LCNT);

    /* Enable last: configure -> enable -> use. */
    reg_write(I2C0_BASE + I2C_IC_ENABLE_OFFSET, I2C_IC_ENABLE_ENABLE_BITS);

    return true;
}

/* Read one register from a device:
   START | addr+W | reg | RESTART | addr+R | data | STOP
   Returns I2C0_OK, I2C0_ERR_ABORT (NACK etc.), or I2C0_ERR_TIMEOUT. */
int i2c0_read_reg(uint8_t addr, uint8_t reg, uint8_t *out)
{
    /* Target address can only change while the block is off. */
    reg_write(I2C0_BASE + I2C_IC_ENABLE_OFFSET, 0u);
    reg_write(I2C0_BASE + I2C_IC_TAR_OFFSET, addr);
    reg_write(I2C0_BASE + I2C_IC_ENABLE_OFFSET, I2C_IC_ENABLE_ENABLE_BITS);

    /* Clear any old abort flag (this register clears it when READ). */
    (void)reg_read(I2C0_BASE + I2C_IC_CLR_TX_ABRT_OFFSET);

    /* Command 1: write the register number (hardware sends START + addr+W first). */
    reg_write(I2C0_BASE + I2C_IC_DATA_CMD_OFFSET, reg);

    /* Command 2: read one byte, with a repeated start before it and STOP after it. */
    reg_write(I2C0_BASE + I2C_IC_DATA_CMD_OFFSET,
              I2C_IC_DATA_CMD_CMD_BITS | I2C_IC_DATA_CMD_RESTART_BITS | I2C_IC_DATA_CMD_STOP_BITS);

    /* Wait for the answer, or an abort (NACK), or give up. */
    for (uint32_t i = 0; i < I2C0_TIMEOUT_LOOPS; i++) {
        if (reg_read(I2C0_BASE + I2C_IC_RAW_INTR_STAT_OFFSET) & I2C_IC_RAW_INTR_STAT_TX_ABRT_BITS) {
            (void)reg_read(I2C0_BASE + I2C_IC_CLR_TX_ABRT_OFFSET);   /* clear it */
            return I2C0_ERR_ABORT;
        }
        if (reg_read(I2C0_BASE + I2C_IC_RXFLR_OFFSET) > 0u) {        /* byte arrived */
            *out = (uint8_t)(reg_read(I2C0_BASE + I2C_IC_DATA_CMD_OFFSET) & 0xFFu);
            return I2C0_OK;
        }
    }
    return I2C0_ERR_TIMEOUT;
}