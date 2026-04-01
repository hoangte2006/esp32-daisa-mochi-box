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
  constexpr uint8_t DEBOUNCE_TIME_MS = 15;
  constexpr uint16_t HOLDING_TIME_MS = 400;
  constexpr uint8_t AUDIO_VOLUME = 28;
  constexpr uint8_t SDA_PIN = 8;
  constexpr uint8_t SCL_PIN = 9;
  constexpr uint8_t MPU6050_I2C_ADDR = 0x68;
  constexpr float SHAKE_THRESHOLD = 1.2;
  constexpr unsigned long SHAKE_DETECTION_TIME = 1000;
  constexpr unsigned long SHAKE_COOLDOWN_TIME = 1000;
  
  // Cấu hình thêm cho Double Tap
  constexpr uint16_t DOUBLE_TAP_MS = 500; 
}

// ===== CÁC KIỂU DỮ LIỆU =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx;
} VideoInfo;

// ===== KHAI BÁO VIDEOS & 8 ẢNH =====
#include "full1.h"        // Index 0
#include "chongmat1.h"    // Index 1
#include "xoadau1.h"      // Index 2
#include "videoMacIa.h"   // Index 3 (Bắt đầu Album)
#include "videoGiaDinh.h" // Index 4
#include "AnhMeoDauDau.h"  // Index 5
#include "Anh2ChiEm.h"     // Index 6
#include "Anh2Meo.h"       // Index 7
#include "Anh3MeCon.h"     // Index 8
#include "AnhChaMe.h"      // Index 9
#include "AnhChiChi.h"     // Index 10

enum class ButtonState { IDLE, PRESSED, HELD, RELEASED_SHORT, RELEASED_HOLD };
enum class PlayerMode { STOPPED, PLAYING, PAUSED };

// ===== MPU6050 MANAGER (Giữ nguyên của ní) =====
class MPU6050Manager {
private:
  bool _initialized = false;
  float _accelX=0,_accelY=0,_accelZ=0;
  bool _shakeDetected = false;
  unsigned long _lastReadTime=0, _lastShakeTime=0, _shakeWindowStart=0;
  float _lastMagnitude = 1.0;
  int _shakeCount = 0;
public:
  void init() {
    Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
    Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
    if (Wire.endTransmission() == 0) {
      writeReg(0x6B, 0x00); writeReg(0x1C, 0x00); writeReg(0x1A, 0x03);
      _initialized = true; Serial.println("MPU6050 OK");
    }
  }
  void update() {
    if (!_initialized) return;
    unsigned long now = millis();
    if (now - _lastReadTime >= 20) {
      _lastReadTime = now;
      readAccel();
      float mag = sqrt(_accelX*_accelX + _accelY*_accelY + _accelZ*_accelZ);
      float delta = abs(mag - _lastMagnitude);
      _lastMagnitude = mag;
      if (now - _lastShakeTime < Config::SHAKE_COOLDOWN_TIME) return;
      if (delta > Config::SHAKE_THRESHOLD) {
        if (_shakeCount == 0) _shakeWindowStart = now;
        _shakeCount++;
        if (_shakeCount >= 3 && (now - _shakeWindowStart) <= Config::SHAKE_DETECTION_TIME) {
          _shakeDetected = true; _lastShakeTime = now;
        }
      }
      if (_shakeCount > 0 && (now - _shakeWindowStart) > Config::SHAKE_DETECTION_TIME) _shakeCount = 0;
    }
  }
  bool isShakeDetected() { bool d = _shakeDetected; if(d) _shakeDetected = false; return d; }
private:
  void writeReg(uint8_t r, uint8_t v) { Wire.beginTransmission(0x68); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
  void readAccel() {
    Wire.beginTransmission(0x68); Wire.write(0x3B); Wire.endTransmission(false);
    Wire.requestFrom(0x68, 6);
    int16_t ax=(Wire.read()<<8)|Wire.read(), ay=(Wire.read()<<8)|Wire.read(), az=(Wire.read()<<8)|Wire.read();
    _accelX=ax/16384.0; _accelY=ay/16384.0; _accelZ=az/16384.0;
  }
public:
  static MPU6050Manager& getInstance() { static MPU6050Manager i; return i; }
};

// ===== LGFX (Cấu hình "Ngon lành" của ní) =====
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel; lgfx::Bus_SPI _bus;
public:
  LGFX() {
    { auto cfg = _bus.config(); cfg.spi_host=SPI2_HOST; cfg.spi_mode=3; cfg.freq_write=40000000; cfg.pin_sclk=4; cfg.pin_mosi=6; cfg.pin_dc=3; _bus.config(cfg); _panel.setBus(&_bus); }
    { auto cfg = _panel.config(); cfg.pin_rst=10; cfg.panel_width=240; cfg.panel_height=240; cfg.invert=true; cfg.rgb_order=false; _panel.config(cfg); }
    setPanel(&_panel);
  }
};

