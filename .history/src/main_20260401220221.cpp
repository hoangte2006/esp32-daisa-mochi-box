#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <Wire.h>        // Thư viện I2C cho MPU6050

// ===== CONFIG =====
namespace Config {
  // Hiển thị
  constexpr uint8_t DISPLAY_ROTATION = 0;  // Điều chỉnh rotation cho ST7789 1.3"
  constexpr uint8_t FRAME_DELAY_MS = 100;
  
  // GPIO và cảm biến
  constexpr uint8_t BUTTON_PIN = 1;
  constexpr uint8_t BUZZER_PIN = 20;       // Còi xung chân 20
  
  // Thời gian nút nhấn
  constexpr uint8_t DEBOUNCE_TIME_MS = 15;       
  constexpr uint16_t DOUBLE_CLICK_TIME_MS = 300; // Thời gian chờ nhấn đúp (300ms)
  
  // Cấu hình cho MPU6050
  constexpr uint8_t SDA_PIN = 8;          // Chân SDA cho I2C
  constexpr uint8_t SCL_PIN = 9;          // Chân SCL cho I2C
  constexpr uint8_t MPU6050_I2C_ADDR = 0x68; // Địa chỉ I2C của MPU6050
  constexpr float SHAKE_THRESHOLD = 1.2;     // Ngưỡng phát hiện shake (g)
  constexpr unsigned long SHAKE_DETECTION_TIME = 1000; // Thời gian phát hiện shake (ms)
  constexpr unsigned long SHAKE_COOLDOWN_TIME = 2000;  // Thời gian chờ phát hiện shake tiếp theo
}

// ===== CÁC KIỂU DỮ LIỆU =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx; 
} VideoInfo;

// ===== KHAI BÁO VIDEOS & IMAGES =====
// 1. Chế độ 1: Video Mochi và Chóng mặt
#include "full1.h"
#include "xoadau1.h"
#include "chongmat1.h"

// 2. Chế độ 2: Ảnh và Video Gia Đình

#include "BanhKem.h"
#include "videoGiaDinh.h"
#include "videoMacIa.h"
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"
#include "AnhMeoDauDau.h"
#include "Ngoi.h"
#include "Meo2.h"

// ===== BUTTON STATE MACHINE =====
enum class ButtonState {
  IDLE,
  SINGLE_CLICK,   // Nhấn 1 lần
  DOUBLE_CLICK    // Nhấn 2 lần nhanh
};

// ===== APP MODES =====
enum class AppMode {
  MOCHI,      // Chế độ 1: Mochi
  GALLERY,    // Chế độ 2: Gia đình
  DIZZY       // Chế độ Ưu tiên: Chóng mặt
};

// ===== QUẢN LÝ CÒI XUNG =====
class BuzzerManager {
private:
  static int _noteIndex;
  static unsigned long _lastTime;
  static bool _playing;

public:
  static int melody[];
  static int duration[];

  static void init() {
    pinMode(Config::BUZZER_PIN, OUTPUT);
  }

  static void startBirthday() {
    _noteIndex = 0;
    _playing = true;
    _lastTime = 0;
  }

  static void stop() {
    _playing = false;
    noTone(Config::BUZZER_PIN);
  }
  
  static const int MELODY_LENGTH = 24;

  static void update() {
    if (!_playing) return;

    unsigned long now = millis();

    if (now - _lastTime >= duration[_noteIndex]) {
      tone(Config::BUZZER_PIN, melody[_noteIndex], duration[_noteIndex]);
      _lastTime = now;

      _noteIndex++;
      if (_noteIndex >= sizeof(melody)/sizeof(melody[0])) {       
        _playing = false;
        noTone(Config::BUZZER_PIN);
      }
    }
  }

  static void playBeep() {
    tone(Config::BUZZER_PIN, 2500, 40);
  }

  static void playStartup() {
    tone(Config::BUZZER_PIN, 1000, 100); delay(120);
    tone(Config::BUZZER_PIN, 1500, 100); delay(120);
    tone(Config::BUZZER_PIN, 2000, 150);
  }

  static void playDizzy() {
    tone(Config::BUZZER_PIN, 600, 200);
  }
};

int BuzzerManager::melody[] = {
  262,262,294,262,349,330,
  262,262,294,262,392,349,
  262,262,523,440,349,330,294,
  466,466,440,349,392,349
};

