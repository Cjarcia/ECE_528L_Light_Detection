# ECE 528L Lab 5: Light Detection

**Author:** Cristian Garcia
**Board:** TI MSP432P401R LaunchPad on the TI-RSLK MAX chassis
**Sensor:** TI OPT3001 Ambient Light Sensor on the BP-BASSENSORSMKII BoosterPack

This lab writes an I2C driver for the EUSCI_B1 module and uses it to read the OPT3001 light sensor. The robot's motor speed follows the measured light intensity: more light means faster, too little light means stop.

---

## Pre-Lab

### 1. Lux and the OPT3001 formula

Lux is the SI unit of illuminance, one lumen per square meter. It measures how much visible light falls on a surface, weighted to match the human eye.

The OPT3001 Result register is 16 bits: a 4-bit exponent E[3:0] (bits 15–12) and a 12-bit mantissa R[11:0] (bits 11–0).

$$\text{lux} = 0.01 \times 2^{E[3:0]} \times R[11:0]$$

### 2. OPT3001 I2C addresses

The address depends on what the ADDR pin is connected to.

| ADDR pin connected to | 7-bit address |
|---|---|
| GND | 0x44 |
| VDD | 0x45 |
| SDA | 0x46 |
| SCL | 0x47 |

On the BP-BASSENSORSMKII, ADDR is tied to GND, so the sensor uses **0x44**.

### 3. Structs in C

A struct groups several variables, which can be different types, under one name. It's used to keep related data together: a sensor reading with its exponent and mantissa, a point with x and y, or a register laid out as bit fields. The `OPT3001_Config` and `OPT3001_Result` types in this lab are both structs.

```c
#include <stdio.h>

typedef struct
{
    int x;
    int y;
} Point;

int main()
{
    Point p = {12, -7};

    printf("x = %d\n", p.x);
    printf("y = %d\n", p.y);

    p.x = 25;
    printf("x after update = %d\n", p.x);

    return 0;
}
```

Output:

```
x = 12
y = -7
x after update = 25
```

The full program is in `struct_example.c`.

**Reference:** TI OPT3001 datasheet, sections 7.6.1.1.1 (Result Register) and 7.3.4.1 (Serial Bus Address).

---

## Hardware

| Signal | MSP432 Pin |
|---|---|
| I2C SDA (UCB1SDA) | P6.4 |
| I2C SCL (UCB1SCL) | P6.5 |
| OPT3001 power | P4.5 |
| OPT3001 INT | P4.2 |
| Scope trigger | P8.0 |

The bumper switches were removed so the BoosterPack can plug in.

---

## EUSCI_B1 I2C Driver

`EUSCI_B1_I2C_Init` sets up the module as a single I2C master with 7-bit addressing, clocked from SMCLK.

$$N = \frac{12{,}000{,}000}{400{,}000} = 30$$

So `BRW = 30` gives a 400 kHz SCL (fast mode).

| Function | What it does |
|---|---|
| `EUSCI_B1_I2C_Send_A_Byte` | START, address + W, one data byte, STOP |
| `EUSCI_B1_I2C_Send_Multiple_Bytes` | START, address + W, each byte in the buffer, STOP |
| `EUSCI_B1_I2C_Receive_A_Byte` | Byte counter set to 1, START, address + R, read one byte (STOP is automatic) |
| `EUSCI_B1_I2C_Receive_Multiple_Bytes` | START, address + R, read each byte, set STOP before the last one |

## OPT3001 Driver

| Function | What it does |
|---|---|
| `OPT3001_Write_Data` | Sends one command byte (a register pointer) |
| `OPT3001_Read_Data` | Reads 2 bytes and joins them MSB first into a 16-bit value |
| `OPT3001_Write_Register` | Sends the register address and then the 16-bit value as two bytes |
| `OPT3001_Write_Configuration` | Writes an `OPT3001_Config` struct to the CONFIG register |
| `OPT3001_Init` | Powers the sensor from P4.5 and sets P4.2 as a pulled-up input. Then it writes the config: automatic full-scale range (RN = 0xC), 100 ms conversion time, latched mode, continuous conversions. |