// ===== DISPLAY & AUDIO MANAGERS (Giữ nguyên cấu trúc của ní) =====
class DisplayManager {
  LGFX _tft;
public:
  void init() { pinMode(7, OUTPUT); digitalWrite(7, HIGH); _tft.init(); _tft.setRotation(0); _tft.fillScreen(TFT_BLACK); }
  LGFX* getTft() { return &_tft; }
  void drawFrame(const VideoInfo* v, uint16_t f) {
    const uint8_t* d = (const uint8_t*)pgm_read_ptr(&v->frames[f]);
    uint16_t s = pgm_read_word(&v->frames_size[f]);
    _tft.drawJpg(d, s, 0, 0);
  }
  static DisplayManager& getInstance() { static DisplayManager i; return i; }
};

class AudioManager {
  DFRobotDFPlayerMini _df; HardwareSerial _ser; bool _playing=false;
public:
  AudioManager() : _ser(1) {}
  void init() { _ser.begin(9600, SERIAL_8N1, 21, 20); if(_df.begin(_ser)) { _df.volume(28); } }
  void play(uint8_t t) { if(_playing) _df.stop(); _df.play(t); _playing=true; }
  void stop() { if(_playing) { _df.stop(); _playing=false; } }
  static AudioManager& getInstance() { static AudioManager i; return i; }
};

// ===== INPUT MANAGER (Giữ nguyên của ní) =====
class InputManager {
  ButtonState _state = ButtonState::IDLE;
  unsigned long _pressT=0, _lastDebounce=0, _lastUpdate=0;
  bool _phys=false;
public:
  void init() { pinMode(1, INPUT_PULLUP); }
  void update() {
    unsigned long now = millis();
    if (now - _lastUpdate >= 5) {
      _lastUpdate = now;
      bool n = (digitalRead(1) == LOW);
      if (n != _phys) _lastDebounce = now;
      _phys = n;
    }
    if (now - _lastDebounce > 15) {
      if (_phys) {
        if (_state == ButtonState::IDLE) { _state = ButtonState::PRESSED; _pressT = now; }
        else if (_state == ButtonState::PRESSED && now - _pressT >= 400) _state = ButtonState::HELD;
      } else {
        if (_state == ButtonState::PRESSED) _state = (now - _pressT < 400) ? ButtonState::RELEASED_SHORT : ButtonState::RELEASED_HOLD;
        else if (_state == ButtonState::HELD) _state = ButtonState::RELEASED_HOLD;
      }
    }
  }
  ButtonState getButtonState() { ButtonState s = _state; if(s == ButtonState::RELEASED_SHORT || s == ButtonState::RELEASED_HOLD) _state = ButtonState::IDLE; return s; }
  static InputManager& getInstance() { static InputManager i; return i; }
};

// ===== VIDEO PLAYER (Tích hợp 8 ảnh & 2 Lớp) =====
class VideoPlayer {
private:
  std::vector<VideoInfo*> _videos;
  uint8_t _currentIndex = 0;
  uint16_t _currentFrame = 0;
  PlayerMode _currentMode = PlayerMode::STOPPED;
  unsigned long _lastFrameTime = 0;
  bool _playingSpec = false;
  uint16_t _savedFrame = 0;
  bool _playingHold = false;

