# Edge AI Battery Management Prototype

ESP32 battery monitoring prototype that combines voltage, current and temperature sensing with on-device TensorFlow Lite inference.

![Battery-management prototype showing its measurement and relay circuits](../assets/project.webp)

**Stage** · Hardware prototype

## System overview

```mermaid
flowchart TD
    A["Voltage, current and temperature"] --> B["ESP32 measurement acquisition"]
    B["ESP32 measurement acquisition"] --> C["TensorFlow Lite battery-state estimates"]
    B["ESP32 measurement acquisition"] --> D["Threshold and relay logic"]
    B["ESP32 measurement acquisition"] --> E["Readings log and local display"]
```

## Project notes

- The firmware runs a compact model for battery-state estimates and logs electrical readings.
- The same firmware handles relay cutoff and the local status display.

## Pin assignments

| Board | Signal | Pin | Notes |
| --- | --- | --- | --- |
| ESP32 Dev Module | Voltage measurement inputs 1–3 | GPIO32 / GPIO33 / GPIO35 | Three ADC channels for conditioned signals. |
| ESP32 Dev Module | Current measurement input | GPIO34 | ADC channel for a conditioned signal. |
| ESP32 Dev Module | Temperature bus | GPIO4 | OneWire sensor bus. |
| ESP32 Dev Module | SD chip select | GPIO5 | Passed explicitly to SD.begin. |
| ESP32 Dev Module | Discharge relay command | GPIO25 | Controller logic output. |
| ESP32 Dev Module | Charge relay command | GPIO26 | Controller logic output. |
| ESP32 Dev Module | Fan relay command | GPIO14 | Controller logic output. |

## Setup and verification

1. Review the three measurement channels, model inference, status display and relay-state sections.
2. Use recorded or conditioned low-voltage test inputs to observe state estimates and status output with the battery pack and load stage disconnected.
3. Compare the model input and displayed estimate against the recorded test case.

## Configuration notes

- Pin source: src/main.cpp, SHA-256 prefix 0879f9884731. LCD and SD bus defaults are omitted because this revision specifies only the LCD I2C address and SD chip-select GPIO.
