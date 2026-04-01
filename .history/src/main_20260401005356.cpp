#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CONFIG =====
namespace Config {
    constexpr uint8_t BTN = 1;      
    constexpr uint8_t BL = 7;       // Chân đèn nền 
    constexpr uint16_t TAP_WINDOW = 500; 
    const uint8_t MPU_ADDR = 0x68;
}

typedef struct { 
    const uint8_t* const* frames; 
    const uint16_t* frames_size; 
    uint16_t num_frames; 
    uint8_t audio_idx; 
} VideoInfo;

// ===== NẠP VIDEOS/ẢNH (Đảm bảo file nằm cùng thư mục) =====
#include "full1.h"       // Index 0
#include "chongmat1.h"   // Index 1
#include "xoadau1.h"     // Index 2
#include "videoMacIa.h"  // Index 3
#include "videoGiaDinh.h"// Index 4

// ===== HARDWARE CONFIG =====
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _p; lgfx::Bus_SPI _b;
public:
    LGFX() {
        auto bc = _b.config(); 
        bc.spi_host = SPI2_HOST; // [cite: 47]
        bc.pin_sclk = 4; bc.pin_mosi = 6; bc.pin_dc = 3; // [cite: 50, 51, 53]
        bc.freq_write = 40000000;
        _b.config(bc); _p.setBus(&_b);
        
        auto pc = _p.config(); 
        pc.pin_rst = 10; // [cite: 55]
        pc.panel_width = 240; pc.panel_height = 240;
        pc.invert = true;   // 
        pc.rgb_order = false; // 
        _p.config(pc); setPanel(&_p);
    }
} tft;

DFRobotDFPlayerMini mp3;
HardwareSerial mp3S(1);

// ===== HỆ THỐNG QUẢN LÝ =====
class BotController {
    std::vector<VideoInfo*> v = {&full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh};
    uint8_t idx = 0, sIdx = 0; 
    uint16_t f = 0, sF = 0; 
    unsigned long lt = 0;
    bool isAlbum = false, isSpec = false, lastB = false;
    unsigned long lE = 0; int cnt = 0; bool sT = false, dT = false;

public:
    void init() {
        // Bật đèn nền ngay lập tức để check màn hình [cite: 104]
        pinMode(Config::BL, OUTPUT); 
        digitalWrite(Config::BL, HIGH); 
        
        Serial.println("Display Init...");
        tft.init(); 
        tft.setRotation(0);
        tft.fillScreen(TFT_BLACK); // [cite: 102]

        pinMode(Config::BTN, INPUT_PULLUP);
        Wire.begin(8, 9); // SDA: 8, SCL: 9 [cite: 16]
        
        Serial.println("MP3 Init...");
        mp3S.begin(9600, SERIAL_8N1, 21, 20); // [cite: 63]
        if (mp3.begin(mp3S)) {
            mp3.volume(28); // [cite: 66]
        }

        // Khởi động MPU6050 [cite: 18]
        Wire.beginTransmission(Config::MPU_ADDR); 
        Wire.write(0x6B); Wire.write(0x00); 
        Wire.endTransmission();
        
        playA();
    }

    void update() {
        // 1. Cảm biến chạm (Latching) [cite: 82]
        bool curB = (digitalRead(Config::BTN) == LOW);
        if (curB != lastB) {
            unsigned long now = millis();
            if (now - lE > 50) { 
                lE = now; lastB = curB; cnt++;
                if (cnt >= 2 && (now - lE < Config::TAP_WINDOW)) { 
                    dT = true; cnt = 0; sT = false; 
                }
            }
        }
        if (cnt == 1 && (millis() - lE > Config::TAP_WINDOW)) { 
            sT = true; cnt = 0; 
        }

        // 2. Shake Detection (MPU6050) [cite: 31, 108]
        Wire.beginTransmission(Config::MPU_ADDR); 
        Wire.write(0x3B); Wire.endTransmission(false);
        Wire.requestFrom(Config::MPU_ADDR, (uint8_t)6);
        if (Wire.available() >= 6) {
            int16_t ax = (Wire.read() << 8) | Wire.read();
            if (abs(ax / 16384.0) > 1.5 && !isSpec) { 
                sIdx = idx; sF = f; isSpec = true; 
                idx = 1; f = 0; playA();
            }
        }

        // 3. Xử lý Chạm
        if (dT) { 
            dT = false; isAlbum = !isAlbum; isSpec = false;
            idx = isAlbum ? 3 : 0; f = 0; playA();
        }
        if (sT) { 
            sT = false; 
            if (isAlbum) idx = (idx == 3) ? 4 : 3; 
            f = 0; playA();
        }

        // 4. Vẽ màn hình (10 FPS) [cite: 110, 111]
        if (millis() - lt >= 100) {
            lt = millis();
            const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v[idx]->frames[f]);
            uint16_t s = pgm_read_word(&v[idx]->frames_size[f]);
            tft.drawJpg(d, s, 0, 0); 
            f++;
            if (f >= v[idx]->num_frames) {
                if (isSpec && idx == 1) { 
                    isSpec = false; idx = sIdx; f = sF; 
                } else f = 0;
            }
        }
    }
    void playA() { 
        uint8_t t = v[idx]->audio_idx; 
        if (t != 0) mp3.play(t); // [cite: 147]
        else mp3.stop(); // [cite: 148]
    }
} bot;

void setup() { 
    Serial.begin(115200); 
    bot.init(); 
}

void loop() { 
    bot.update(); 
    yield(); 
}