# Edge AI Battery Management Prototype

ESP32 battery monitoring prototype that combines voltage, current and temperature sensing with on-device TensorFlow Lite inference.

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
