#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>

typedef struct { const uint8_t* const* frames; const uint16_t* frames_size; uint16_t num_frames; uint8_t audio_idx; } VideoInfo;

#include "videoMacIa.h"
#include "videoGiaDinh.h"
#include "AnhMeoDauDau.h"
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST; cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_dc = 3;
      cfg.freq_write = 40000000;
      _bus_instance.config(cfg); _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_rst = 10; cfg.panel_width = 240; cfg.panel_height = 240;
      cfg.invert = true; 
      cfg.rgb_order = true; // Màu chuẩn ní đã test ngon [cite: 56]
      _panel_instance.config(cfg);
    }
    setPanel(&_panel_instance);
  }
};

LGFX tft;
std::vector<VideoInfo*> album = {&videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi};
uint8_t currentIdx = 0;
bool lastSensorState = HIGH; // Dùng để so sánh sự thay đổi

void showImage(uint8_t index) {
    auto img = album[index];
    const uint8_t* data = (const uint8_t*)pgm_read_ptr(&img->frames[0]);
    uint16_t size = pgm_read_word(&img->frames_size[0]);
    tft.drawJpg(data, size, 0, 0);
}

void setup() {
    Serial.begin(115200);
    pinMode(7, OUTPUT); digitalWrite(7, HIGH); // Bật đèn nền [cite: 58]
    tft.init(); tft.setRotation(0);
    
    pinMode(1, INPUT_PULLUP); // Cảm biến của ní nối Pin 1 [cite: 2]
    lastSensorState = digitalRead(1); // Đọc trạng thái ban đầu
    
    showImage(currentIdx);
}

void loop() {
    bool currentReading = digitalRead(1);
    
    // LOGIC CHO CẢM BIẾN CHỐT: Chỉ cần trạng thái thay đổi là lật ảnh
    if (currentReading != lastSensorState) {
        delay(150); // Debounce (chống nhiễu) kỹ hơn cho cảm biến chốt
        
        // Cập nhật trạng thái mới để lần sau so sánh tiếp
        lastSensorState = currentReading;
        
        // Chuyển sang ảnh tiếp theo
        currentIdx = (currentIdx + 1) % album.size();
        showImage(currentIdx);
        
        Serial.printf("Sensor toggled! Showing image: %d\n", currentIdx);
    }
    
    delay(10);
}