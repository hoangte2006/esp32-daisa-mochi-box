#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>
#include <TJpg_Decoder.h>

// ===== CONFIG =====
namespace Config {
    constexpr uint8_t DISPLAY_ROTATION = 0; 
    constexpr uint8_t FRAME_DELAY_MS = 100;
    
    // Cảm biến chạm chân B (Latching - Chạm là giữ)
    constexpr uint8_t BUTTON_PIN = 1;
    constexpr uint16_t TAP_WINDOW_MS = 500;  // Thời gian bắt Double Tap

    constexpr uint8_t BUZZER_PIN = 20; 
    constexpr uint8_t SDA_PIN = 8;
    constexpr uint8_t SCL_PIN = 9;
    constexpr uint8_t MPU6050_I2C_ADDR = 0x68;
    constexpr float SHAKE_THRESHOLD = 1.2;
    constexpr unsigned long SHAKE_COOLDOWN_TIME = 1000;
    constexpr unsigned long SHAKE_DETECTION_TIME = 1000;
    
    constexpr uint8_t AUDIO_VOLUME = 28; 
}

// ===== CÁC KIỂU DỮ LIỆU =====
typedef struct _VideoInfo {
    const uint8_t* const* frames;
    const uint16_t* frames_size;
    uint16_t num_frames;
    uint8_t audio_idx;
} VideoInfo;

enum class SystemLayer { MOCHI_MODE, ALBUM_MODE };
enum class PlayerMode { STOPPED, PLAYING };

// ===== KHAI BÁO VIDEOS =====
#include "videoMacIa.h"
#include "videoGiaDinh.h"
#include "full1.h"
#include "chongmat1.h"
#include "xoadau1.h"

// ===== BUZZER MANAGER =====
class BuzzerManager {
public:
    void init() {
        pinMode(Config::BUZZER_PIN, OUTPUT);
        digitalWrite(Config::BUZZER_PIN, HIGH); 
    }
    void playStartup() {
        for(int i = 0; i < 3; i++) {
            tone(Config::BUZZER_PIN, 1000 + (i*200), 100); 
            delay(150);
        }
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    void playPing() {
        tone(Config::BUZZER_PIN, 2500, 50);
        delay(60);
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    void playDizzy() {
        for(int i = 0; i < 6; i++) {
            tone(Config::BUZZER_PIN, 1500 + (i*100), 30);
            delay(40);
        }
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    static BuzzerManager& getInstance() { static BuzzerManager instance; return instance; }
};

// ===== MPU6050 SHAKE DETECTION MANAGER =====
class MPU6050Manager {
private:
    bool _initialized = false;
    unsigned long _lastReadTime = 0;
    float _accelX, _accelY, _accelZ;
    float _lastMagnitude = 1.0;
    bool _shakeDetected = false;
    int _shakeCount = 0;
    unsigned long _shakeWindowStart = 0;
    unsigned long _lastShakeTime = 0;

public:
    void init() {
        Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        if (Wire.endTransmission() == 0) {
            writeRegister(0x6B, 0x00); // Wake up
            writeRegister(0x1C, 0x00); // 2g Range
            _initialized = true;
            Serial.println("MPU6050 OK");
        }
    }

    void update() {
        if (!_initialized) return;
        unsigned long now = millis();
        if (now - _lastReadTime >= 20) {
            _lastReadTime = now;
            readAccel();
            float mag = sqrt(_accelX*_accelX + _accelY*_accelY + _accelZ*_accelZ);
            float delta = abs(mag - _lastMagnitude);
            _lastMagnitude = mag;

            if (now - _lastShakeTime < Config::SHAKE_COOLDOWN_TIME) return;

            if (delta > Config::SHAKE_THRESHOLD) {
                if (_shakeCount == 0) _shakeWindowStart = now;
                _shakeCount++;
                if (_shakeCount >= 3 && (now - _shakeWindowStart) <= Config::SHAKE_DETECTION_TIME) {
                    _shakeDetected = true;
                    _lastShakeTime = now;
                    _shakeCount = 0;
                }
            }
            if (_shakeCount > 0 && (now - _shakeWindowStart) > Config::SHAKE_DETECTION_TIME) _shakeCount = 0;
        }
    }

    bool isShakeDetected() { bool d = _shakeDetected; _shakeDetected = false; return d; }

private:
    void writeRegister(uint8_t reg, uint8_t val) {
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        Wire.write(reg); Wire.write(val); Wire.endTransmission();
    }
    void readAccel() {
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        Wire.write(0x3B); Wire.endTransmission(false);
        Wire.requestFrom(Config::MPU6050_I2C_ADDR, (uint8_t)6);
        int16_t ax = (Wire.read()<<8)|Wire.read();
        int16_t ay = (Wire.read()<<8)|Wire.read();
        int16_t az = (Wire.read()<<8)|Wire.read();
        _accelX = ax/16384.0; _accelY = ay/16384.0; _accelZ = az/16384.0;
    }

public:
    static MPU6050Manager& getInstance() { static MPU6050Manager instance; return instance; }
};