int BuzzerManager::duration[] = {
  300,300,600,600,600,1200,
  300,300,600,600,600,1200,
  300,300,600,600,600,600,1200,
  300,300,600,600,600,1200
};

int BuzzerManager::_noteIndex = 0;
unsigned long BuzzerManager::_lastTime = 0;
bool BuzzerManager::_playing = false;


// ===== MPU6050 SHAKE DETECTION MANAGER =====
class MPU6050Manager {
private:
  bool _initialized = false;
  uint8_t _i2cAddress = Config::MPU6050_I2C_ADDR;
  unsigned long _lastReadTime = 0;
  float _accelX = 0, _accelY = 0, _accelZ = 0;
  bool _shakeDetected = false;
  unsigned long _lastShakeTime = 0;
  float _lastMagnitude = 1.0; 
  int _shakeCount = 0; 
  unsigned long _shakeWindowStart = 0; 
  
public:
  MPU6050Manager() {}
  
  void init() {
    Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
    Wire.beginTransmission(_i2cAddress);
    if (Wire.endTransmission() == 0) {
      writeRegister(0x6B, 0x00);
      writeRegister(0x1C, 0x00);
      writeRegister(0x1A, 0x03);
      delay(100);
      _initialized = true;
      Serial.println("MPU6050 initialized");
    }
  }
  
  void update() {
    if (!_initialized) return;
    
    unsigned long currentTime = millis();
    if (currentTime - _lastReadTime >= 20) {
      _lastReadTime = currentTime;
      readAccelData();
      
      float magnitude = sqrt(_accelX * _accelX + _accelY * _accelY + _accelZ * _accelZ);
      float deltaAccel = abs(magnitude - _lastMagnitude);
      _lastMagnitude = magnitude;
      
      if (currentTime - _lastShakeTime < Config::SHAKE_COOLDOWN_TIME) return;
      
      if (deltaAccel > Config::SHAKE_THRESHOLD) {
        if (_shakeCount == 0) _shakeWindowStart = currentTime;
        _shakeCount++;
        if (_shakeCount >= 3 && (currentTime - _shakeWindowStart) <= Config::SHAKE_DETECTION_TIME) {
          if (!_shakeDetected) {
            _shakeDetected = true;
            _lastShakeTime = currentTime;
          }
        }
      }
      if (_shakeCount > 0 && (currentTime - _shakeWindowStart) > Config::SHAKE_DETECTION_TIME) {
        _shakeCount = 0;
      }
    }
  }
  
  bool isShakeDetected() {
    bool detected = _shakeDetected;
    if (detected) _shakeDetected = false;
    return detected;
  }
  
private:
  void writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(_i2cAddress);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
  }
  
  void readAccelData() {
    Wire.beginTransmission(_i2cAddress);
    Wire.write(0x3B);
    Wire.endTransmission(false);
    Wire.requestFrom(_i2cAddress, (uint8_t)6);
    
    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();
    
    _accelX = ax / 16384.0;
    _accelY = ay / 16384.0;
    _accelZ = az / 16384.0;
  }
  
public:
  static MPU6050Manager& getInstance() {
    static MPU6050Manager instance;
    return instance;
  }
};

// Cấu hình LovyanGFX cho ESP32-C3 với ST7735 128x160
class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;

public:
  LGFX(void)
  {
    // Cấu hình SPI Bus
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 3;
      cfg.freq_write = 40000000;    
      cfg.freq_read  = 20000000;
      cfg.spi_3wire  = true;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO; 
      cfg.pin_sclk = 4;    
      cfg.pin_mosi = 6;    
      cfg.pin_miso = -1;   
      cfg.pin_dc   = 3;    
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    // Cấu hình Panel cho màn hình ST7789 1.3" 240x240
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = -1;     
      cfg.pin_rst          = 10;    
      cfg.pin_busy         = -1;
      cfg.panel_width      = 240;   
      cfg.panel_height     = 240;   
      cfg.offset_x         = 0;     
      cfg.offset_y         = 0;     
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = false;
      cfg.invert           = true;  
      cfg.rgb_order        = true; // Mặc định cho Mochi
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true;

      _panel_instance.config(cfg);
    }
    setPanel(&_panel_instance);
  }
};

// ===== QUẢN LÝ HIỂN THỊ =====
class DisplayManager {
private:
  LGFX _tft;
  
public:
  DisplayManager() : _tft() {}
  
