// E61 shot timer: RP2040 vibration sensor node for the CYD.
// Board: Waveshare RP2040-LCD-1.28. Its screen is not used (backlight off);
// only the onboard QMI8658 accelerometer.
//
// Samples the accelerometer 500 times a second and sends every sample to the
// CYD over UART (TX = GP0, H1 pin 2) at 115200 baud, 10-byte frames:
//   0xA5 0x5A seq ax_lo ax_hi ay_lo ay_hi az_lo az_hi xor(seq..az_hi)
// ax/ay/az: signed 16 bit, +-4 g full scale = 8192 per g (same as the MPU6050
// so the CYD runs the very same window maths, threshold and 50 Hz filter).
// 500 samples/s is needed for the 50 Hz pump filter: at 50 samples/s the
// pump's own 50/100 Hz shaking would be invisible.
//
// USB serial (115200): prints a status line every 2 s. Type "vib" to toggle a
// live vibration readout. UNTESTED ON HARDWARE.
#include <Arduino.h>
#include <Wire.h>

namespace {
    const uint8_t NODE_SDA = 6, NODE_SCL = 7;   // QMI8658 on I2C1
    const uint8_t NODE_LCD_BL = 25;            // screen backlight (kept off)
    const uint8_t NODE_TX = 0, NODE_RX = 1;     // UART0 on header H1 pins 2 and 4
    const uint32_t BAUD = 115200;
    const uint32_t PERIOD_US = 2000;          // 500 Hz

    uint8_t addr = 0x6B;
    bool imuOk = false;
    uint32_t sent = 0, readErrors = 0;
    uint8_t seq = 0;
    bool monitor = false;

    bool writeReg(uint8_t reg, uint8_t val) {
        Wire1.beginTransmission(addr);
        Wire1.write(reg);
        Wire1.write(val);
        return Wire1.endTransmission() == 0;
    }

    bool readRegs(uint8_t reg, uint8_t* out, uint8_t n) {
        Wire1.beginTransmission(addr);
        Wire1.write(reg);
        if(Wire1.endTransmission(false) != 0) return false;
        if(Wire1.requestFrom(addr, n) != n) return false;
        for(uint8_t i = 0; i < n; i++) out[i] = Wire1.read();
        return true;
    }

    bool probe(uint8_t a) {
        addr = a;
        uint8_t who = 0;
        return readRegs(0x00, &who, 1) && who == 0x05;   // QMI8658 WHO_AM_I
    }

    bool imuInit() {
        if(!probe(0x6B) && !probe(0x6A)) return false;
        writeReg(0x60, 0xB0);      // soft reset
        delay(20);
        writeReg(0x02, 0x40);      // CTRL1: register auto-increment, little endian
        writeReg(0x03, 0x13);      // CTRL2: accel +-4 g, ODR 1000 Hz
        writeReg(0x06, 0x00);      // CTRL5: no extra low-pass (keeps 50/100 Hz)
        writeReg(0x08, 0x01);      // CTRL7: accelerometer on, gyro off
        delay(20);
        return true;
    }

    void sendFrame(const int16_t v[3]) {
        uint8_t f[10];
        f[0] = 0xA5; f[1] = 0x5A; f[2] = seq++;
        for(int a = 0; a < 3; a++) {
            f[3 + a * 2] = v[a] & 0xFF;
            f[4 + a * 2] = (v[a] >> 8) & 0xFF;
        }
        uint8_t x = 0;
        for(int i = 2; i < 9; i++) x ^= f[i];
        f[9] = x;
        Serial1.write(f, sizeof(f));
        sent++;
    }

    // live readout: largest per-axis standard deviation over 100 ms, m/s^2
    float acc[3], acc2[3];
    int nWin = 0;
    void monitorSample(const int16_t v[3]) {
        for(int a = 0; a < 3; a++) {
            float g = v[a] * (9.80665f / 8192.0f);
            acc[a] += g; acc2[a] += g * g;
        }
        if(++nWin < 50) return;
        float m = 0;
        for(int a = 0; a < 3; a++) {
            float mean = acc[a] / nWin;
            float var = acc2[a] / nWin - mean * mean;
            float sd = var > 0 ? sqrtf(var) : 0;
            if(sd > m) m = sd;
            acc[a] = acc2[a] = 0;
        }
        nWin = 0;
        if(monitor) Serial.printf("vib %.3f\r\n", m);
    }
}

void setup() {
    pinMode(NODE_LCD_BL, OUTPUT);
    digitalWrite(NODE_LCD_BL, LOW);
    Serial.begin(115200);
    Serial1.setTX(NODE_TX);
    Serial1.setRX(NODE_RX);
    Serial1.begin(BAUD);
    Wire1.setSDA(NODE_SDA);
    Wire1.setSCL(NODE_SCL);
    Wire1.begin();
    Wire1.setClock(400000);
    imuOk = imuInit();
}

void loop() {
    static uint32_t next = micros();
    static uint32_t lastStatus = 0, lastRetry = 0;
    uint32_t now = micros();

    if(!imuOk) {
        if(millis() - lastRetry > 1000) { lastRetry = millis(); imuOk = imuInit(); }
    } else if((int32_t)(now - next) >= 0) {
        next += PERIOD_US;
        if((int32_t)(now - next) > 20000) next = now + PERIOD_US;   // fell far behind
        uint8_t raw[6];
        if(readRegs(0x35, raw, 6)) {
            int16_t v[3];
            for(int a = 0; a < 3; a++) v[a] = (int16_t)(raw[a * 2] | (raw[a * 2 + 1] << 8));
            sendFrame(v);
            monitorSample(v);
        } else {
            readErrors++;
            if(readErrors % 500 == 0) imuOk = imuInit();
        }
    }

    if(millis() - lastStatus > 2000) {
        lastStatus = millis();
        if(!monitor) {
            Serial.printf("sensor node: IMU %s, %lu frames sent, %lu read errors\r\n",
                imuOk ? "OK" : "NOT FOUND", (unsigned long)sent, (unsigned long)readErrors);
        }
    }
    while(Serial.available()) {
        char c = Serial.read();
        if(c == 'v') monitor = !monitor;
    }
}
