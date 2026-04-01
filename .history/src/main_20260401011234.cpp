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
#include "Anh1.h"
#include "Anh2.h"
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