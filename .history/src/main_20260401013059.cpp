#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>

// 1. Cấu trúc dữ liệu ảnh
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

// 3. Cấu hình màn hình (Đã sửa màu Đỏ chuẩn)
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
      cfg.invert = true;     // Đen ra đen
      cfg.rgb_order = true;  // ĐỎ RA ĐỎ (Chuẩn màu ní vừa test)
      _panel_instance.config(cfg);
    }
    setPanel(&_panel_instance);
  }
} tft;

// Danh sách Album
std::vector<VideoInfo*> album = {
    &videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, 
    &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi
};

uint8_t currentIdx = 0;
bool lastSensorState = HIGH; // Lưu trạng thái trước đó của cảm biến

void showImage(uint8_t index) {
    auto img = album[index];
    const uint8_t* data = (const uint8_t*)pgm_read_ptr(&img->frames[0]);
    uint16_t size = pgm_read_word(&img->frames_size[0]);
    tft.drawJpg(data, size, 0, 0);
    Serial.printf("Đã lật sang ảnh số: %d\n", index + 1);
}

void setup() {
    Serial.begin(115200);
    
    // Bật đèn nền (Pin 7)
    pinMode(7, OUTPUT); 
    digitalWrite(7, HIGH);
    
    tft.init();
    tft.setRotation(0);
    tft.fillScreen(TFT_BLACK);
    
    pinMode(1, INPUT); // Cảm biến chế độ chốt (Latching)
    
    // Đọc trạng thái ban đầu để so sánh
    lastSensorState = digitalRead(1);
    
    // Hiện tấm ảnh đầu tiên
    showImage(currentIdx);
    Serial.println("Sẵn sàng! Hãy chạm để đổi ảnh.");
}

void loop() {
    bool currentState = digitalRead(1);
    
    // LOGIC CHO CẢM BIẾN CHỐT: 
    // Nếu trạng thái bây giờ khác với trạng thái trước đó (bất kể tăng hay giảm)
    if (currentState != lastSensorState) {
        delay(100); // Chống nhiễu (Debounce) cho cảm biến chốt
        
        // Cập nhật lại trạng thái cũ
        lastSensorState = currentState;
        
        // Chuyển ảnh
        currentIdx++;
        if (currentIdx >= album.size()) currentIdx = 0;
        showImage(currentIdx);
    }
    
    delay(20); // Nghỉ một chút cho chip mát
}