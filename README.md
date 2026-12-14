# RP2040 Bare-Metal IMU Logger

Register-level firmware for the Raspberry Pi Pico (RP2040, ARM Cortex-M0+), written from the
RP2040 datasheet **without the Pico SDK's driver functions** (no `gpio_put`, `uart_init`, etc.).
The SDK is used only for the build system, boot code and register address headers.

The goal: read an IMU (MPU-6050) over I2C and stream the data over UART, with every peripheral
driven by my own code.

## Status

| Milestone | Status |
|---|---|
| Release peripherals from reset (`RESETS` block, with timeout) | ✅ Done |
| GPIO output: pad config, `FUNCSEL` to SIO, LED on GP15 | ✅ Done |
| Timer interrupt: `ALARM0` → NVIC → ISR toggles the LED every 0.5 s with no drift | ✅ Done |
| UART0 driver: 115200 8N1 from the 125 MHz peripheral clock, TX/RX with timeouts, loopback self-test | ✅ Done |
| Interrupt-driven UART with a ring buffer | ⏳ Next |
| I2C driver + MPU-6050 readings | ⏳ Planned |
| Full system: sample IMU on a timer, stream over UART | ⏳ Planned |
| DMA for UART output (stretch) | ⏳ Planned |

## Details worth noting

- **Drift-free timing.** The ISR schedules the next alarm as *previous target + period* instead of
  *now + period*, so interrupt latency never accumulates.
- **Baud rate math.** `BAUDDIV = 125 MHz / (16 × 115200) = 67.8168` → `IBRD = 67`, `FBRD = round(0.8168 × 64) = 52`,
  for an actual rate of ~115207 baud (~0.006% error).
- **Safe register access.** Small helpers in `drivers/reg.h` use the RP2040's atomic SET/CLR register aliases,
  so bits can be changed without read-modify-write races.
- **Self-test on boot.** With GP0 jumpered to GP1, the firmware sends a byte and checks it comes back.
  Pass → the timer starts and the LED blinks. Fail → the LED stays solid.

## Build

```bash
cd pico-baremetal
mkdir build && cd build
cmake .. && make
# Flash the .uf2 by holding BOOTSEL, or use SWD (J-Link / Picoprobe)
```

Requires the Pico SDK (`PICO_SDK_PATH`) and the ARM GCC toolchain.
