#include <Arduino.h>
#include <LovyanGFX.hpp>

// ===== KHAI BÁO CẤU TRÚC DỮ LIỆU =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx;
} VideoInfo;

// ===== INCLUDE ẢNH CỦA NÍ =====
#include "videoMacIa.h"
#include "videoGiaDinh.h"

// ===== CẤU HÌNH MÀN HÌNH (LGFX) =====
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
public:
  LGFX() {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 3;
      cfg.freq_write = 40000000;
      cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_dc = 3;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_rst = 10;
      cfg.panel_width = 240; 
      cfg.panel_height = 240;
      cfg.invert = false;
      _panel_instance.config(cfg);
      cfg.rgb_order = false; // Thử đổi giữa true/false nếu màu sắc bị hoán đổi (RGB vs BGR)
    }
    setPanel(&_panel_instance);
  }
};

LGFX tft;

void drawImage(VideoInfo &v, String name) {
  tft.fillScreen(TFT_BLACK);
  // Lấy dữ liệu frame đầu tiên (vì đây là ảnh đơn)
  const uint8_t* data = (const uint8_t*)pgm_read_ptr(&v.frames[0]);
  uint16_t size = pgm_read_word(&v.frames_size[0]);

  Serial.printf("Dang chieu: %s | Kich thuoc: %d bytes\n", name.c_str(), size);
  
  // Ve len man hinh
  tft.drawJpg(data, size, 0, 0);
}

void setup() {
  Serial.begin(115200);
  pinMode(7, OUTPUT); digitalWrite(7, HIGH); // Bat den nen
  tft.init();
  tft.setRotation(0);
  Serial.println("--- TEST MEMORY & DISPLAY ---");

  tft.fillScreen(TFT_RED);    // Màn hình phải hiện ĐỎ RỰC
  delay(2000);
  tft.fillScreen(TFT_BLACK);  // Màn hình phải ĐEN TUYỀN (không được ám xanh)
}

void loop() {
  // Chieu hinh MacIa
  drawImage(videoMacIa, "MacIa");
  delay(3000); // Doi 3 giay

  // Chieu hinh GiaDinh
  drawImage(videoGiaDinh, "Gia Dinh");
  delay(3000); // Doi 3 giay
}