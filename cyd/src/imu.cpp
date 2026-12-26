#include "imu.h"
#include "config.h"
#include <Wire.h>

namespace {
    const uint8_t ADDR_LO = 0x68;   // AD0 to GND (GY-521 default)
    const uint8_t ADDR_HI = 0x69;   // AD0 to 3V3
    uint8_t addr = ADDR_LO;
    volatile bool ok = false;
    uint8_t who = 0;
    volatile uint32_t errors = 0;
    volatile uint32_t consecErr = 0;
    volatile uint8_t pumpHz = DEF_PUMP_HZ;


    // ±4 g full scale: 8192 LSB per g
    const float LSB_TO_MS2 = 9.80665f / 8192.0f;

    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    VibWindow shared = {};
    volatile uint32_t seq = 0;

    float buf[IMU_WINDOW][3];

    bool writeReg(uint8_t reg, uint8_t val) {
        Wire.beginTransmission(addr);
        Wire.write(reg);
        Wire.write(val);
        return Wire.endTransmission() == 0;
    }

    bool readRegs(uint8_t reg, uint8_t* out, uint8_t n) {
        Wire.beginTransmission(addr);
        Wire.write(reg);
        if(Wire.endTransmission(false) != 0) return false;
        if(Wire.requestFrom((int)addr, (int)n) != n) return false;
        for(uint8_t i = 0; i < n; i++) out[i] = Wire.read();
        return true;
    }

    bool probe(uint8_t a) {
        addr = a;
        uint8_t w = 0;
        if(!readRegs(0x75, &w, 1)) return false;   // WHO_AM_I
        who = w;
        return true;
    }

    bool configure() {
        // wake up, clock from X gyro
        if(!writeReg(0x6B, 0x01)) return false;
        delay(50);
        writeReg(0x19, 0x00);   // sample rate divider: 1 kHz / (1+0)
        writeReg(0x1A, 0x02);   // DLPF ~94 Hz: keeps 50 and 100 Hz, stops aliasing
        writeReg(0x1C, 0x08);   // accel ±4 g
        writeReg(0x1B, 0x00);   // gyro ±250 dps (unused)
        return true;
    }

