# Intelligent Battery Management System (BMS) with Edge AI

![BMS Intelligent System](bms%20img.jpg)

**Full build guide:** wiring, parts list, firmware notes and bench photos are in the [complete Intelligent Battery Management System (BMS) with Edge AI guide on SMB Robotics](https://smbrobotic.com/robotics-build-guides/edge-ai-battery-management-prototype/).

An advanced, AI-driven Battery Management System (BMS) built on the ESP32 platform. This system doesn't just monitor your battery; it utilizes a trained **TensorFlow Lite (TinyML)** model directly on the microcontroller to predict crucial battery parameters in real-time:
- **SOC (State of Charge):** Highly accurate dynamic battery percentage using adaptive Coulomb Counting merged with AI.
- **SOH (State of Health):** Tracks battery degradation and internal resistance changes over time.
- **RUL (Remaining Useful Life):** Estimates exactly how many charge cycles the battery pack has left before it needs replacement.

It features real-time cloud monitoring via **Firebase**, offline datalogging via **MicroSD**, intelligent thermal management, and robust hardware fault protections (Over/Under-voltage & Over-temperature).

---

## 🌟 Key Features
- **Edge AI Analytics:** Runs a neural network locally (No constant internet required for predictions).
- **Advanced Coulomb Counting:** Adapts filter speeds automatically for sudden load changes.
- **IoT & Cloud Sync:** Live telemetry to Firebase Realtime Database.
- **Local SD Datalogging:** Saves organized, state-specific CSV files (`CHARGE`, `DISCHARGE`, `IDLE`).
- **Thermal Management:** Auto-triggers a cooling fan when temperatures exceed 32°C.
- **Hardware Protections:** Immediately cuts off charge/discharge relays if faults are detected.

---

## 🛠️ Step-by-Step Assembly Guide

Building this BMS requires careful attention to sensor calibration and ground separation to prevent noisy readings from throwing off the AI model.

### Step 1: Base Setup & Power Distribution
1. Ensure your ESP32 has a stable **5V power supply**. Avoid powering sensors from the ESP32's internal 3V3 regulator if possible; use a dedicated step-down converter.
2. Establish a **Common Ground (GND)** for all sensors, the battery negative, and the ESP32.

### Step 2: Sensor Wiring (The Brains)
1. **Voltage Dividers:** Connect the 3S battery cells.
   - Cell 1 (4.2V) to a voltage divider → `GPIO32`
   - Cell 2 (8.4V) to a voltage divider → `GPIO33`
   - Cell 3 (12.6V) to a voltage divider → `GPIO35`
2. **Current Sensor (30A):** Place the current sensor in series with the main battery line. Connect its Analog Out to `GPIO34`.
3. **Temperature Sensors (DS18B20):** Tape the 3 thermal probes to different cells on your battery pack. Wire their Data pin to `GPIO4` and add a **4.7kΩ pull-up resistor** between the Data and 3.3V line.

### Step 3: Peripherals (Data Logging & Display)
1. **LCD Display (20x4 I2C):** Connect SDA to `GPIO21` and SCL to `GPIO22`.
2. **RTC Module (DS3231):** Connect to the exact same I2C lines (`GPIO21` & `GPIO22`) to provide accurate timestamps for the SD Card and Firebase.
3. **MicroSD Card Module:** Use the ESP32's default VSPI pins:
   - MOSI → `GPIO23`
   - MISO → `GPIO19`
   - SCK → `GPIO18`
   - CS → `GPIO5`

### Step 4: Actuators & Relays (Power Control)
1. Connect the **Charge Relay** to `GPIO26`.
2. Connect the **Discharge/Load Relay** to `GPIO25`.
3. Connect the **Cooling Fan Relay** to `GPIO14`.
*(Note: These are programmed as Active LOW, meaning they are normally closed/operating when LOW, and trigger HIGH to cut off power in case of a fault).*

### Step 5: Software Flashing & Calibration
1. Flash the ESP32 with the provided PlatformIO code. Ensure `best_battery_model.tflite` is compiled into `model.h`.
2. **Crucial Calibration Step:** When turning the system on for the very first time, make sure **NO LOAD** and **NO CHARGER** are connected.
3. Open the Serial Monitor and type `CAL` to run the zero-point current calibration. This prevents the Coulomb counter from drifting while idle.

---

## 📐 Hardware Architecture Flowcharts

To ensure clean signal processing, refer to the wiring zones below.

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

[Project overview, pin assignments and setup notes](docs/project-overview.md)

## Built by SMB Robotics

This project was built and tested by [SMB Robotics](https://smbrobotic.com/), an engineering team in Pakistan. Browse more open builds in our [ESP32 project ideas we have actually built](https://smbrobotic.com/esp32-project-ideas/). Need a custom version? See our [custom robotics services](https://smbrobotic.com/custom-robotics-services/) and [custom PCB design services](https://smbrobotic.com/custom-pcb-design-services/).
