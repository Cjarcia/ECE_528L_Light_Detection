/**
 * @file main.c
 * @brief Main source code for the Light Detection program.
 *
 * Reads the OPT3001 ambient light sensor on the BP-BASSENSORSMKII BoosterPack
 * over I2C (EUSCI_B1) and controls the DC motors based on the measured lux.
 *
 *  - The main while loop samples the light sensor every 100 ms.
 *  - Timer A1 runs Timer_A1_Periodic_Task at 1 kHz, which calls the motor controller.
 *  - P8.0 goes high during OPT3001_Init so it can be used as an oscilloscope trigger.
 *
 * Controller_2 (the Task) maps the lux to the motor speed:
 *  - Below LUX_STOP the motors stop.
 *  - Between LUX_START and LUX_MAX the duty cycle rises linearly from 15% to 70%.
 *  - Above LUX_MAX the duty cycle stays at 70%; it never goes higher.
 *  - The duty cycle ramps toward its target a little every 1 ms, so the speed
 *    changes gradually instead of jumping.
 *
 * @author Cristian Garcia
 */

#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "msp.h"

#include "inc/Clock.h"
#include "inc/CortexM.h"
#include "inc/GPIO.h"
#include "inc/EUSCI_A0_UART.h"
#include "inc/Motor.h"
#include "inc/Timer_A1_Interrupt.h"
#include "inc/EUSCI_B1_I2C.h"
#include "inc/OPT3001.h"

// Enable DEBUG_ACTIVE to view the output of the printf statements
#define DEBUG_ACTIVE    1

// Initialize lux threshold. Must be modified based on light intensity
#define LUX_THRESHOLD   5000

// Use 1 for Controller_1 (procedure) or 2 for Controller_2 (task)
#define CONTROLLER      2

// ----- Controller_2 settings -----
// PWM period is 15000, so 1% duty cycle = 150

// Stop the motors when lux drops below LUX_STOP
#define LUX_STOP        1000

// Start the motors when lux rises above LUX_START (higher than LUX_STOP to avoid chatter)
#define LUX_START       1500

// Lux at which the motors reach the highest allowed speed.
// Set this to the maximum lux measured with the flashlight in step 33.
#define LUX_MAX         40000

// Lowest duty cycle that still turns the wheels: 15% of 15000
#define DUTY_MIN        2250

// Highest allowed duty cycle: 70% of 15000
#define DUTY_MAX        10500

// How much the duty cycle may change every 1 ms.
// 5 per ms -> 0% to 70% takes about 2.1 seconds
#define RAMP_STEP       5

// Declare struct for the light sensor
OPT3001_Result Light;

// Declare global variable to store lux value
static volatile double lux = 0;

// Declare global variable to indicate that lux has been measured by the light sensor
static uint8_t lux_done = 0;

// Set initial duty cycle of the left wheel to 25%
static uint16_t Duty_Cycle_Left = 3750;

// Set initial duty cycle of the right wheel to 25%
static uint16_t Duty_Cycle_Right = 3750;

// Controller_2 state
static uint16_t current_duty = 0;   // duty cycle being applied right now
static uint8_t motors_enabled = 0;  // 1 while lux is above the stop threshold

/**
 * @brief This function samples the OPT3001 Ambient Light Sensor and calculates the lux.
 *
 * lux = 0.01 * 2^E * R, where E is the 4-bit exponent and R is the 12-bit mantissa.
 * Interrupts are paused while the global lux is updated, since the 1 kHz
 * controller reads it and a double is not written in one instruction.
 *
 * @param None
 *
 * @return None
 */
void Sample_Light_Sensor();

/**
 * @brief This function enables the motors when the measured lux is greater than the specified threshold.
 *
 * @param None
 *
 * @return None
 */
void Controller_1();

/**
 * @brief Maps the measured lux to a target duty cycle.
 *
 * - lux below LUX_START:              DUTY_MIN
 * - LUX_START <= lux <= LUX_MAX:      linear from DUTY_MIN to DUTY_MAX
 * - lux above LUX_MAX:                DUTY_MAX (70%)
 *
 * @param lux_value The measured lux
 *
 * @return Target duty cycle, between DUTY_MIN and DUTY_MAX
 */
uint16_t Lux_To_Duty_Cycle(double lux_value);

/**
 * @brief Light-to-speed controller (Task). Called every 1 ms by Timer_A1_Periodic_Task.
 *
 * 1. Hysteresis: the motors turn on when lux > LUX_START and turn off when lux < LUX_STOP.
 * 2. When on, the target duty cycle comes from Lux_To_Duty_Cycle.
 * 3. The applied duty cycle moves toward the target by at most RAMP_STEP per call,
 *    so the speed changes gradually.
 * 4. When off, the motors stop right away and the applied duty cycle resets to 0.
 *
 * The RGB LED is green while the motors run and off while they are stopped.
 *
 * @param None
 *
 * @return None
 */
