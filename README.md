# LAMP Kit – IIT Bhubaneswar

## Software and Hardware Design of Power and Temperature Control Circuit for LAMP Kit

This repository contains the hardware and firmware developed for a LAMP (Loop-Mediated Isothermal Amplification) kit during a summer research internship at IIT Bhubaneswar. The project focuses on designing a reliable temperature-control system capable of maintaining the constant operating temperature required for LAMP-based molecular diagnostics.

The system combines embedded firmware, power electronics, temperature sensing, and custom PCB design to achieve accurate thermal regulation using a PID control algorithm.

---

## Project Overview

LAMP is an isothermal nucleic acid amplification technique that requires precise temperature regulation, typically around **65 °C**, throughout the reaction process. To satisfy this requirement, a complete control system was designed and implemented, consisting of:

- PID-based temperature control
- Custom PCB designed in KiCad
- ATmega328P standalone microcontroller
- PT100 RTD temperature sensor
- MAX31865 RTD-to-digital converter
- Heater driver circuit using BJT and MOSFET
- Dual buck-converter power supply
- LCD-based user interface
- Battery-powered operation

---

## Development Workflow

The project was developed in two stages.

### Stage 1: Prototype Validation

The initial system was implemented on hardware level using commercial modules to validate the heater control strategy and temperature regulation algorithm.

The prototype consisted of:

- Arduino Uno
- MAX6675 thermocouple interface
- K-type thermocouple
- IRFZ44N MOSFET
- S8050 BJT driver
- PTC heater
- 16×2 I²C LCD

The primary objective of this stage was to:

- Verify the PID control algorithm.
- Study the thermal behavior of the heater.
- Tune the controller gains.
- Test PWM-based heater regulation.
- Identify hardware issues in the switching stage.

During this phase, several practical issues such as PID oscillations, MOSFET gate voltage drop, and signal inversion in the BJT-MOSFET driver were investigated and resolved.

---

### Stage 2: Custom PCB Implementation

After achieving stable temperature regulation and validating the control algorithm, the prototype design was migrated to a custom PCB designed in KiCad.

The final hardware includes:

- Standalone ATmega328P microcontroller
- PT100 RTD temperature sensor
- MAX31865 RTD interface
- LM2679 heater power supply
- LM2596 logic power supply
- Protection circuitry
- LCD interface
- User control buttons
- Buzzer and status indicators

The transition from the hardware prototype testing to a dedicated PCB improved reliability, compactness, and suitability for practical LAMP applications.

## System Architecture

The system consists of four major subsystems:

### 1. Power Management

- Battery input with protection circuitry
- Fuse protection
- Reverse-polarity protection using SB580 Schottky diode
- Transient suppression using SMBJ28A TVS diode
- Dual buck converters:

  - LM2679 adjustable converter for the heater
  - LM2596 fixed 5 V converter for logic circuitry

### 2. Temperature Sensing

- PT100 RTD sensor
- MAX31865 interface module
- SPI communication with ATmega328P
- High-accuracy temperature measurement

### 3. Heater Control

- PID control algorithm
- PWM-based power regulation
- S8050 transistor driver
- IRFZ44N MOSFET switching stage
- Stable temperature regulation around 65 °C

### 4. User Interface

- 16×2 I²C LCD display
- Navigation buttons
- Status LED
- Buzzer notifications
- ISP programming header

---

## Hardware Components

| Component | Purpose |
|------------|------------|
| ATmega328P-PU | Main controller |
| PT100 | Temperature sensing |
| MAX31865 | RTD interface |
| LM2679 | Heater power supply |
| LM2596 | Logic power supply |
| IRFZ44N | Heater switching |
| S8050 | Gate driver |
| 16×2 LCD | User interface |
| SMBJ28A | Surge protection |
| SB580 | Reverse-polarity protection |

---

## PCB Design Features

- Two-layer PCB designed in KiCad
- High-current heater traces
- Separate power and signal grounds
- Star-ground topology
- Decoupling and filtering network
- Compact embedded implementation

---

## Firmware Features

- PID temperature control
- Anti-windup protection
- PWM heater control
- Real-time temperature monitoring
- User-configurable temperature and time settings
- Fault detection and buzzer alerts

---




---

## Tools Used

- KiCad
- Arduino IDE
- Oscilloscope
- Multimeter

---

## Results

- Stable temperature regulation at **65 °C**
- Temperature deviation within **±0.5 °C**
- Heater reaches operating temperature in approximately **180 seconds**
- Successful migration from breadboard prototype to custom PCB

---

## Future Improvements

- ESP32-based controller
- Wireless monitoring
- Mobile application support
- Data logging
- Touchscreen interface
- OTA firmware updates

---

## Internship Details

**Institution:** Indian Institute of Technology Bhubaneswar

**Department:** School of Electrical and Computer Sciences

**Supervisor:** Dr. Ankit Dalal

**Intern:** Nagavolu Venkata Sai Swaroop

**Duration:** 10th May 2026 – 10th July 2026

---

## License

This project is intended for academic and research purposes.
