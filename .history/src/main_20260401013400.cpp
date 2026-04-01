#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <HardwareSerial.h>

// ===== CONFIG =====
namespace Config {
  constexpr uint8_t DISPLAY_ROTATION = 0;
  constexpr uint8_t FRAME_DELAY_MS = 100;
  constexpr uint8_t BUTTON_PIN = 1;
}

// ===== CẤU TRÚC DỮ LIỆU (Giữ nguyên của ní) =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx;
} VideoInfo;

// ===== NẠP 8 ẢNH MỚI =====
#include "videoMacIa.h"
#include "videoGiaDinh.h"
#include "AnhMeoDauDau.h"
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"

// ===== LGFX (Sửa màu chuẩn cho ní) =====
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST; cfg.spi_mode = 3; cfg.freq_write = 40000000;
      cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_dc = 3; [cite: 47, 50, 51, 53]
      _bus_instance.config(cfg); _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_rst = 10; cfg.panel_width = 240; cfg.panel_height = 240; [cite: 55, 56]
      cfg.invert = true; 
      cfg.rgb_order = true; // SỬA: true để màu ĐỎ ra ĐỎ
      _panel_instance.config(cfg);
    }
    setPanel(&_panel_instance);
  }
};

// ===== DISPLAY MANAGER (Giữ nguyên cấu trúc của ní) =====
class DisplayManager {
private:
  LGFX _tft;
public:
  void init() {
    pinMode(7, OUTPUT); digitalWrite(7, HIGH); // Bật đèn nền [cite: 58]
    _tft.init(); _tft.setRotation(Config::DISPLAY_ROTATION);
    _tft.fillScreen(TFT_BLACK);
  }
  LGFX* getTft() { return &_tft; }
  void drawFrame(const VideoInfo* video, uint16_t frameIndex) {
    const uint8_t* jpg_data = (const uint8_t*)pgm_read_ptr(&video->frames[frameIndex]); [cite: 60]
    uint16_t jpg_size = pgm_read_word(&video->frames_size[frameIndex]); [cite: 61]
    _tft.drawJpg(jpg_data, jpg_size, 0, 0);
  }
  static DisplayManager& getInstance() { static DisplayManager instance; return instance; }
};

// ===== INPUT MANAGER (Sửa cho cảm biến Chốt/Latching) =====
class InputManager {
private:
  bool _lastState = HIGH;
public:
  void init() { 
    pinMode(Config::BUTTON_PIN, INPUT); 
    _lastState = digitalRead(Config::BUTTON_PIN);
  }
  bool isTriggered() {
    bool currentState = digitalRead(Config::BUTTON_PIN);
    if (currentState != _lastState) { // Nếu trạng thái THAY ĐỔI (Dành cho cảm biến chốt)
      delay(100); // Chống nhiễu
      _lastState = currentState;
      return true;
    }
    return false;
  }
  static InputManager& getInstance() { static InputManager instance; return instance; }
};

// ===== VIDEO PLAYER (Chứa 8 ảnh) =====
class VideoPlayer {
private:
  std::vector<VideoInfo*> _videos;
  uint8_t _currentIndex = 0;
public:
  VideoPlayer() {
    _videos = { 
      &videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, 
      &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi 
    };
  }
  void init() { show(); }
  void next() {
    _currentIndex = (_currentIndex + 1) % _videos.size();
    show();
  }
  void show() {
    DisplayManager::getInstance().drawFrame(_videos[_currentIndex], 0);
  }
  static VideoPlayer& getInstance() { static VideoPlayer instance; return instance; }
};

void setup() {
  Serial.begin(115200);
  DisplayManager::getInstance().init(); [cite: 153]
  InputManager::getInstance().init();
  VideoPlayer::getInstance().init();
}

void loop() {
  if (InputManager::getInstance().isTriggered()) {
    VideoPlayer::getInstance().next();
  }
  yield();
}