#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>

// 1. Khai báo struct để đọc dữ liệu từ file .h của ní
typedef struct {
    const uint8_t* const* frames;
    const uint16_t* frames_size;
    uint16_t num_frames;
    uint8_t audio_idx;
} VideoInfo;

// 2. Nạp 8 file ảnh kỷ niệm
#include "videoMacIa.h"
#include "videoGiaDinh.h"
#include "AnhMeoDauDau.h"
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"

// 3. Cấu hình màn hình ST7789 (Giữ đúng chân ní đã chạy ngon)
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _panel;
    lgfx::Bus_SPI _bus;
public:
    LGFX() {
        {
            auto cfg = _bus.config();
            cfg.spi_host = SPI2_HOST;
            cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_dc = 3;
            cfg.freq_write = 40000000;
            _bus.config(cfg); _panel.setBus(&_bus);
        }
        {
            auto cfg = _panel.config();
            cfg.pin_rst = 10; cfg.panel_width = 240; cfg.panel_height = 240;
            // BỘ ĐÔI PHONG THỦY ĐỂ ĐÚNG MÀU:
            cfg.invert = true;    // Sửa lỗi đen thành trắng
            cfg.rgb_order = false; // Sửa lỗi đỏ thành xanh lam
            _panel.config(cfg);
        }
        setPanel(&_panel);
    }
} tft;

// Danh sách album
std::vector<VideoInfo*> album = {
    &videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, 
    &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi
};

uint8_t currentIdx = 0;
bool lastBtn = HIGH;

void showImage(uint8_t index) {
    auto img = album[index];
    // Đọc con trỏ ảnh từ PROGMEM
    const uint8_t* data = (const uint8_t*)pgm_read_ptr(&img->frames[0]);
    uint16_t size = pgm_read_word(&img->frames_size[0]);
    
    tft.drawJpg(data, size, 0, 0);
    Serial.printf("Đang hiện ảnh số: %d\n", index + 1);
}

void setup() {
    Serial.begin(115200);
    
    // Bật đèn nền (Pin 7)
    pinMode(7, OUTPUT);
    digitalWrite(7, HIGH);
    
    tft.init();
    tft.setRotation(0);
    tft.fillScreen(TFT_BLACK);
    
    pinMode(1, INPUT_PULLUP); // Nút nhấn/Cảm biến chạm
    
    // Hiện tấm đầu tiên
    showImage(currentIdx);
}

void loop() {
    bool btnState = digitalRead(1);
    
    // Logic bắt nút nhấn (nhả ra mới chuyển)
    if (btnState == LOW && lastBtn == HIGH) {
        delay(50); // Chống nhiễu nhẹ
        currentIdx++;
        if (currentIdx >= album.size()) currentIdx = 0;
        
        showImage(currentIdx);
    }
    lastBtn = btnState;
    delay(10);
}