---

## Procedure Results

### Lux readings

The main loop samples the sensor every 100 ms and prints the exponent, mantissa, lux and the duty cycle chosen by `Controller_2`.

| Condition | Exponent | Mantissa | Lux | Duty cycle |
|---|---|---|---|---|
| Sensor covered with a finger | 0 | ~1,120 | ~11 | 0% (stopped) |
| Room light | 6 | ~3,200 | ~2,050 – 2,160 | 15% |
| Flashlight from a distance | 8 | ~2,700 | ~6,900 – 7,000 | 22% |
| Flashlight close to the sensor (maximum) | 10 | ~2,230 | ~22,800 | 45% |

Checking one reading with the formula: E = 10 and R = 2228 give

$$0.01 \times 2^{10} \times 2228 = 0.01 \times 1024 \times 2228 = 22{,}814.72 \text{ lux}$$

which matches the terminal. As the light gets brighter, the sensor moves to a larger exponent (automatic full-scale mode), so the mantissa stays in range.

#### Covered with a finger
![Covered: about 11 lux, motors stopped](images/lux_covered.png)

#### Room light
![Room light: about 2,050 lux, 15% duty cycle](images/lux_room.png)

#### Flashlight from a distance
![Flashlight far: about 7,000 lux, 22% duty cycle](images/lux_flashlight_far.png)

#### Flashlight close to the sensor
![Flashlight close: about 22,800 lux, 45% duty cycle](images/lux_flashlight_close.png)

The highest value measured with the flashlight was about **22,800 lux**.

### I2C transaction

Captured at 50 µs/div. **Yellow (CH1) is SCL (P6.5), purple (CH2) is SDA (P6.4).**

![I2C transaction](ece528L_i2c_transaction.png)

The screen shows a full write from `OPT3001_Init`: a START (SDA falls while SCL is high), then several 9-clock groups (8 data bits plus an ACK each), then a STOP (SDA rises while SCL is high). Each group of 9 SCL pulses is one byte: the address byte first, then the register address and data bytes.

### OPT3001 address

Zoomed in to 10 µs/div on the first byte. The labels on the capture mark each SCL pulse (1–9) and the SDA value read on it.

![OPT3001 I2C address](ece528L_opt3001_i2c_address.png)

| SCL pulse | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|
| SDA | 1 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | 0 |
| Meaning | A6 | A5 | A4 | A3 | A2 | A1 | A0 | R/W̅ | ACK |

The first 7 bits are `100_0100` = **0x44**, the OPT3001 address (sent MSB first). The 8th bit is 0, a write. On the 9th clock the sensor pulls SDA low, which is the ACK, so the sensor recognized its address.

### SCL frequency

Zoomed in to 1 µs/div, with cursors placed on two falling edges of SCL one period apart.

![I2C clock frequency](ece528L_i2c_clk_freq.png)

| | Value |
|---|---|
| Expected | 400 kHz |
| Measured period (ΔX) | 2.500 µs |
| Measured frequency (1/ΔX) | **400.0 kHz** |
| SCL peak-to-peak | 3.32 V |

The small overshoot and ringing on each edge come from the long jumper wires and probe ground lead, not from the I2C signal itself.

---

## Task: Light-to-Speed Controller

`Controller_2` replaces the on/off `Controller_1` and runs every 1 ms from `Timer_A1_Periodic_Task`. Set `#define CONTROLLER 1` in `main.c` to switch back to the procedure version.

### Algorithm

1. **On/off with hysteresis.** The motors start when lux goes above `LUX_START` (1500) and stop when it drops below `LUX_STOP` (1000). The gap between the two keeps the motors from flickering on and off when the light sits right at the threshold.
2. **Linear mapping.** While running, the target duty cycle rises in a straight line from 15% at `LUX_START` to 70% at `LUX_MAX`:

$$\text{duty} = D_{min} + \frac{\text{lux} - L_{start}}{L_{max} - L_{start}} \times (D_{max} - D_{min})$$

