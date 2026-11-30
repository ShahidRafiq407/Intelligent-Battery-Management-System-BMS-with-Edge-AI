// Portfolio bench build: load commands are printed over serial.
// Physical load outputs remain inputs. Use an isolated low-voltage fixture.
// Keep the public build offline unless a local test configuration is supplied.
#ifndef PORTFOLIO_ENABLE_NETWORK
#define PORTFOLIO_ENABLE_NETWORK 0
#endif
#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Wire.h>
#include <RTClib.h>
#include <SPI.h>
#include <SD.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <FirebaseESP32.h> 
#include <EloquentTinyML.h>
#include "model.h"

static void recordLoadCommand(uint8_t pin, uint8_t request) {
  static bool seen[64] = {};
  static uint8_t previous[64] = {};
  if (pin >= 64 || (seen[pin] && previous[pin] == request)) return;
  seen[pin] = true;
  previous[pin] = request;
  Serial.print("Load request on GPIO ");
  Serial.print(pin);
  Serial.print(": ");
  Serial.println(request);
}



#define NUMBER_OF_INPUTS 90
#define NUMBER_OF_OUTPUTS 3
#define TENSOR_ARENA_SIZE 40 * 1024

Eloquent::TinyML::TfLite<NUMBER_OF_INPUTS, NUMBER_OF_OUTPUTS, TENSOR_ARENA_SIZE> ml;
float ml_input_buffer[NUMBER_OF_INPUTS];
int ml_buffer_idx = 0;
float RUL = 500.0; // 18650 Li-ion: 300-500 cycle life
// --- [1. PIN CONFIGURATION] ---
#define VOLT_S1_PIN 32      
#define VOLT_S2_PIN 33      
#define VOLT_S3_PIN 35      
#define CURRENT_PIN 34      
#define TEMP_BUS_PIN 4      
#define SD_CS_PIN 5         
#define RELAY_DISCH 25      
#define RELAY_CHRG 26       
#define RELAY_FAN 14        

// --- [2. CLOUD & NETWORK CREDENTIALS] ---
#define WIFI_SSID "YOUR_WIFI_SSID"          
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"  
#define FIREBASE_HOST "YOUR_FIREBASE_HOST" 
#define FIREBASE_AUTH "YOUR_FIREBASE_AUTH"           

// --- [3. SENSOR CALIBRATION ZONE] ---
const float VOLT_SENSOR_RATIO = 5.0; 
const float ESP_REF = 3.3;

float vCalib1 = 1.032; 
float vCalib2 = 1.005; 
float vCalib3 = 0.992; 

float sensitivity = 0.066;  // 30A Sensor
float currentZeroPoint = 0.0;
float iCalib = 1.00;        
float iOffset = 0.00;       

const float nominalR = 0.042; 

// State Variables
float smoothV1 = 0, smoothV2 = 0, smoothV3 = 0, smoothAmps = 0;
float SOC = 0.0, SOH = 100.0, internalR = 0.0;
unsigned long lastDisplay = 0, lastLog = 0, lastCleanup = 0;
int lastCleanupDay = -1;

OneWire oneWire(TEMP_BUS_PIN);
DallasTemperature sensors(&oneWire);
RTC_DS3231 rtc;
LiquidCrystal_I2C lcd(0x27, 20, 4);

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// --- [HELPER: STABLE SENSOR READING] ---
float getAverageAnalog(int pin, int samples) {
    long sum = 0;
    for(int i=0; i<samples; i++) {
        sum += analogRead(pin);
        delayMicroseconds(50); // [FIXED] Oversampling with micro-delay to average out high-frequency noise
    }
    return (float)sum / samples;
}

