#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CONFIG =====
namespace Config {
    constexpr uint8_t BTN = 1;      // Pin cảm biến chạm
    constexpr uint8_t BL = 7;       // Pin đèn nền
    constexpr uint16_t TAP_WIN = 500; // Cửa sổ bắt Double Tap
    const uint8_t MPU_ADDR = 0x68;
}

typedef struct { const uint8_t* const* frames; const uint16_t* frames_size; uint16_t num_frames; uint8_t audio_idx; } VideoInfo;

// ===== NẠP VIDEOS/ẢNH =====
#include "full1.h"       // Index 0: Mochi chính
#include "chongmat1.h"   // Index 1: Shake
#include "xoadau1.h"     // Index 2: Hold
#include "videoMacIa.h"  // Index 3: Album 1
#include "videoGiaDinh.h"// Index 4: Album 2

// ===== HARDWARE =====
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _p; lgfx::Bus_SPI _b;
public:
    LGFX() {
        auto bc = _b.config(); bc.spi_host = SPI2_HOST; bc.pin_sclk = 4; bc.pin_mosi = 6; bc.pin_dc = 3; bc.freq_write = 40000000;
        _b.config(bc); _p.setBus(&_b);
        auto pc = _p.config(); pc.pin_rst = 10; pc.panel_width = 240; pc.panel_height = 240;
        pc.invert = true; pc.rgb_order = false; // Sửa màu: Đen thành Đen, Đỏ thành Đỏ
        _p.config(pc); setPanel(&_p);
    }
} tft;

DFRobotDFPlayerMini mp3;
HardwareSerial mp3S(1);

// ===== LOGIC QUẢN LÝ =====
class System {
    std::vector<VideoInfo*> v = {&full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh};
    uint8_t idx = 0, sIdx = 0; uint16_t f = 0, sF = 0; unsigned long lt = 0;
    bool isAlbum = false, isSpec = false, lastB = false;
    unsigned long lE = 0; int cnt = 0; bool sT = false, dT = false;

public:
    void init() {
        tft.init(); tft.setRotation(0); pinMode(Config::BL, OUTPUT); digitalWrite(Config::BL, HIGH);
        pinMode(Config::BTN, INPUT_PULLUP); Wire.begin(8, 9);
        mp3S.begin(9600, SERIAL_8N1, 21, 20); mp3.begin(mp3S); mp3.volume(28);
        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();
        playA();
    }

    void update() {
        // 1. Cảm biến chạm (Latching)
        bool curB = (digitalRead(Config::BTN) == LOW);
        if (curB != lastB) {
            unsigned long now = millis();
            if (now - lE > 50) { lE = now; lastB = curB; cnt++;
                if (cnt >= 2 && (now - lE < Config::TAP_WIN)) { dT = true; cnt = 0; sT = false; }
            }
        }
        if (cnt == 1 && (millis() - lE > Config::TAP_WIN)) { sT = true; cnt = 0; }

        // 2. Cảm biến Shake (MPU6050)
        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x3B); Wire.endTransmission(false);
        Wire.requestFrom(Config::MPU_ADDR, 6);
        int16_t ax = (Wire.read()<<8)|Wire.read();
        if (abs(ax/16384.0) > 1.5 && !isSpec) { // Shake detected
            sIdx = idx; sF = f; isSpec = true; idx = 1; f = 0; playA();
        }

        // 3. Xử lý Chạm
        if (dT) { // Double tap chuyển Mode
            dT = false; isAlbum = !isAlbum; isSpec = false;
            idx = isAlbum ? 3 : 0; f = 0; playA();
        }
        if (sT) { // Single tap đổi ảnh
            sT = false; if (isAlbum) idx = (idx == 3) ? 4 : 3;
            f = 0; playA();
        }

        // 4. Render
        if (millis() - lt >= 100) {
            lt = millis();
            const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v[idx]->frames[f]);
            uint16_t s = pgm_read_word(&v[idx]->frames_size[f]);
            tft.drawJpg(d, s, 0, 0); f++;
            if (f >= v[idx]->num_frames) {
                if (isSpec && idx == 1) { isSpec = false; idx = sIdx; f = sF; }
                else f = 0;
            }
        }
    }
    void playA() { uint8_t t = v[idx]->audio_idx; if (t) mp3.play(t); else mp3.stop(); }
} bot;

void setup() { bot.init(); }
void loop() { bot.update(); yield(); }