# RP2040 Bare-Metal IMU Logger

A Raspberry Pi Pico reads a motion sensor (MPU-6050) **100 times per second** and streams the readings to a laptop as CSV.
The point of the project: **every peripheral driver is my own code, written from the datasheet.** No SDK driver functions
(no `gpio_put`, `uart_init`, `i2c_read_blocking`, `printf`, and so on).

> **The rule:** the Pico SDK boots the chip and sets up the clocks. Everything after that is mine.
> I use the SDK only for the build system, the startup code, and the register address headers (`hardware/regs/*.h`).

<p align="center">
  <img src="docs/setup_photo.jpg" width="380" alt="Pico WH, FTDI USB-serial board and MPU-6050 on a breadboard">
</p>

## Results

| What | Result |
|---|---|
| Sample rate | **100 Hz** from a hardware timer interrupt (measured ≈100 Hz, within ~1% of a phone stopwatch) |
| Reliability | **30,250 samples in a row (~5 min): 0 missed, 0 gaps** ([raw log](data/imu_log_5min.csv)) |
| Accelerometer at rest | ≈ **0, 0, 1000 mg** after boot calibration, noise ≈ ±5 mg |
| Gyroscope at rest | ≈ **0 °/s**, noise ≈ ±0.1 °/s |
| UART link use | ~40 bytes × 100 lines/s ≈ 4 KB/s of the 11.5 KB/s available at 115200 baud (~35%) |

**A 5-minute run** (tilting, flipping, and rotating the board near the start, then sitting still):

![Accelerometer and gyroscope over a 282-second run](docs/imu_run.png)

**Zoomed in on the motion.** When the board tilts, gravity (1000 mg) moves from Z onto X or Y. When it rotates, the gyro spikes.

![Zoom on the motion section](docs/imu_motion_zoom.png)

## How it works

![Block diagram](docs/block_diagram.png)

1. A **hardware timer** fires an interrupt every 10 ms.
2. The **timer interrupt handler** only counts (`tick_count++`), schedules the next alarm, and blinks the LED. It stays tiny on purpose.
3. The **main loop** sees the count go up and reads the sensor: one **14-byte I2C burst read** gets acceleration, temperature and rotation from the *same instant*.
4. It converts the numbers and formats a CSV line, then hands it to the UART driver.
5. `uart0_write()` drops the bytes into a **ring buffer** and returns right away. A **UART interrupt** moves them into the hardware FIFO in the background, so the main loop never waits for the wire.
6. An FTDI board turns the UART signal into USB, and the laptop logs it.

If the main loop ever fell behind, the count would jump by more than 1. That's what the `missed` column measures, and it stayed at 0.

### Wiring

![Wiring diagram](docs/wiring_diagram.png)

## The drivers

All of these talk to hardware by reading and writing memory-mapped registers (see `drivers/reg.h`).

