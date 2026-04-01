#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CONFIG (Giữ nguyên Pin của ní) =====
namespace Config {
    constexpr uint8_t BUTTON_PIN = 1;     // [cite: 77]
    constexpr uint8_t SDA_PIN = 8;        // [cite: 16]
    constexpr uint8_t SCL_PIN = 9;        // [cite: 16]
    constexpr uint8_t AUDIO_RX = 21;      // [cite: 64]
    constexpr uint8_t AUDIO_TX = 20;      // [cite: 64]
    constexpr uint8_t LCD_BL = 7;         // [cite: 58]
    constexpr uint16_t TAP_WINDOW = 500;  // Thời gian bắt Double Tap
}

typedef struct _VideoInfo {
    const uint8_t* const* frames;
    const uint16_t* frames_size;
    uint16_t num_frames;
    uint8_t audio_idx;
} VideoInfo;

// ===== NẠP DỮ LIỆU =====
#include "full1.h"      // Index 0
#include "chongmat1.h"  // Index 1
#include "xoadau1.h"    // Index 2
#include "videoMacIa.h" // Index 3
#include "videoGiaDinh.h" // Index 4

// ===== LGFX CONFIG (Sửa lỗi màu cho ní luôn) =====
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _panel;
    lgfx::Bus_SPI _bus;
public:
    LGFX() {
        {
            auto cfg = _bus.config();
            cfg.spi_host = SPI2_HOST;
            cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_dc = 3; // [cite: 50, 51, 53]
            cfg.freq_write = 40000000;
            _bus.config(cfg); _panel.setBus(&_bus);
        }
        {
            auto cfg = _panel.config();
            cfg.pin_rst = 10; cfg.panel_width = 240; cfg.panel_height = 240; // [cite: 54, 55]
            cfg.invert = true; cfg.rgb_order = false; // 
            _panel.config(cfg);
        }
        setPanel(&_panel);
    }
};

LGFX tft;
DFRobotDFPlayerMini mp3;
HardwareSerial mp3Serial(1);

// ===== INPUT MANAGER (Xử lý Chạm đơn/Chạm đôi) =====
class InputHandler {
    bool last = false; unsigned long lastEdge = 0; int count = 0;
    bool sTap = false, dTap = false;
public:
    void update() {
        bool cur = (digitalRead(Config::BUTTON_PIN) == LOW);
        if (cur != last) {
            unsigned long now = millis();
            if (now - lastEdge > 50) {
                lastEdge = now; last = cur; count++;
                if (count >= 2 && (now - lastEdge < Config::TAP_WINDOW)) { dTap = true; count = 0; sTap = false; }
            }
        }
        if (count == 1 && (millis() - lastEdge > Config::TAP_WINDOW)) { sTap = true; count = 0; }
    }
    bool checkS() { bool r = sTap; sTap = false; return r; }
    bool checkD() { bool r = dTap; dTap = false; return r; }
} input;

// ===== MASTER CONTROLLER =====
class SystemController {
    std::vector<VideoInfo*> videos = { &full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh };
    uint8_t idx = 0; uint16_t frame = 0; unsigned long lt = 0;
    bool isAlbum = false; bool isSpec = false;
    uint8_t saveIdx = 0; uint16_t saveFrame = 0;

public:
    void init() {
        tft.init(); tft.setRotation(0); 
        pinMode(Config::LCD_BL, OUTPUT); digitalWrite(Config::LCD_BL, HIGH);
        mp3Serial.begin(9600, SERIAL_8N1, Config::AUDIO_RX, Config::AUDIO_TX);
        mp3.begin(mp3Serial); mp3.volume(28);
        playA();
    }

    void update() {
        input.update();
        // 1. Double Tap: Chuyển Mochi <-> Album
        if (input.checkD()) {
            isAlbum = !isAlbum; isSpec = false;
            idx = isAlbum ? 3 : 0; frame = 0; playA();
        }
        // 2. Single Tap: Đổi ảnh trong Album
        if (input.checkS()) {
            if (isAlbum) { idx = (idx == 3) ? 4 : 3; }
            frame = 0; playA();
        }
        // 3. Shake Detection (Ní tự thêm MPU update vào đây)
        // logic: if (shake) { saveIdx = idx; idx = 1; isSpec = true; ... }

        // Render Frame
        if (millis() - lt >= 100) {
            lt = millis();
            auto v = videos[idx];
            const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v->frames[frame]);
            uint16_t s = pgm_read_word(&v->frames_size[frame]);
            tft.drawJpg(d, s, 0, 0);
            frame++;
            if (frame >= v->num_frames) {
                if (isSpec && idx == 1) { idx = saveIdx; frame = saveFrame; isSpec = false; }
                else frame = 0;
            }
        }
    }
    void playA() { uint8_t t = videos[idx]->audio_idx; if (t) mp3.play(t); else mp3.stop(); }
} sys;

void setup() { sys.init(); Wire.begin(Config::SDA_PIN, Config::SCL_PIN); }
void loop() { sys.update(); yield(); }