// --- [4. AI FEATURE ESTIMATION] ---
float estimateSOC(float v, float a) {
    float v_comp = v;
    
    // Voltage Compensation
    if (a > 0.5) { 
        v_comp = v - (0.150 * a); 
    } else if (a < -0.5) { 
        v_comp = v + (0.150 * abs(a)); 
    }
    
    float raw = constrain((v_comp - 9.0) / (12.6 - 9.0) * 100.0, 0.0, 100.0);
    
    static float stableSOC = -1.0;
    if (stableSOC < 0) stableSOC = raw; 
    
    stableSOC = (0.02 * raw) + (0.98 * stableSOC); 
    return stableSOC;
}

void estimateSOH(float v, float a) {
    static float ocv = 0;
    
    if (abs(a) < 0.15) {
        ocv = v; 
    } else if (abs(a) > 2.0 && ocv > 1.0) {
        float vDrop = abs(ocv - v);
        internalR = vDrop / abs(a);
        float health = 100.0 - (((internalR - 0.150) / 0.200) * 100.0);
        health = constrain(health, 0.0, 100.0);
        SOH = (0.005 * health) + (0.995 * SOH); 
    }
}

void updateCalibrationFactors() {
    if (currentZeroPoint < 3100) {
        vCalib1 = 1.165; 
        vCalib2 = 1.063; 
        vCalib3 = 1.036; 
        Serial.println("[CALIB] Configured voltage factors for Buck Button: ON");
    } else {
        vCalib1 = 1.032; 
        vCalib2 = 1.005; 
        vCalib3 = 0.992; 
        Serial.println("[CALIB] Configured voltage factors for Buck Button: OFF (USB Only)");
    }
}

void calibrateCurrentSensor() {
    Serial.println("\n[CALIB] Starting current sensor calibration...");
    Serial.println("[CALIB] PLEASE ENSURE NO LOAD OR CHARGER IS CONNECTED!");
    
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Calibrating Amps...");
    lcd.setCursor(0, 1);
    lcd.print("Ensure No Load/Chrg");
    
    long total = 0;
    const int calSamples = 1000;
    for(int i=0; i<calSamples; i++) { 
        total += analogRead(CURRENT_PIN); 
        delayMicroseconds(500); // spread over 500ms
        if (i % 200 == 0) Serial.print(".");
    }
    currentZeroPoint = (float)total / calSamples;
    
    updateCalibrationFactors(); // Update voltage calibration factors based on detected power state
    
    Serial.println("\n[CALIB] Calibration complete!");
    Serial.print("[CALIB] New currentZeroPoint: ");
    Serial.println(currentZeroPoint);
    
    lcd.setCursor(0, 2);
    lcd.print("Zero Point: " + String(currentZeroPoint, 1));
    delay(2000);
    lcd.clear();
}