with $D_{min} = 2250$ (15%) and $D_{max} = 10500$ (70%) out of a PWM period of 15000.

3. **Upper limit.** At or above `LUX_MAX`, the target stays at 70%. Then the applied duty cycle is clamped to 70% once more, so it can't go higher even if the settings are changed.
4. **Gradual change.** The applied duty cycle moves toward the target by at most 5 counts per millisecond. Going from 15% to 70% takes about 1.7 s, so the robot speeds up and slows down smoothly instead of jumping.
5. **Stop.** Below `LUX_STOP` the motors stop right away and the ramp resets.

15% is the starting point because below that the motors don't have enough torque to turn the wheels.

| Lux | Duty cycle |
|---|---|
| below 1000 | 0% (stopped) |
| 1,500 | 15.0% |
| 5,000 | 20.0% |
| 10,000 | 27.1% |
| 20,000 | 41.4% |
| 30,000 | 55.7% |
| 40,000 and up | 70.0% |

`LUX_MAX` is set to 40,000, above the 22,800 lux maximum measured with the flashlight. With this setting the flashlight drives the robot at up to about 45%, leaving headroom below the 70% cap. Setting `LUX_MAX` to 22,800 would let the flashlight reach the full 70%.

The RGB LED is green while the motors run and off when they're stopped.

### Demo Video

**Video:** https://youtube.com/shorts/GUHPUBGfxxc?is=dvA2ptUztfX44vwz

---

## Post-Lab Questions

### 1. Larger pull-up resistors

The I2C lines are open-drain. Devices only pull them low, and the pull-up resistor charges the line back high through the bus capacitance. The rise time follows the RC time constant, $\tau = R_p C_{bus}$. A much larger $R_p$ makes the rising edges slow and rounded, like a charging-capacitor curve, while the falling edges stay sharp. If the edges get too slow, the signal may not reach a valid logic high before the next clock edge, which corrupts data or makes devices miss bits.

### 2. Multiple devices on one bus

Every device has its own 7-bit address. All of them sit on the same SDA and SCL lines, but only the device whose address matches the first byte after a START answers with an ACK. The controller decides the direction with the R/W̅ bit that follows the address. 0 means the controller transmits, and 1 means it receives from the peripheral. To read a register, it first writes the register address (R/W̅ = 0), then sends a repeated START with R/W̅ = 1 to read the data back.

### 3. Advantages and disadvantages of I2C

| Advantages | Disadvantages |
|---|---|
| Only two wires for many devices | Slower than SPI (100 kHz – 1 MHz typical) |
| Addressing built in, no chip-select line per device | Half-duplex; data goes one way at a time |
| ACK/NACK confirms each byte was received | Pull-up resistors limit speed and bus length |
| Multi-master support | Address conflicts if two devices share an address |
| Widely supported by sensors | More protocol overhead (address, ACK bits) per byte |

### 4. Measured SCL frequency

The measured SCL frequency was **400.0 kHz** (period 2.500 µs), the same as the expected 400 kHz.

There's no discrepancy because the divider is exact: SMCLK is 12 MHz from the 48 MHz clock, and $\frac{12{,}000{,}000}{30} = 400{,}000$ with no remainder. The SCL edges in the capture also rise fast, so the master's clock synchronization (it waits to see SCL actually go high before timing the high period) adds almost no extra time. With weaker pull-ups or more bus capacitance, the rise time would be longer and the measured frequency would come out a little below 400 kHz.

---

## Files

| File | Purpose |
|---|---|
| `main.c` | Main loop, `Sample_Light_Sensor`, `Controller_1`, `Controller_2`, `Lux_To_Duty_Cycle` |
| `src/EUSCI_B1_I2C.c` | I2C driver |
| `src/OPT3001.c` | OPT3001 driver |
| `struct_example.c` | Pre-lab Q3 program |

## Running

1. Import the `Light_Detection` project into Code Composer Studio.
2. Build, then flash `Light_Detection.out`.
3. Open a serial terminal on the XDS110 Application/User UART port at 115200 baud, 8N1.
4. Press the chassis **Power** button and shine a flashlight on the OPT3001.