  void init() {
    pinMode(7, OUTPUT);
    digitalWrite(7, HIGH); // BLK ON
    
    _tft.init();
    _tft.setRotation(Config::DISPLAY_ROTATION);
    _tft.fillScreen(TFT_BLACK);
  }
  
  // Đảo hệ màu để sửa lỗi ảnh bị xanh lam

  
void drawVideoFrame(const VideoInfo* video, uint16_t frameIndex, bool isGallery) {

  // 🔥 FIX MÀU (QUAN TRỌNG NHẤT)

  const uint8_t* jpg_data = (const uint8_t*)pgm_read_ptr(&video->frames[frameIndex]);
  uint16_t jpg_size = pgm_read_word(&video->frames_size[frameIndex]);

  _tft.drawJpg(jpg_data, jpg_size, 0, 0);
}

  static DisplayManager& getInstance() {
    static DisplayManager instance;
    return instance;
  }
};

// ===== INPUT MANAGER (NHẬN DIỆN CHẠM 1 LẦN & 2 LẦN) =====
class InputManager {
private:
  ButtonState _finalState = ButtonState::IDLE;
  
  unsigned long _lastDebounceTime = 0;
  bool _physicalButtonState = false; 
  bool _lastPhysicalState = false;
  
  uint8_t _clickCount = 0;
  unsigned long _firstPressTime = 0;
  
public:
  void init() {
    pinMode(Config::BUTTON_PIN, INPUT_PULLUP);
  }
  
  void quickUpdate() {
    unsigned long now = millis();
    bool newButtonState = (digitalRead(Config::BUTTON_PIN) == LOW); // LOW là đang chạm
    
    if (newButtonState != _physicalButtonState) {
      _lastDebounceTime = now;
    }
    _physicalButtonState = newButtonState;
  }
  
  void update() {
    quickUpdate();
    unsigned long now = millis();
    
    if (now - _lastDebounceTime <= Config::DEBOUNCE_TIME_MS) return;
    
    _finalState = ButtonState::IDLE; // Xóa trạng thái cũ

    // Nếu phát hiện nhấn xuống
    if (_physicalButtonState && !_lastPhysicalState) {
      if (_clickCount == 0) {
        _firstPressTime = now;
        _clickCount = 1;
      } else if (_clickCount == 1 && (now - _firstPressTime < Config::DOUBLE_CLICK_TIME_MS)) {
        // Nhấn lần 2 trong khoảng thời gian quy định -> DOUBLE CLICK
        _finalState = ButtonState::DOUBLE_CLICK;
        _clickCount = 0; 
      }
    }
    
    // Nếu nhả ra và hết thời gian chờ -> SINGLE CLICK
    if (!_physicalButtonState && _clickCount == 1 && (now - _firstPressTime >= Config::DOUBLE_CLICK_TIME_MS)) {
      _finalState = ButtonState::SINGLE_CLICK;
      _clickCount = 0; 
    }

    _lastPhysicalState = _physicalButtonState;
  }
  
  ButtonState getButtonState() {
    return _finalState;
  }

  static InputManager& getInstance() {
    static InputManager instance;
    return instance;
  }
};

// ===== HỆ THỐNG ĐIỀU KHIỂN CHÍNH (APP CONTROLLER) =====
class AppController {
private:

  VideoInfo* _lastVideo = nullptr;

  AppMode _currentMode = AppMode::MOCHI;
  AppMode _previousMode = AppMode::MOCHI;
  
  // Dữ liệu
  std::vector<VideoInfo*> _mochiVideos;
  std::vector<VideoInfo*> _galleryMedia; 
  VideoInfo* _dizzyVideo;
  
  uint8_t _mochiIdx = 0;
  uint8_t _galleryIdx = 0;
  uint16_t _currentFrame = 0;
  unsigned long _lastFrameTime = 0;
  
public:
  AppController() {
    // 1. Chế độ Mochi
    _mochiVideos.push_back(&full1);
    _mochiVideos.push_back(&xoadau1);
    
    // 2. Chế độ Gia Đình (bao gồm cả video và ảnh)

    _galleryMedia.push_back(&BanhKem);
    _galleryMedia.push_back(&videoGiaDinh);
    _galleryMedia.push_back(&videoMacIa);
    _galleryMedia.push_back(&Anh2ChiEm);
    _galleryMedia.push_back(&Anh2Meo);
    _galleryMedia.push_back(&Anh3MeCon);
    _galleryMedia.push_back(&AnhChaMe);
    _galleryMedia.push_back(&AnhChiChi);
    _galleryMedia.push_back(&AnhMeoDauDau);
    _galleryMedia.push_back(&Ngoi);
    _galleryMedia.push_back(&Meo2);

    
    // 3. Chóng mặt
    _dizzyVideo = &chongmat1;
  }
  
