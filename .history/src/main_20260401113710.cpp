#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CONFIG =====
namespace Config {
    constexpr uint8_t BTN_PIN = 1;
    constexpr uint8_t BUZZER_PIN = 20; // Còi xung chân 20
    constexpr uint8_t LCD_BL = 7;
    constexpr uint16_t DOUBLE_TAP_MS = 500; // Thời gian bắt đúp 2 lần
    const uint8_t MPU_ADDR = 0x68;
}

typedef struct { const uint8_t* const* frames; const uint16_t* frames_size; uint16_t num_frames; uint8_t audio_idx; } VideoInfo;

// ===== NẠP DỮ LIỆU =====
#include "full1.h"         // 0: Mochi
#include "chongmat1.h"     // 1: Dizzy
#include "xoadau1.h"       // 2: Hold
#include "videoMacIa.h"    // 3: Album Start
#include "videoGiaDinh.h"  // 4
#include "AnhMeoDauDau.h"   // 5
#include "Anh2ChiEm.h"      // 6
#include "Anh2Meo.h"        // 7
#include "Anh3MeCon.h"      // 8
#include "AnhChaMe.h"       // 9
#include "AnhChiChi.h"      // 10

// ===== HIỂN THỊ (FIX MÀU) =====
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _p; lgfx::Bus_SPI _b;
public:
    LGFX() {
        auto bc = _b.config(); bc.spi_host = SPI2_HOST; bc.pin_sclk = 4; bc.pin_mosi = 6; bc.pin_dc = 3; bc.freq_write = 40000000;
        _b.config(bc); _p.setBus(&_b);
        auto pc = _p.config(); pc.pin_rst = 10; pc.panel_width = 240; pc.panel_height = 240;
        pc.invert = true; 
        pc.rgb_order = true; // FIX: Đổi false thành true để Đỏ ra đúng Đỏ
        _p.config(pc); setPanel(&_p);
    }
} tft;

DFRobotDFPlayerMini mp3;
HardwareSerial mp3S(1);

// ===== QUẢN LÝ HỆ THỐNG =====
class BotManager {
    std::vector<VideoInfo*> v = { &full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi };
    uint8_t idx = 0, savedIdx = 0;
    uint16_t f = 0;
    unsigned long lt = 0;
    bool isAlbum = false, isSpec = false;
    
    // Logic Touch Sensor Latching
    bool lastState = HIGH;
    unsigned long lastToggleTime = 0;
    int tapCount = 0;

public:
    void beep(uint16_t freq, uint16_t dur) { tone(Config::BUZZER_PIN, freq, dur); }

    void startupMelody() {
        beep(1000, 100); delay(150);
        beep(1200, 100); delay(150);
        beep(1500, 200);
    }

    void init() {
        pinMode(Config::LCD_BL, OUTPUT); digitalWrite(Config::LCD_BL, HIGH);
        tft.init(); tft.setRotation(0);
        pinMode(Config::BTN_PIN, INPUT_PULLUP);
        lastState = digitalRead(Config::BTN_PIN);
        
        Wire.begin(8, 9);
        mp3S.begin(9600, SERIAL_8N1, 21, 20);
        if (mp3.begin(mp3S)) mp3.volume(28);

        // Wake MPU6050
        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();

        startupMelody(); // Tiếng vui khi mở máy
        playA();
    }

    void handleInput() {
        bool currentState = digitalRead(Config::BTN_PIN);
        unsigned long now = millis();

        // Phát hiện thay đổi trạng thái (Latching toggle)
        if (currentState != lastState) {
            if (now - lastToggleTime > 50) { // Debounce
                tapCount++;
                lastToggleTime = now;
                lastState = currentState;
                beep(2000, 50); // Tiếng bíp nhỏ khi chạm
            }
        }

        // Xử lý Tap logic (Đợi xem có đúp hay không)
        if (tapCount > 0 && (now - lastToggleTime > Config::DOUBLE_TAP_MS)) {
            if (tapCount >= 2) { // DOUBLE TAP: Chuyển Mode
                isAlbum = !isAlbum;
                isSpec = false;
                idx = isAlbum ? 3 : 0;
                f = 0; playA();
                beep(800, 200); // Tiếng báo chuyển chế độ
            } else { // SINGLE TAP: Chuyển ảnh hoặc chuyển mặt
                if (isAlbum) {
                    idx++; if (idx > 10) idx = 3;
                } else {
                    idx = 0; // Luôn về Mochi nếu không ở Album (hoặc ní có thể thêm mặt mochi khác)
                }
                f = 0; playA();
            }
            tapCount = 0;
        }
    }

    void handleShake() {
        static unsigned long lastMPU = 0;
        if (millis() - lastMPU < 100) return;
        lastMPU = millis();

        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x3B);
        if (Wire.endTransmission(false) == 0) {
            Wire.requestFrom(Config::MPU_ADDR, (uint8_t)2);
            int16_t ax = (Wire.read() << 8) | Wire.read();
            if (abs(ax / 16384.0) > 1.5 && !isSpec) { // Shake detected
                savedIdx = idx;
                isSpec = true;
                idx = 1; f = 0; // Chuyển sang video chongmat1
                playA(); // Sẽ phát âm thanh kèm theo nếu audio_idx của chongmat1 đã set
                beep(400, 500); // Thêm tiếng bíp trầm miêu tả sự chóng mặt
            }
        }
    }

    void update() {
        handleInput();
        handleShake();

        if (millis() - lt >= 100) {
            lt = millis();
            const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v[idx]->frames[f]);
            uint16_t s = pgm_read_word(&v[idx]->frames_size[f]);
            tft.drawJpg(d, s, 0, 0);
            f++;
            if (f >= v[idx]->num_frames) {
                if (isSpec && idx == 1) { // Hết video chóng mặt thì quay lại
                    isSpec = false; idx = savedIdx; f = 0;
                } else f = 0;
            }
        }
    }

    void playA() {
        uint8_t t = v[idx]->audio_idx;
        if (t != 0) mp3.play(t); else mp3.stop();
    }
} bot;

void setup() { Serial.begin(115200); bot.init(); }
void loop() { bot.update(); yield(); }