# Lab 3: stepper motor

Status: firmware builds; motor, sensor and timing have not been tested on hardware.

Connect the course motor driver to its specified six-pin connector, motor to the driver, and dispenser optical sensor to ADC_1 as described in Lab3_Stepper_motor.pdf. The code uses GP2, GP3, GP6, GP13 for the driver and GP28 for the sensor. Confirm orientation with the course instructions before applying power. Do not connect the motor directly to GPIO.

Standard input/output uses the course debug UART (as in labs 1 and 2), not USB serial. Connect the debug probe and use a serial terminal with the board's usual UART settings.

Commands (press Enter):
- `status`: report calibration and measured steps per revolution.
- `calib`: find one falling edge, measure three revolutions, and average them. If no edge is seen within 10,000 steps per search, calibration fails.
- `run`: one calibrated revolution; `run 8` is equivalent; `run 1` is one eighth. Negative values run in the opposite direction. Calibrate first.

The last motor phase remains energized to hold position. Calibration is lost after reset. The 3 ms delay and sensor edge detection must be checked with the real mechanism. While calibration or movement runs, commands wait until the motion finishes.

Hardware checks: verify initial status; calibrate and check the average is plausible; test `run`, `run 8`, `run 1` and reverse; check that a disconnected sensor produces an error; verify commands again after reset.