  void init() {
    BuzzerManager::init();
    BuzzerManager::playStartup();
    switchToMode(AppMode::MOCHI);
  }
  
  void update() {
    // ƯU TIÊN 1: Phát hiện lắc
    if (MPU6050Manager::getInstance().isShakeDetected()) {
      if (_currentMode != AppMode::DIZZY) {
        _previousMode = _currentMode; // Lưu lại chế độ đang chạy
        switchToMode(AppMode::DIZZY);
        BuzzerManager::playDizzy(); 
      }
    }

    // ƯU TIÊN 2: Nút bấm (bỏ qua nút bấm nếu đang chóng mặt)
    ButtonState btn = InputManager::getInstance().getButtonState();
    if (btn != ButtonState::IDLE && _currentMode != AppMode::DIZZY) {
        
      if (btn == ButtonState::SINGLE_CLICK) {
        BuzzerManager::playBeep(); // Chạm 1 lần -> kêu bíp
        
        if (_currentMode == AppMode::MOCHI) {
          _mochiIdx = (_mochiIdx + 1) % _mochiVideos.size();
          _currentFrame = 0;
        } else if (_currentMode == AppMode::GALLERY) {
          _galleryIdx = (_galleryIdx + 1) % _galleryMedia.size();
          _currentFrame = 0;
        }
      } 
      else if (btn == ButtonState::DOUBLE_CLICK) {
        BuzzerManager::playBeep(); // Chạm 2 lần
        
        if (_currentMode == AppMode::MOCHI) {
          switchToMode(AppMode::GALLERY);
        } else if (_currentMode == AppMode::GALLERY) {
          switchToMode(AppMode::MOCHI);
        }
      }
    }

    // ƯU TIÊN 3: Chạy hình ảnh/video ra màn hình
    unsigned long now = millis();
    if (now - _lastFrameTime >= Config::FRAME_DELAY_MS) {
      _lastFrameTime = now;
      
      VideoInfo* vid = nullptr;
      if (_currentMode == AppMode::MOCHI) vid = _mochiVideos[_mochiIdx];
      else if (_currentMode == AppMode::GALLERY) vid = _galleryMedia[_galleryIdx];
      else if (_currentMode == AppMode::DIZZY) vid = _dizzyVideo;

        // 🔥 phát nhạc khi đổi sang ảnh bánh kem
      if (vid != nullptr) {

        // 🔥 chỉ trigger khi đổi ảnh
        if (vid != _lastVideo) {

          if (_currentMode == AppMode::GALLERY && vid == &BanhKem) {
            BuzzerManager::startBirthday(); // 🎵 bắt đầu nhạc
          } else {
            BuzzerManager::stop(); // 🔇 rời khỏi là tắt ngay
          }

          _lastVideo = vid;
        }

        bool isGallery = (_currentMode == AppMode::GALLERY);

        DisplayManager::getInstance().drawVideoFrame(
          vid,
          _currentFrame,
          isGallery
        );

        _currentFrame++;

        if (_currentFrame >= vid->num_frames) {
          if (_currentMode == AppMode::DIZZY) {
            switchToMode(_previousMode);
          } else {
            _currentFrame = 0;
          }
        }
      }
    }
  }

private:
  void switchToMode(AppMode newMode) {
    _currentMode = newMode;
    _currentFrame = 0;
    
    // Đảo hệ màu BGR/RGB tự động cho Chế độ Gia Đình để không bị ám xanh
  }

public:
  static AppController& getInstance() {
    static AppController instance;
    return instance;
  }
};

// ===== PROGRAM ENTRY POINTS =====
void setup() {
  Serial.begin(115200);
  
  DisplayManager::getInstance().init();
  InputManager::getInstance().init();
  MPU6050Manager::getInstance().init();
  
  AppController::getInstance().init();
}

void loop() {
  BuzzerManager::update();
  InputManager::getInstance().update();
  MPU6050Manager::getInstance().update();
  AppController::getInstance().update();
}