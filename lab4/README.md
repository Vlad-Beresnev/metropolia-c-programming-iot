# Lab 4: UART and LoRa-E5

Status: firmware builds; wiring and behaviour have not been tested on hardware.

Important: the code assumes LoRa UART1 TX=GP4 and RX=GP5 at 9600 baud. The course board schematic or connector pin labels must be checked before connecting the module: the supplied photo does not establish its UART pin mapping. Update the three constants in main.c if the board uses other pins. Standard input/output is separate, on the Pico SDK default debug UART (UART0), as in labs 1 and 2.

Press SW0 (GP7). The program sends AT up to five times, waiting at most 500 ms each time, then requests firmware version and DevEui. It prints the DevEui as 16 lowercase hexadecimal characters without colons. The button must be released before another attempt. Commands follow Seeed's LoRa-E5 AT Command Specification V1.0.

Hardware checks: connect the debug UART terminal; verify response and the format against the module's actual DevEui; disconnect the LoRa module and verify five failed attempts; reconnect and retry. Test the response-time limit and repeated button presses on the device. Do not infer hardware success from the build alone.