| Driver | What it does | Interesting part |
|---|---|---|
| `drivers/resets.c` | Takes hardware blocks out of reset | Polls `RESET_DONE` with a timeout, so nothing can hang forever |
| GPIO (in `main.c`) | LED on GP15 | Pin mux (`FUNCSEL`), pad settings, and the SIO block's separate SET/CLR/XOR registers |
| Timer (in `main.c`) | 100 Hz interrupt | Two enables (timer `INTE` + CPU `NVIC`); next alarm = *previous target + period*, so timing never drifts |
| `drivers/uart.c` | UART0 at 115200 baud | Baud math from the 125 MHz clock: 125 MHz / (16 × 115200) = 67.8168 → `IBRD = 67`, `FBRD = 52` (~0.006% error). Interrupt-driven TX with a short critical section when starting a transfer |
| `lib/ringbuf.c` | 256-byte ring buffer | Single producer / single consumer: `main` only moves `head`, the ISR only moves `tail`, so no locks are needed. Tested on the laptop with `tests/test_ringbuf.c` (7/7 pass) |
| `drivers/i2c.c` | I2C0 at 100 kHz | Register read, register write, and burst read. Every call returns OK, ABORT (the device didn't answer) or TIMEOUT |

**The sensor (MPU-6050):** address `0x68`, `WHO_AM_I` (register `0x75`) reads `0x68`. It powers up asleep (`PWR_MGMT_1` = `0x40`),
so the firmware writes `0x01` to wake it and use the gyro as its clock. At the default ranges, 16384 counts = 1 g and 131 counts = 1 °/s.

## Bugs worth telling

| Bug | How I found it | Lesson |
|---|---|---|
| FTDI powered on but never showed up on the Mac | Same result on a second computer → the cable | A charge-only USB cable has no data wires |
| `multiple definition of uart_init` | Linker error: the SDK's UART driver (pulled in by `pico_stdlib`) used the same name | Prefix your API (`uart0_`, `i2c0_`) |
| "It still works" after a refactor, but it was the old firmware | The old code printed the same thing | Test with output only the new code can produce |
| Interrupt-driven UART "worked," but the interrupt never ran | Short messages fit in the 32-byte FIFO | Send >32 bytes so the ISR *has* to send the rest |
| Accelerometer read 1.6 g lying flat | Total acceleration at rest must be 1 g at any angle. Flip test: upside down read −0.4 g, not −1.6 g | It was a +600 mg Z offset, fixed with boot calibration |
| 0.7% of CSV lines garbled during one run | The Pico's own `missed` counter stayed at 0, and losses only happened while I handled the board | The press-fit (unsoldered) FTDI header was slipping. Count on the device so you can tell firmware loss from link loss |

## Build and run

Requirements: the Raspberry Pi Pico VS Code extension (Pico SDK 2.3.1, ARM GCC), a Pico/Pico W, an MPU-6050 board, a 3.3 V USB-serial adapter.

```bash
# Build: VS Code → "Raspberry Pi Pico: Compile Project"
# Flash: hold BOOTSEL while plugging in, then copy the .uf2
cp pico-baremetal/build/pico-baremetal.uf2 /Volumes/RPI-RP2/

# Watch the output (macOS)
screen /dev/cu.usbserial-XXXX 115200

# Or save it to a CSV file
(stty 115200 raw; cat) < /dev/cu.usbserial-XXXX | tee imu_log.csv

# Ring buffer unit tests (runs on the laptop)
cd pico-baremetal
clang -Wall -Wextra -o build/test_ringbuf tests/test_ringbuf.c lib/ringbuf.c && ./build/test_ringbuf
```

Keep the board **flat and still for the first second** after power-up. That's when it calibrates.

## Repo layout

```
pico-baremetal/
├── main.c              timer, LED, IMU bring-up, calibration, 100 Hz loop
├── drivers/            reg.h, resets.c/.h, uart.c/.h, i2c.c/.h
├── lib/                ringbuf.c/.h
└── tests/              test_ringbuf.c
docs/                   photo, diagrams, charts
data/                   imu_log_5min.csv (30,250 samples)
```

## Resources I used

- [RP2040 Datasheet](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf): resets, IO bank, pads, SIO, timer, UART (PL011), I2C (DesignWare), NVIC
- [Raspberry Pi Pico W Datasheet](https://pip-assets.raspberrypi.com/categories/686-raspberry-pi-pico-w/documents/RP-008312-DS-2-pico-w-datasheet.pdf) and [pico.pinout.xyz](https://pico.pinout.xyz): pinout
- [Pico SDK](https://github.com/raspberrypi/pico-sdk): build system, startup code, and the `hardware/regs/*.h` register headers
- [MPU-6000/MPU-6050 Product Specification](https://courses.cs.washington.edu/courses/cse466/14au/labs/l4/PS-MPU-6000A-00v3.4.pdf): I2C address, AD0 pin
- [MPU-6000/MPU-6050 Register Map and Descriptions](https://shop.cpu.com.tw/upload/2013/03/RM-MPU-6000A.pdf): WHO_AM_I, PWR_MGMT_1, accel/gyro registers and scales
- SparkFun FTDI Basic Breakout 3.3 V (DEV-09873): USB-serial adapter

## Status

| Milestone | |
|---|---|
| M0 Setup | ✅ |
| M1 Register-level LED blink | ✅ |
| M2 Timer interrupt | ✅ |
| M3 UART driver (blocking → ring buffer → interrupt-driven) | ✅ |
| M4 I2C driver + MPU-6050 (WHO_AM_I, wake, burst read, calibration) | ✅ |
| M5 Full system: 100 Hz CSV stream, 0 missed samples | ✅ |
| M6 DMA for UART output | ⏳ stretch |