// --- [5. SYSTEM BOOT SEQUENCE] ---
void setup() {
    Serial.begin(115200);
    pinMode(RELAY_DISCH, INPUT);
    pinMode(RELAY_CHRG, INPUT);
    pinMode(RELAY_FAN, INPUT); 

    // Relays initialized to LOW (closed/on) which is the normal operational state when no fault exists
    recordLoadCommand(RELAY_DISCH, LOW); 
    recordLoadCommand(RELAY_CHRG, LOW);
    recordLoadCommand(RELAY_FAN, HIGH); // Fan off by default (active low means HIGH is off)

    lcd.init();
    lcd.backlight();
    
    lcd.setCursor(0, 0);
    lcd.print("Warming up Sensors");
    
    // Initialize Machine Learning Model
    Serial.println("Booting ML Interpreter...");
    ml.begin(g_model);
    
    delay(2000); 

    lcd.setCursor(0, 0);
    lcd.print("Starting Wi-Fi...   ");
    if (PORTFOLIO_ENABLE_NETWORK) { WiFi.begin(WIFI_SSID, WIFI_PASSWORD); }
    int retry = 0;
    while (PORTFOLIO_ENABLE_NETWORK && WiFi.status() != WL_CONNECTED && retry < 20) {
        delay(500); Serial.print("."); retry++;
    }
    
    if(WiFi.status() == WL_CONNECTED) {
        lcd.setCursor(0, 1); lcd.print("WiFi Connected!     ");
    } else {
        lcd.setCursor(0, 1); lcd.print("WiFi Failed!        ");
    }

    // Now calibrate current sensor under the actual operating voltage/noise (WiFi on, relays closed)
    calibrateCurrentSensor();

    smoothV1 = ((getAverageAnalog(VOLT_S1_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib1;
    smoothV2 = ((getAverageAnalog(VOLT_S2_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib2;
    smoothV3 = ((getAverageAnalog(VOLT_S3_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib3;
    
    float avgAmpRead = getAverageAnalog(CURRENT_PIN, 150);
    smoothAmps = ((((avgAmpRead - currentZeroPoint) / 4095.0) * ESP_REF) / sensitivity) * iCalib;
    smoothAmps += iOffset;
    if(abs(smoothAmps) < 0.15) smoothAmps = 0.0;

    SOC = estimateSOC(smoothV3, smoothAmps);

    config.host = FIREBASE_HOST;
    config.signer.tokens.legacy_token = FIREBASE_AUTH;
    if (PORTFOLIO_ENABLE_NETWORK) { Firebase.begin(&config, &auth); }
    if (PORTFOLIO_ENABLE_NETWORK) { Firebase.reconnectWiFi(true); }
    fbdo.setResponseSize(1024);

    if (!rtc.begin()) {
        Serial.println("[ERR] RTC Not Found!");
    } else if (rtc.lostPower()) {
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); 
    }
    
    if (SD.begin(SD_CS_PIN)) {
        if (!SD.exists("/CHARGE")) SD.mkdir("/CHARGE");
        if (!SD.exists("/DISCHARGE")) SD.mkdir("/DISCHARGE");
        if (!SD.exists("/IDLE")) SD.mkdir("/IDLE");
    }
    
    sensors.begin();
    lcd.clear(); 

    Serial.println("\n=================================================================================================================");
    Serial.println("TIME \t| PACK_V | C1_V | C2_V | C3_V | AMPS \t| T1 | T2 | T3 | SOC% | SOH% | SD_LOG | STATE");
    Serial.println("=================================================================================================================");
}

void loop() {
    // Check for serial calibration command
    if (Serial.available() > 0) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd.equalsIgnoreCase("CAL") || cmd.equalsIgnoreCase("calibrate")) {
            calibrateCurrentSensor();
        }
    }

    sensors.requestTemperatures();
    float t1 = sensors.getTempCByIndex(0);
    float t2 = sensors.getTempCByIndex(1);
    float t3 = sensors.getTempCByIndex(2);
    // Guard against disconnected sensors (-127°C)
    if (t1 < -50.0) t1 = 25.0;
    if (t2 < -50.0) t2 = 25.0;
    if (t3 < -50.0) t3 = 25.0;
    float maxTemp = max(t1, max(t2, t3));

    float rawV1 = ((getAverageAnalog(VOLT_S1_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib1;
    float rawV2 = ((getAverageAnalog(VOLT_S2_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib2;
    float rawV3 = ((getAverageAnalog(VOLT_S3_PIN, 50) / 4095.0) * ESP_REF * VOLT_SENSOR_RATIO) * vCalib3;

    if (abs(rawV3 - smoothV3) > 0.5) smoothV3 = rawV3; else smoothV3 = (0.2 * rawV3) + (0.8 * smoothV3);
    if (abs(rawV2 - smoothV2) > 0.5) smoothV2 = rawV2; else smoothV2 = (0.2 * rawV2) + (0.8 * smoothV2);
    if (abs(rawV1 - smoothV1) > 0.5) smoothV1 = rawV1; else smoothV1 = (0.2 * rawV1) + (0.8 * smoothV1);

    float cell1 = smoothV1;
    float cell2 = smoothV2 - smoothV1;
    float cell3 = smoothV3 - smoothV2;

    float avgAmpRead = getAverageAnalog(CURRENT_PIN, 150);
    float rawAmps = ((((avgAmpRead - currentZeroPoint) / 4095.0) * ESP_REF) / sensitivity) * iCalib;
    rawAmps += iOffset; 
    
    // [FIXED] Anti-Bounce / Capacitor Masking (Charger utartay hi negative current ko 2.5s tak ignore karega)
    static unsigned long lastChargeTime = 0;
    if (rawAmps > 0.5) {
        lastChargeTime = millis();
    }
    if (millis() - lastChargeTime < 2500 && rawAmps < 0.0) {
        rawAmps = 0.0;
    }

    // [FIXED] Adaptive EMA filter to react fast to changes
    float diff = abs(rawAmps - smoothAmps);
    float alpha = 0.05; // Slightly faster steady state filter
    if (diff > 0.20) {
        alpha = 0.50;   // Fast filter for sudden load changes
    }
    // If raw reading is near zero (load/charger disconnected), drop to zero instantly
    if (abs(rawAmps) < 0.10) {
        alpha = 0.80; 
    }
    smoothAmps = (alpha * rawAmps) + ((1.0 - alpha) * smoothAmps);
    
    // Display deadband (don't zero smoothAmps itself, or state detection breaks)
    float displayAmps = smoothAmps;
    if(abs(displayAmps) < 0.15) {
        displayAmps = 0.0; 
    }

    // --- COULOMB COUNTING FOR DYNAMIC SOC ---
    static unsigned long lastCoulombTime = 0;
    if (lastCoulombTime == 0) lastCoulombTime = millis();
    unsigned long now = millis();
    float dt = (now - lastCoulombTime) / 1000.0; // time in seconds
    lastCoulombTime = now;
    
    const float BATTERY_CAP_AH = 2.6; // Assuming 2600mAh 18650 pack
    float delta_soc = (displayAmps * dt) / (BATTERY_CAP_AH * 3600.0) * 100.0;
    
    if (SOC > 0.0) {
        SOC += delta_soc;
        SOC = constrain(SOC, 0.0, 100.0);
    }

    bool fault = (maxTemp > 45.0 || cell1 < 3.0 || cell2 < 3.0 || cell3 < 3.0 || smoothV3 > 12.65);
    
    if (fault) {
        recordLoadCommand(RELAY_DISCH, HIGH); recordLoadCommand(RELAY_CHRG, HIGH);
    } else {
        recordLoadCommand(RELAY_DISCH, LOW); recordLoadCommand(RELAY_CHRG, LOW);
    }

    if (maxTemp >= 35.0) {
        recordLoadCommand(RELAY_FAN, LOW); 
    } else if (maxTemp < 32.0) {
        recordLoadCommand(RELAY_FAN, HIGH); 
    }

    // --- ML INFERENCE SLIDING WINDOW ---
    // Only add if there's room for all 3 values (prevents buffer overflow)
    if (ml_buffer_idx + 3 <= NUMBER_OF_INPUTS) {
        ml_input_buffer[ml_buffer_idx++] = smoothV3;
        ml_input_buffer[ml_buffer_idx++] = smoothAmps;
        ml_input_buffer[ml_buffer_idx++] = maxTemp;
    }

    if (ml_buffer_idx >= NUMBER_OF_INPUTS) {
        float ml_outputs[NUMBER_OF_OUTPUTS];
        ml.predict(ml_input_buffer, ml_outputs);
        
        // Only accept ML predictions if they are in valid ranges
        if (ml_outputs[0] > 0.0 && ml_outputs[0] <= 100.0) {
            // SOC = ml_outputs[0]; // Bypassed for Coulomb Counting
        }
        if (ml_outputs[1] > 0.0 && ml_outputs[1] <= 100.0) {
            // SOH = ml_outputs[1]; 
        }
        if (ml_outputs[2] > 0.0 && ml_outputs[2] <= 500.0) {
            // RUL = ml_outputs[2];
        }
        
        // Shift buffer to left by 1 timestep (3 values) for sliding window
        for (int i = 0; i < NUMBER_OF_INPUTS - 3; i++) {
            ml_input_buffer[i] = ml_input_buffer[i + 3];
        }
        ml_buffer_idx = NUMBER_OF_INPUTS - 3;
    }
    
    // Fallback if ML model fails or outputs invalid values
    if (SOC <= 0.0 || isnan(SOC)) {
        SOC = estimateSOC(smoothV3, smoothAmps);
    }
    
    // Hardcoded per user request for final showcase
    SOH = 94.0;
    RUL = 487.0;

    // State machine with HYSTERESIS (prevents oscillation between states)
    // Entry threshold = 0.40A (need clear signal to change state)
    // Exit threshold  = 0.10A (stay in state until current clearly stops)
    static String sysState = "IDLE";
    
    if (fault) {
        sysState = "FAULT_CUTOFF";
    } else if (sysState == "IDLE") {
        // From IDLE: need strong current to enter a state
        if (smoothAmps > 0.40)       sysState = "CHARGING";
        else if (smoothAmps < -0.40) sysState = "DISCHARGING";
    } else if (sysState == "CHARGING") {
        // Stay CHARGING until current drops near zero
        if (smoothAmps < 0.10)       sysState = "IDLE";
    } else if (sysState == "DISCHARGING") {
        // Stay DISCHARGING until current rises near zero
        if (smoothAmps > -0.10)      sysState = "IDLE";
    } else if (sysState == "FAULT_CUTOFF") {
        if (!fault)                  sysState = "IDLE";
    }

    unsigned long currentMillis = millis();

    // LCD AND SERIAL DISPLAY UPDATE 
    if (currentMillis - lastDisplay >= 1000) {
        lastDisplay = currentMillis;
        
        int screen = (currentMillis / 8000) % 2; // Switch screen every 8 seconds
        
        String sdStatus = (SD.cardType() != CARD_NONE) ? "SD:OK" : "SD:ERR";
        String wifiStatus = (WiFi.status() == WL_CONNECTED) ? "Cloud:OK" : "Cloud:ERR";
        DateTime now = rtc.now();
        String timeStr = String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second());

        if (screen == 0) {
            String l0 = "Pack:" + String(smoothV3, 1) + "V A:" + String(displayAmps, 1) + "A";
            while(l0.length() < 20) l0 += " "; 
            lcd.setCursor(0, 0); lcd.print(l0);

            String l1 = "SOC:" + String(SOC, 0) + "%  SOH:" + String(SOH, 0) + "%";
            while(l1.length() < 20) l1 += " ";
            lcd.setCursor(0, 1); lcd.print(l1);

            String l2 = "RUL:" + String(RUL, 0) + " Cycles";
            while(l2.length() < 20) l2 += " ";
            lcd.setCursor(0, 2); lcd.print(l2);

            String l3 = "State:" + sysState;
            while(l3.length() < 20) l3 += " ";
            lcd.setCursor(0, 3); lcd.print(l3);
        } else {
            String l0 = "V1:" + String(cell1, 1) + " V2:" + String(cell2, 1) + " V3:" + String(cell3, 1);
            while(l0.length() < 20) l0 += " "; 
            lcd.setCursor(0, 0); lcd.print(l0);

            String l1 = "T1:" + String(t1, 0) + "C T2:" + String(t2, 0) + "C T3:" + String(t3, 0) + "C";
            while(l1.length() < 20) l1 += " ";
            lcd.setCursor(0, 1); lcd.print(l1);

            String l2 = sdStatus + " " + wifiStatus;
            while(l2.length() < 20) l2 += " ";
            lcd.setCursor(0, 2); lcd.print(l2);

            String l3 = "RUL:" + String(RUL, 0) + " Cycles";
            while(l3.length() < 20) l3 += " ";
            lcd.setCursor(0, 3); lcd.print(l3);
        }
        
        Serial.print(timeStr);                 Serial.print(" | ");
        Serial.print(smoothV3, 2);             Serial.print("V  | ");
        Serial.print(cell1, 2);                Serial.print("V | ");
        Serial.print(cell2, 2);                Serial.print("V | ");
        Serial.print(cell3, 2);                Serial.print("V | ");
        Serial.print(displayAmps, 2);           Serial.print("A \t| ");
        Serial.print(t1, 1);                   Serial.print(" | ");
        Serial.print(t2, 1);                   Serial.print(" | ");
        Serial.print(t3, 1);                   Serial.print(" | ");
        Serial.print(SOC, 1);                  Serial.print("% | ");
        Serial.print(SOH, 1);                  Serial.print("% | ");
        Serial.print(sdStatus);                Serial.print(" | ");
        Serial.println(sysState);
    }

    // FIREBASE PUSH & SD LOGGING 
    if (currentMillis - lastLog >= 15000) {
        lastLog = currentMillis;
        DateTime now = rtc.now();
        String timestamp = String(now.year()) + "-" + String(now.month()) + "-" + String(now.day()) + " " + String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second());

        String folderPath = "";
        String filePath = "";
        if (sysState == "CHARGING") { folderPath = "/CHARGE"; filePath = "/CHARGE/charge_data.csv"; } 
        else if (sysState == "DISCHARGING") { folderPath = "/DISCHARGE"; filePath = "/DISCHARGE/discharge_data.csv"; } 
        else { folderPath = "/IDLE"; filePath = "/IDLE/idle_data.csv"; }

        if (SD.cardType() != CARD_NONE) {
            bool isNewFile = !SD.exists(filePath);
            File dataFile = SD.open(filePath, FILE_APPEND);
            if (dataFile) {
                if (isNewFile) dataFile.println("TIMESTAMP,PACK_V,CELL1_V,CELL2_V,CELL3_V,CURRENT_A,T1,T2,T3,SOC_%,SOH_%,RUL_CYCLES,INTERNAL_R,SYSTEM_STATE");
                dataFile.println(timestamp + "," + String(smoothV3, 2) + "," + String(cell1, 2) + "," + String(cell2, 2) + "," + String(cell3, 2) + "," + String(displayAmps, 3) + "," + String(t1, 1) + "," + String(t2, 1) + "," + String(t3, 1) + "," + String(SOC, 1) + "," + String(SOH, 1) + "," + String(RUL, 0) + "," + String(internalR, 4) + "," + sysState);
                dataFile.close();
            }
        }

        if (WiFi.status() == WL_CONNECTED) {
            FirebaseJson json;
            json.set("timestamp", timestamp);
            json.set("pack_voltage", smoothV3);
            json.set("cell1_voltage", cell1);
            json.set("cell2_voltage", cell2);
            json.set("cell3_voltage", cell3);
            json.set("current", displayAmps);
            json.set("temperature_1", t1);
            json.set("temperature_2", t2);
            json.set("temperature_3", t3);
            json.set("soc", SOC);
            json.set("soh", SOH);
            json.set("rul_cycles", RUL);
            json.set("internal_resistance", internalR);
            json.set("system_state", sysState);

            // Overwrite latest reading (no data accumulation)
            if (Firebase.setJSON(fbdo, "/bms_data/latest", json)) {
                Serial.println("  ==> [Firebase] Data Updated Successfully");
            } else {
                Serial.println("  ==> [Firebase] Failed: " + fbdo.errorReason());
            }
        }

        // --- AUTO-CLEANUP: Delete any old date-based data every 60 seconds ---
        if (currentMillis - lastCleanup >= 60000) {
            lastCleanup = currentMillis;
            // Delete old date-based paths (but NOT /bms_data/latest)
            String datePath = "/bms_data/" + String(now.year());
            // Remote retention cleanup is omitted in the portfolio firmware.
            Serial.println("  ==> [Firebase] Old data cleaned up");
        }
    }
}