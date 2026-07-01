# Intelligent Battery Management System (BMS) with Edge AI

An advanced, AI-driven Battery Management System (BMS) built on the ESP32 platform. This system utilizes a trained TensorFlow Lite (TinyML) model to predict the State of Charge (SOC), State of Health (SOH), and Remaining Useful Life (RUL) of a 3S Li-ion battery pack. It features real-time cloud monitoring (Firebase), local SD card logging, thermal management, and robust fault protection.

## Features
- **Edge AI Analytics:** On-device TensorFlow Lite model for accurate battery state prediction.
- **Advanced Coulomb Counting:** Dynamic tracking combined with AI for high-accuracy SOC.
- **IoT & Cloud:** Real-time synchronization with Firebase Realtime Database.
- **Local Datalogging:** Saves state-specific CSV files (CHARGE, DISCHARGE, IDLE) to a MicroSD card.
- **Thermal Management:** Auto-trigger cooling fan via relays if temperature exceeds safe limits.
- **Smart Protections:** Over-voltage, under-voltage, and over-temperature cutoffs.

---

## Hardware Architecture & Wiring

To ensure clean signal processing and avoid electrical noise, follow the wiring architecture below carefully. 

### Zone 1 — Sensing & Inputs (Battery → ESP32)

```mermaid
flowchart LR
    BAT["3S Li-ion<br/>Battery Pack"]
    
    VS1["Voltage Sensor 1"]
    VS2["Voltage Sensor 2"]
    VS3["Voltage Sensor 3"]
    CS["Current Sensor<br/>(30A Analog)"]
    TEMP["DS18B20<br/>Temp Sensors (x3)"]
    
    ESP["ESP32<br/>DevKit V1"]

    BAT -->|"Cell 1 (4.2V)"| VS1
    BAT -->|"Cell 2 (8.4V)"| VS2
    BAT -->|"Cell 3 (12.6V)"| VS3
    BAT -->|"Main Power Line"| CS

    VS1 -->|"Analog Out → GPIO32"| ESP
    VS2 -->|"Analog Out → GPIO33"| ESP
    VS3 -->|"Analog Out → GPIO35"| ESP
    CS -->|"Analog Out → GPIO34"| ESP
    
    TEMP -->|"OneWire Data → GPIO4"| ESP
    TEMP -.->|"4.7kΩ Pull-up"| TEMP

    linkStyle 0 stroke:#00cc66,stroke-width:2px
    linkStyle 1 stroke:#ff8800,stroke-width:2px
    linkStyle 2 stroke:#e60000,stroke-width:2px
    linkStyle 3 stroke:#e60000,stroke-width:3px
    linkStyle 4 stroke:#00cc66,stroke-width:2px
    linkStyle 5 stroke:#ff8800,stroke-width:2px
    linkStyle 6 stroke:#e60000,stroke-width:2px
    linkStyle 7 stroke:#2196F3,stroke-width:2px
    linkStyle 8 stroke:#aa44ff,stroke-width:2px
    linkStyle 9 stroke:#555555,stroke-width:2px,stroke-dasharray: 5 5
```

### Zone 2 — Peripherals & Logging (ESP32 → Modules)

```mermaid
flowchart LR
    ESP["ESP32<br/>DevKit V1"]
    
    RTC["DS3231 RTC<br/>(I2C)"]
    LCD["20x4 LCD<br/>(I2C)"]
    SD["MicroSD Module<br/>(SPI)"]
    WIFI(("Wi-Fi /<br/>Firebase"))

    ESP -->|"GPIO22 (SCL)"| RTC
    ESP -->|"GPIO21 (SDA)"| RTC
    ESP -->|"GPIO22 (SCL)"| LCD
    ESP -->|"GPIO21 (SDA)"| LCD

    ESP -->|"GPIO18 (SCK)"| SD
    ESP -->|"GPIO19 (MISO)"| SD
    ESP -->|"GPIO23 (MOSI)"| SD
    ESP -->|"GPIO5 (CS)"| SD

    ESP -.->|"Wireless Auth"| WIFI

    linkStyle 0 stroke:#ff6600,stroke-width:2px
    linkStyle 1 stroke:#00a000,stroke-width:2px
    linkStyle 2 stroke:#ff6600,stroke-width:2px
    linkStyle 3 stroke:#00a000,stroke-width:2px
    linkStyle 4 stroke:#8000ff,stroke-width:2px
    linkStyle 5 stroke:#e60000,stroke-width:2px
    linkStyle 6 stroke:#2196F3,stroke-width:2px
    linkStyle 7 stroke:#555555,stroke-width:2px
    linkStyle 8 stroke:#00cc66,stroke-width:3px,stroke-dasharray: 5 5
```

### Zone 3 — Power Control & Relays (ESP32 → Actuators)

```mermaid
flowchart LR
    ESP["ESP32<br/>DevKit V1"]
    
    R_CHG["Charge Relay<br/>(Active LOW)"]
    R_DIS["Discharge Relay<br/>(Active LOW)"]
    R_FAN["Cooling Fan Relay<br/>(Active LOW)"]

    CHG["Charger Input"]
    LOAD["System Load"]
    FAN["12V Cooling Fan"]

    ESP -->|"GPIO26 → IN"| R_CHG
    ESP -->|"GPIO25 → IN"| R_DIS
    ESP -->|"GPIO14 → IN"| R_FAN

    R_CHG -->|"NO/COM"| CHG
    R_DIS -->|"NO/COM"| LOAD
    R_FAN -->|"NO/COM"| FAN

    linkStyle 0 stroke:#2196F3,stroke-width:2px
    linkStyle 1 stroke:#aa44ff,stroke-width:2px
    linkStyle 2 stroke:#00cc66,stroke-width:2px
    linkStyle 3 stroke:#e60000,stroke-width:3px
    linkStyle 4 stroke:#e60000,stroke-width:3px
    linkStyle 5 stroke:#e60000,stroke-width:3px
```

---

## Software & Dependencies

The project relies on the following major libraries:
- `OneWire` & `DallasTemperature` (Thermal monitoring)
- `RTClib` (Timestamps for data logging)
- `LiquidCrystal_I2C` (User Interface)
- `SD` (CSV Logging)
- `FirebaseESP32` (Cloud sync)
- `EloquentTinyML` (Edge AI Inference)

*Be sure to place `best_battery_model.tflite` inside your project directory to build the `model.h` tensor arena.*
