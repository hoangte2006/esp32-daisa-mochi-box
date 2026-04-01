#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>

// ===== CONFIG =====
namespace Config {
  constexpr uint8_t DISPLAY_ROTATION = 0;
  constexpr uint8_t FRAME_DELAY_MS = 100;

  constexpr uint8_t BUTTON_PIN = 1;
  constexpr uint16_t DEBOUNCE_TIME_MS = 30;
  constexpr uint16_t HOLDING_TIME_MS = 250;

  constexpr unsigned long INPUT_CHECK_INTERVAL = 5;

  constexpr uint8_t AUDIO_VOLUME = 28;

  constexpr uint8_t SDA_PIN = 8;
  constexpr uint8_t SCL_PIN = 9;
  constexpr uint8_t MPU6050_I2C_ADDR = 0x68;
  constexpr float SHAKE_THRESHOLD = 1.2;
  constexpr unsigned long SHAKE_DETECTION_TIME = 1000;
  constexpr unsigned long SHAKE_COOLDOWN_TIME = 1000;
}

// ===== DATA =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx;
} VideoInfo;

// ===== INCLUDE =====
#include "full1.h"
#include "chongmat1.h"
#include "xoadau1.h"

// 👇 THÊM CỦA BẠN
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"
#include "AnhMeoDauDau.h"
#include "videoGiaDinh.h"
#include "videoMacIa.h"

// ===== BUTTON =====
enum class ButtonState {
  IDLE,
  PRESSED,
  HELD,
  RELEASED_SHORT,
  RELEASED_HOLD
};

// ===== MODE =====
enum class AppMode {
  MOCHI,
  GALLERY
};

enum class PlayerMode {
  STOPPED,
  PLAYING
};

// ================= INPUT =================
class InputManager {
private:
  ButtonState _buttonState = ButtonState::IDLE;
  unsigned long _buttonPressTime = 0;
  bool _physicalState = false;
  unsigned long _lastDebounce = 0;

  // double click
  unsigned long _lastClickTime = 0;
  int _clickCount = 0;
  bool _doubleClick = false;

public:
  void init() {
    pinMode(Config::BUTTON_PIN, INPUT_PULLUP);
  }

  void update() {
    bool reading = digitalRead(Config::BUTTON_PIN) == LOW;
    unsigned long now = millis();

    if (reading != _physicalState) {
      _lastDebounce = now;
      _physicalState = reading;
    }

    if (now - _lastDebounce < Config::DEBOUNCE_TIME_MS) return;

    if (_physicalState) {
      if (_buttonState == ButtonState::IDLE) {
        _buttonState = ButtonState::PRESSED;
        _buttonPressTime = now;
      }
      else if (_buttonState == ButtonState::PRESSED &&
               now - _buttonPressTime > Config::HOLDING_TIME_MS) {
        _buttonState = ButtonState::HELD;
      }
    } else {
      if (_buttonState == ButtonState::PRESSED) {
        _buttonState = ButtonState::RELEASED_SHORT;

        // DOUBLE CLICK
        if (now - _lastClickTime < 300) {
          _clickCount++;
        } else {
          _clickCount = 1;
        }

        _lastClickTime = now;

        if (_clickCount == 2) {
          _doubleClick = true;
          _clickCount = 0;
        }
      }
      else if (_buttonState == ButtonState::HELD) {
        _buttonState = ButtonState::RELEASED_HOLD;
      }
    }
  }

  ButtonState getState() {
    ButtonState s = _buttonState;
    if (s == ButtonState::RELEASED_SHORT ||
        s == ButtonState::RELEASED_HOLD) {
      _buttonState = ButtonState::IDLE;
    }
    return s;
  }

  bool isDoubleClick() {
    if (_doubleClick) {
      _doubleClick = false;
      return true;
    }
    return false;
  }

  static InputManager& get() {
    static InputManager i;
    return i;
  }
};

// ================= DISPLAY =================
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI _bus;

public:
  LGFX() {
    auto cfg = _bus.config();
    cfg.spi_host = SPI2_HOST;
    cfg.pin_sclk = 4;
    cfg.pin_mosi = 6;
    cfg.pin_dc   = 3;
    _bus.config(cfg);
    _panel.setBus(&_bus);

    auto pcfg = _panel.config();
    pcfg.pin_rst = 10;
    pcfg.panel_width = 240;
    pcfg.panel_height = 240;
    _panel.config(pcfg);

    setPanel(&_panel);
  }
};

LGFX tft;

// ================= PLAYER =================
class VideoPlayer {
private:
  std::vector<VideoInfo*> _mochi = {
    &full1, &chongmat1, &xoadau1
  };

  std::vector<VideoInfo*> _gallery = {
    &Anh2ChiEm, &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi, &AnhMeoDauDau, &videoGiaDinh, &videoMacIa
  };

  AppMode _mode = AppMode::MOCHI;

  int _mochiIndex = 0;
  int _galleryIndex = 0;
  int _frame = 0;

  unsigned long _lastFrame = 0;

public:
  void init() {
    tft.init();
    tft.fillScreen(TFT_BLACK);
  }

  VideoInfo* currentVideo() {
    if (_mode == AppMode::MOCHI)
      return _mochi[_mochiIndex];
    else
      return _gallery[_galleryIndex];
  }

  void nextMochi() {
    _mochiIndex++;
    if (_mochiIndex >= _mochi.size()) _mochiIndex = 0;
    _frame = 0;
  }

  void nextGallery() {
    _galleryIndex++;
    if (_galleryIndex >= _gallery.size()) _galleryIndex = 0;
    _frame = 0;
  }

  void switchMode() {
    if (_mode == AppMode::MOCHI) {
      _mode = AppMode::GALLERY;
      _galleryIndex = 0;
      Serial.println("👉 GALLERY MODE");
    } else {
      _mode = AppMode::MOCHI;
      Serial.println("👉 MOCHI MODE");
    }
    _frame = 0;
  }

  void update() {
    auto& input = InputManager::get();
    input.update();

    // DOUBLE CLICK → đổi mode
    if (input.isDoubleClick()) {
      switchMode();
    }

    ButtonState state = input.getState();

    // SINGLE CLICK
    if (state == ButtonState::RELEASED_SHORT) {
      if (_mode == AppMode::MOCHI) {
        nextMochi();
      } else {
        nextGallery();
      }
    }

    // DRAW FRAME
    if (millis() - _lastFrame > Config::FRAME_DELAY_MS) {
      _lastFrame = millis();

      auto v = currentVideo();

      const uint8_t* jpg =
        (const uint8_t*)pgm_read_ptr(&v->frames[_frame]);
      uint16_t size =
        pgm_read_word(&v->frames_size[_frame]);

      tft.drawJpg(jpg, size, 0, 0);

      _frame++;
      if (_frame >= v->num_frames) {
        _frame = 0;
      }
    }
  }

  static VideoPlayer& get() {
    static VideoPlayer v;
    return v;
  }
};

// ================= MAIN =================
void setup() {
  Serial.begin(115200);

  InputManager::get().init();
  VideoPlayer::get().init();

  Serial.println("READY");
}

void loop() {
  VideoPlayer::get().update();
}