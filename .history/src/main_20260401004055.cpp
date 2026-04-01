#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CẤU HÌNH PHẦN CỨNG =====
namespace Config {
    constexpr uint8_t BTN = 1;      // Pin cảm biến chạm [cite: 2]
    constexpr uint8_t BL = 7;       // Pin đèn nền [cite: 58]
    constexpr uint16_t TAP_WINDOW = 500; // Cửa sổ bắt Double Tap
    const uint8_t MPU_ADDR = 0x68;  // Địa chỉ MPU6050 [cite: 4]
}

typedef struct { const uint8_t* const* frames; const uint16_t* frames_size; uint16_t num_frames; uint8_t audio_idx; } VideoInfo;

// ===== NẠP DỮ LIỆU (Đảm bảo các file này nằm cùng thư mục) =====
#include "full1.h"       // Index 0: Video Mochi chính [cite: 99]
#include "chongmat1.h"   // Index 1: Hiệu ứng lắc [cite: 125]
#include "xoadau1.h"     // Index 2: Hiệu ứng giữ [cite: 129]
#include "videoMacIa.h"  // Index 3: Ảnh Album 1
#include "videoGiaDinh.h"// Index 4: Ảnh Album 2

// ===== CẤU HÌNH MÀN HÌNH (SỬA LỖI MÀU) =====
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _p; lgfx::Bus_SPI _b;
public:
    LGFX() {
        auto bc = _b.config(); bc.spi_host = SPI2_HOST; bc.pin_sclk = 4; bc.pin_mosi = 6; bc.pin_dc = 3; bc.freq_write = 40000000;
        _b.config(bc); _p.setBus(&_b);
        auto pc = _p.config(); pc.pin_rst = 10; pc.panel_width = 240; pc.panel_height = 240;
        // Sửa màu: Đen thành Đen tuyền, Đỏ thành Đỏ rực
        pc.invert = true; [cite: 57]
        pc.rgb_order = false; [cite: 57]
        _p.config(pc); setPanel(&_p);
    }
} tft;

DFRobotDFPlayerMini mp3;
HardwareSerial mp3S(1);

// ===== HỆ THỐNG QUẢN LÝ TẬP TRUNG =====
class BotController {
    std::vector<VideoInfo*> v = {&full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh};
    uint8_t idx = 0, sIdx = 0; uint16_t f = 0, sF = 0; unsigned long lt = 0;
    bool isAlbum = false, isSpec = false, lastB = false;
    unsigned long lE = 0; int cnt = 0; bool sT = false, dT = false;

public:
    void init() {
        tft.init(); tft.setRotation(0); [cite: 58]
        pinMode(Config::BL, OUTPUT); digitalWrite(Config::BL, HIGH);
        pinMode(Config::BTN, INPUT_PULLUP); [cite: 77]
        Wire.begin(8, 9); // Khởi tạo I2C cho MPU6050 [cite: 16]
        mp3S.begin(9600, SERIAL_8N1, 21, 20); [cite: 64]
        if (mp3.begin(mp3S)) mp3.volume(28); [cite: 66]
        
        // Wake up MPU6050
        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();
        playA();
    }

    void update() {
        // 1. Xử lý chạm (Dành cho cảm biến Latching chân B) [cite: 155]
        bool curB = (digitalRead(Config::BTN) == LOW);
        if (curB != lastB) {
            unsigned long now = millis();
            if (now - lE > 50) { // Chống nhiễu
                lE = now; lastB = curB; cnt++;
                if (cnt >= 2 && (now - lE < Config::TAP_WINDOW)) { dT = true; cnt = 0; sT = false; }
            }
        }
        if (cnt == 1 && (millis() - lE > Config::TAP_WINDOW)) { sT = true; cnt = 0; }

        // 2. Shake Detection (Ưu tiên cao nhất) [cite: 108]
        Wire.beginTransmission(Config::MPU_ADDR); Wire.write(0x3B); Wire.endTransmission(false);
        Wire.requestFrom(Config::MPU_ADDR, 2);
        int16_t ax = (Wire.read()<<8)|Wire.read();
        if (abs(ax/16384.0) > 1.5 && !isSpec) { // Nếu lắc mạnh
            sIdx = idx; sF = f; isSpec = true; idx = 1; f = 0; playA(); [cite: 126]
        }

        // 3. Xử lý Chuyển Chế Độ
        if (dT) { // Chạm 2 lần: Đổi lớp Mochi <-> Album [cite: 136]
            dT = false; isAlbum = !isAlbum; isSpec = false;
            idx = isAlbum ? 3 : 0; f = 0; playA();
            Serial.println(isAlbum ? "Chế độ Album" : "Chế độ Mochi");
        }
        if (sT) { // Chạm 1 lần: Đổi ảnh trong Album
            sT = false; 
            if (isAlbum) idx = (idx == 3) ? 4 : 3; 
            f = 0; playA();
        }

        // 4. Vẽ màn hình (Render) [cite: 111]
        if (millis() - lt >= 100) {
            lt = millis();
            const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v[idx]->frames[f]);
            uint16_t s = pgm_read_word(&v[idx]->frames_size[f]);
            tft.drawJpg(d, s, 0, 0); f++;
            if (f >= v[idx]->num_frames) {
                if (isSpec && idx == 1) { // Lắc xong thì quay lại ảnh cũ [cite: 114]
                    isSpec = false; idx = sIdx; f = sF; 
                } else f = 0;
            }
        }
    }
    void playA() { uint8_t t = v[idx]->audio_idx; if (t) mp3.play(t); else mp3.stop(); }
} bot;

void setup() { bot.init(); }
void loop() { bot.update(); yield(); }