  // Quản lý 2 lớp (Layer)
  bool _isAlbumMode = false;
  unsigned long _lastShortPressT = 0;

public:
  VideoPlayer() {
    _videos = { &full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh, &AnhMeoDauDau, &Anh2ChiEm, &Anh2Meo, &Anh3MeCon, &AnhChaMe, &AnhChiChi };
  }

  void init() {
    _currentMode = PlayerMode::PLAYING;
    _currentIndex = 0; playCurrentAudio();
  }

  void update() {
    InputManager::getInstance().update();
    handleShakeDetection();
    handleButtonInput();

    if (_currentMode == PlayerMode::PLAYING) {
      if (millis() - _lastFrameTime >= Config::FRAME_DELAY_MS) {
        _lastFrameTime = millis();
        DisplayManager::getInstance().drawFrame(_videos[_currentIndex], _currentFrame);
        _currentFrame++;
        if (_currentFrame >= _videos[_currentIndex]->num_frames) {
          if (_playingSpec) { _playingSpec = false; _currentIndex = _isAlbumMode ? 3 : 0; _currentFrame = _savedFrame; playCurrentAudio(); }
          else if (_playingHold) { _currentFrame = 0; playCurrentAudio(); }
          else _currentFrame = 0;
        }
      }
    }
  }

  void handleShakeDetection() {
    if (MPU6050Manager::getInstance().isShakeDetected() && !_playingSpec) {
      _savedFrame = _currentFrame; _playingHold = false; _playingSpec = true;
      _currentIndex = 1; _currentFrame = 0; playCurrentAudio();
    }
  }

  void handleButtonInput() {
    ButtonState s = InputManager::getInstance().getButtonState();
    
    // Logic Double Tap: Nhấn 2 lần trong 500ms để đổi Mode Mochi <-> Album
    if (s == ButtonState::RELEASED_SHORT) {
      unsigned long now = millis();
      if (now - _lastShortPressT < Config::DOUBLE_TAP_MS) {
        // Đã bắt được DOUBLE TAP
        _isAlbumMode = !_isAlbumMode;
        _currentIndex = _isAlbumMode ? 3 : 0; // Vào Album thì hiện tấm đầu tiên
        _currentFrame = 0; playCurrentAudio();
        _lastShortPressT = 0; // Reset
        Serial.println(_isAlbumMode ? "MODE: ALBUM" : "MODE: MOCHI");
      } else {
        // Đây là Single Tap (hoặc lần nhấn đầu)
        if (_isAlbumMode) {
          _currentIndex++; // Chuyển ảnh tiếp theo
          if (_currentIndex > 10) _currentIndex = 3;
          _currentFrame = 0; playCurrentAudio();
        }
        _lastShortPressT = now;
      }
    }

    if (s == ButtonState::HELD && !_playingHold && !_playingSpec) {
      _savedFrame = _currentFrame; _playingHold = true; _currentIndex = 2; _currentFrame = 0; playCurrentAudio();
    }
    if (s == ButtonState::RELEASED_HOLD && _playingHold) {
      _playingHold = false; _currentIndex = _isAlbumMode ? 3 : 0; _currentFrame = _savedFrame; playCurrentAudio();
    }
  }

  void playCurrentAudio() {
    uint8_t t = _videos[_currentIndex]->audio_idx;
    if (t != 0) AudioManager::getInstance().play(t);
    else AudioManager::getInstance().stop();
  }

  static VideoPlayer& getInstance() { static VideoPlayer i; return i; }
};

void setup() {
  Serial.begin(115200);
  DisplayManager::getInstance().init();
  AudioManager::getInstance().init();
  InputManager::getInstance().init();
  MPU6050Manager::getInstance().init();
  VideoPlayer::getInstance().init();
}

void loop() {
  MPU6050Manager::getInstance().update();
  VideoPlayer::getInstance().update();
}