    // Goertzel power at frequency f for n samples at fs
    float goertzel(const float* x, int n, float f, float fs) {
        float w = 2.0f * PI * f / fs;
        float coeff = 2.0f * cosf(w);
        float s1 = 0, s2 = 0;
        for(int i = 0; i < n; i++) {
            float s0 = x[i] + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        return s1 * s1 + s2 * s2 - coeff * s1 * s2;
    }

    void processWindow() {
        VibWindow w;
        w.ms = millis();
        float maxStd = 0;
        int maxAxis = 0;
        for(int a = 0; a < 3; a++) {
            float mean = 0;
            for(int i = 0; i < IMU_WINDOW; i++) mean += buf[i][a];
            mean /= IMU_WINDOW;
            w.gravity[a] = mean;
            float var = 0;
            for(int i = 0; i < IMU_WINDOW; i++) {
                float d = buf[i][a] - mean;
                var += d * d;
            }
            float sd = sqrtf(var / IMU_WINDOW);
            if(sd > maxStd) { maxStd = sd; maxAxis = a; }
        }
        w.level = maxStd;

        // Pump fingerprint on the axis that shakes most: power at the pump
        // frequency and its first harmonic compared with all AC power.
        float x[IMU_WINDOW];
        float total = 0;
        for(int i = 0; i < IMU_WINDOW; i++) {
            x[i] = buf[i][maxAxis] - w.gravity[maxAxis];
            total += x[i] * x[i];
        }
        float ratio = 0;
        if(total > 1e-6f) {
            float hz = pumpHz;
            // Goertzel power P relates to the sum of squares as P ~ n/2 * sum
            // for a pure tone, so scale by 2/n.
            float p = goertzel(x, IMU_WINDOW, hz, IMU_SAMPLE_HZ) +
                      goertzel(x, IMU_WINDOW, hz * 2, IMU_SAMPLE_HZ);
            ratio = (2.0f / IMU_WINDOW) * p / total;
            if(ratio > 1) ratio = 1;
        }
        w.pumpRatio = ratio;

        portENTER_CRITICAL(&mux);
        shared = w;
        seq++;
        portEXIT_CRITICAL(&mux);
    }

    int nBuf = 0;

    void addSample(const int16_t v[3]) {
        for(int a = 0; a < 3; a++) buf[nBuf][a] = v[a] * LSB_TO_MS2;
        nBuf++;
        if(nBuf >= IMU_WINDOW) {
            processWindow();
            nBuf = 0;
        }
    }

    volatile uint32_t resets = 0;
    volatile bool frozen = false;

    // Health check, once a second. After a brief power dip the MPU6050 comes
    // back in sleep mode with default settings: reads still succeed but the
    // numbers stop changing. Catch that and set it up again.
    void healthCheck(const int16_t v[3]) {
        static int16_t prev[3] = {0, 0, 0};
        static uint16_t same = 0;
        static uint16_t n = 0;
        bool unchanged = v[0] == prev[0] && v[1] == prev[1] && v[2] == prev[2];
        memcpy(prev, v, sizeof(prev));
        same = unchanged ? same + 1 : 0;
        frozen = same > 250;                      // 0.5 s of identical samples
        if(++n < IMU_SAMPLE_HZ) return;
        n = 0;
        uint8_t pwr = 0, acc = 0;
        bool asleepOrReset = readRegs(0x6B, &pwr, 1) && readRegs(0x1C, &acc, 1) &&
                             ((pwr & 0x40) || acc != 0x08);
        if(asleepOrReset || frozen) {
            if(probe(addr == ADDR_HI ? ADDR_HI : ADDR_LO) || probe(ADDR_LO) || probe(ADDR_HI)) {
                configure();
                resets++;
                same = 0;
            }
        }
    }

    // GY-521: poll the MPU6050 at IMU_SAMPLE_HZ
    void taskI2c(void*) {
        const TickType_t period = pdMS_TO_TICKS(1000 / IMU_SAMPLE_HZ) > 0
            ? pdMS_TO_TICKS(1000 / IMU_SAMPLE_HZ) : 1;
        TickType_t last = xTaskGetTickCount();
        uint8_t raw[6];
        for(;;) {
            // No sensor (never found, or 50 failed reads in a row = unplugged):
            // look for it once a second instead of 500 times, so the I2C driver
            // doesn't flood the USB log. Full rate again as soon as it answers.
            if(!ok || consecErr >= 50) {
                bool found = false;
                const uint8_t addrs[2] = {ADDR_LO, ADDR_HI};
                for(uint8_t a : addrs) {
                    if(probe(a) && who != 0x00 && who != 0xFF) { found = true; break; }
                }
                if(found && configure()) {
                    ok = true;
                    consecErr = 0;
                    resets++;
                    last = xTaskGetTickCount();
                    continue;
                }
                ok = false;
                vTaskDelay(pdMS_TO_TICKS(1000));
                last = xTaskGetTickCount();
                continue;
            }
            if(readRegs(0x3B, raw, 6)) {
                consecErr = 0;
                int16_t v[3];
                for(int a = 0; a < 3; a++) v[a] = (int16_t)((raw[a * 2] << 8) | raw[a * 2 + 1]);
                addSample(v);
                healthCheck(v);
            } else {
                errors++;
                consecErr++;
                if(consecErr % 25 == 0) {           // sensor reset/unplugged
                    if(probe(ADDR_LO) || probe(ADDR_HI)) configure();
                }
            }
            vTaskDelayUntil(&last, period);
        }
    }

}

namespace Imu {

bool begin() {
    Wire.begin(PIN_CN1_IO27, PIN_CN1_IO22, 400000);
    ok = (probe(ADDR_LO) && who != 0x00 && who != 0xFF) || (probe(ADDR_HI) && who != 0x00 && who != 0xFF);
    if(ok) ok = configure();
    // Run the sampler even without a sensor: it keeps retrying, so a sensor
    // plugged in later (or a loose wire) recovers on its own.
    xTaskCreatePinnedToCore(taskI2c, "imu", 4096, nullptr, 3, nullptr, 0);
    return ok;
}

bool present() { return ok && consecErr < 50 && !frozen; }
uint32_t resetCount() { return resets; }
uint8_t whoAmI() { return who; }

bool latest(VibWindow& out, uint32_t& lastSeq) {
    portENTER_CRITICAL(&mux);
    uint32_t s = seq;
    out = shared;
    portEXIT_CRITICAL(&mux);
    if(s == lastSeq) return false;
    lastSeq = s;
    return true;
}

VibWindow peek() {
    portENTER_CRITICAL(&mux);
    VibWindow w = shared;
    portEXIT_CRITICAL(&mux);
    return w;
}

void setPumpHz(uint8_t hz) { pumpHz = hz; }
uint32_t errorCount() { return errors; }

}