void Controller_2();

/**
 * @brief User-defined function executed by Timer A1 using a periodic interrupt.
 *
 * @param None
 *
 * @return None
 */
void Timer_A1_Periodic_Task(void);

void Sample_Light_Sensor()
{
    Light = OPT3001_Read_Light();
    double new_lux = (0.01) * (pow(2, Light.Exponent)) * (Light.Result);

    DisableInterrupts();
    lux = new_lux;
    lux_done = 1;
    EnableInterrupts();
}

void Controller_1()
{
    if (lux >= LUX_THRESHOLD)
    {
        Motor_Forward(Duty_Cycle_Left, Duty_Cycle_Right);
    }

    else
    {
        Motor_Stop();
    }
}

uint16_t Lux_To_Duty_Cycle(double lux_value)
{
    if (lux_value <= LUX_START)
    {
        return DUTY_MIN;
    }

    if (lux_value >= LUX_MAX)
    {
        return DUTY_MAX;
    }

    // Linear interpolation between (LUX_START, DUTY_MIN) and (LUX_MAX, DUTY_MAX)
    double fraction = (lux_value - LUX_START) / (double)(LUX_MAX - LUX_START);
    return (uint16_t)(DUTY_MIN + fraction * (DUTY_MAX - DUTY_MIN));
}

void Controller_2()
{
    double lux_now = lux;

    // Hysteresis on the on/off decision
    if (!motors_enabled && lux_now > LUX_START)
    {
        motors_enabled = 1;
    }
    else if (motors_enabled && lux_now < LUX_STOP)
    {
        motors_enabled = 0;
    }

    if (!motors_enabled)
    {
        current_duty = 0;
        Motor_Stop();
        LED2_Output(RGB_LED_OFF);
        return;
    }

    uint16_t target_duty = Lux_To_Duty_Cycle(lux_now);

    // Start from the lowest useful duty cycle instead of 0
    if (current_duty < DUTY_MIN)
    {
        current_duty = DUTY_MIN;
    }

    // Ramp toward the target by at most RAMP_STEP per millisecond
    if (current_duty + RAMP_STEP < target_duty)
    {
        current_duty += RAMP_STEP;
    }
    else if (current_duty > target_duty + RAMP_STEP)
    {
        current_duty -= RAMP_STEP;
    }
    else
    {
        current_duty = target_duty;
    }

    // Never go above 70%
    if (current_duty > DUTY_MAX)
    {
        current_duty = DUTY_MAX;
    }

    Duty_Cycle_Left = current_duty;
    Duty_Cycle_Right = current_duty;

    Motor_Forward(Duty_Cycle_Left, Duty_Cycle_Right);
    LED2_Output(RGB_LED_GREEN);
}

void Timer_A1_Periodic_Task(void)
{
#if CONTROLLER == 1
    Controller_1();
#else
    Controller_2();
#endif
}

int main(void)
{
    // Initialize the 48 MHz Clock
    Clock_Init48MHz();

    // Ensure that interrupts are disabled during initialization
    DisableInterrupts();

    // Initialize the built-in red LED and the RGB LEDs
    LED1_Init();
    LED2_Init();

    // Initialize the chassis board LEDs
    Chassis_Board_LEDs_Init();

    // Initialize EUSCI_A0_UART to use the printf function
    EUSCI_A0_UART_Init_Printf();

    // Initialize Timer A1 with interrupts enabled and an interrupt rate of 1 kHz
    Timer_A1_Interrupt_Init(&Timer_A1_Periodic_Task, TIMER_A1_INT_CCR0_VALUE);

    // Initialize the DC motors
    Motor_Init();

    // Initialize I2C using EUSCI_B1 module
    EUSCI_B1_I2C_Init();

    // P8.0 high: marks the start of the OPT3001 initialization (oscilloscope trigger)
    P8->OUT |= 0x01;

    // Initialize the OPT3001 Ambient Light Sensor
    OPT3001_Init();

    // P8.0 low: marks the end of the OPT3001 initialization
    P8->OUT &= ~0x01;

    // Enable the interrupts used by the timer modules and other peripherals
    EnableInterrupts();

    while(1)
    {
        Sample_Light_Sensor();

#ifdef DEBUG_ACTIVE
        printf("\nLight Sensor Exponent: %d\n", Light.Exponent);
        printf("Light Sensor Mantissa: %d\n", Light.Result);
        printf("Light Sensor Lux: %f\n", lux);
        printf("Duty Cycle: %d (%d%%)\n", current_duty, (current_duty * 100) / 15000);
#endif
        Clock_Delay1ms(100);
    }
}
