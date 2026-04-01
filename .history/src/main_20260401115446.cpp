#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>        // ThÆ° viá»‡n I2C cho MPU6050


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
  constexpr uint16_t HOLDING_TIME_MS = 400;
  constexpr uint16_t DOUBLE_CLICK_TIME_MS = 250; // Thời gian chờ nhấn đúp
  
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

typedef struct _ImageInfo {
  const uint8_t* data;
  uint32_t size;
} ImageInfo;

// ===== KHAI BÁO VIDEOS & IMAGES =====
// 1. Video Mochi và Chóng mặt
#include "full1.h"
#include "chongmat1.h"
#include "xoadau1.h"

// 2. Ảnh Gia Đình

#include "videoGiaDinh.h"
#include "videoMacIa.h"
#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"
#include "AnhMeoDauDau.h"

// ===== BUTTON STATE MACHINE =====
enum class ButtonState {
  IDLE,
  SINGLE_CLICK,   // Nhấn 1 lần
  DOUBLE_CLICK,   // Nhấn 2 lần
  HELD,           // Giữ nút
  RELEASED_HOLD   // Nhả nút sau khi giữ
};

// ===== APP MODES =====
enum class AppMode {
  MOCHI,      // Chế độ hiện mặt Mochi (Video)
  GALLERY,    // Chế độ xem ảnh tĩnh
  DIZZY       // Chế độ chóng mặt (Ưu tiên cao)
};

// ===== QUẢN LÝ CÒI XUNG =====
class BuzzerManager {
public:
  static void init() {
    pinMode(Config::BUZZER_PIN, OUTPUT);
    digitalWrite(Config::BUZZER_PIN, LOW);
  }

  static void playStartup() {
    // Tiếng vui nhộn khởi động
    tone(Config::BUZZER_PIN, 1000, 100); delay(150);
    tone(Config::BUZZER_PIN, 1500, 100); delay(150);
    tone(Config::BUZZER_PIN, 2000, 200);
  }

  static void playBeep() {
    // Tiếng bíp nhỏ khi bấm chuyển
    tone(Config::BUZZER_PIN, 2500, 50);
  }

  static void playDizzy() {
    // Tiếng mô tả chóng mặt (Báo động nhỏ)
    tone(Config::BUZZER_PIN, 800, 300); delay(350);
    tone(Config::BUZZER_PIN, 600, 300);
  }
};

// ===== MPU6050 SHAKE DETECTION MANAGER =====
class MPU6050Manager {
private:
  bool _initialized = false;
  uint8_t _i2cAddress = Config::MPU6050_I2C_ADDR;
  unsigned long _lastReadTime = 0;
  float _accelX = 0, _accelY = 0, _accelZ = 0;
  bool _shakeDetected = false;
  unsigned long _shakeStartTime = 0;
  unsigned long _lastShakeTime = 0;
  float _lastMagnitude = 1.0; 
  int _shakeCount = 0; 
  unsigned long _shakeWindowStart = 0; 
  
public:
  MPU6050Manager() {}
  
  void init() {
    Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
    Wire.beginTransmission(_i2cAddress);
    uint8_t error = Wire.endTransmission();
    
    if (error == 0) {
      writeRegister(0x6B, 0x00);
      writeRegister(0x1C, 0x00);
      writeRegister(0x1A, 0x03);
      delay(100);
      _initialized = true;
      Serial.println("MPU6050 initialized successfully");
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
      
      // Giữ nguyên false (hoặc giá trị cũ của bạn) để video Mochi màu hiển thị đẹp như bình thường
      cfg.rgb_order        = false; 
      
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
  
  LGFX* getTft() { return &_tft; }

  // HÀM QUAN TRỌNG ĐỂ SỬA LỖI MÀU: Tự động đổi hệ màu khi xem Ảnh tĩnh
  void setDynamicColorSwap(bool isGalleryMode) {
    auto panel = _tft.getPanel();
    auto cfg = panel->config();
    // Ảnh bị ám xanh -> Bật đảo màu (true). Mochi bình thường -> Giữ gốc (false).
    cfg.rgb_order = isGalleryMode ? true : false; 
    panel->config(cfg);
  }
  
  void setBacklight(bool on) {
    digitalWrite(7, on ? HIGH : LOW);
  }
  
  void drawVideoFrame(const VideoInfo* video, uint16_t frameIndex) {
    const uint8_t* jpg_data = (const uint8_t*)pgm_read_ptr(&video->frames[frameIndex]);
    uint16_t jpg_size = pgm_read_word(&video->frames_size[frameIndex]);
    _tft.drawJpg(jpg_data, jpg_size, 0, 0);
  }

  void drawImage(const ImageInfo* image) {
    _tft.drawJpg(image->data, image->size, 0, 0);
  }
  
  static DisplayManager& getInstance() {
    static DisplayManager instance;
    return instance;
  }
};

// ===== INPUT MANAGER =====
class InputManager {
private:
  ButtonState _finalState = ButtonState::IDLE;
  
  int _internalState = 0; 
  unsigned long _buttonPressTime = 0;
  unsigned long _lastReleaseTime = 0;
  unsigned long _lastDebounceTime = 0;
  
  bool _physicalButtonState = false; // true = Đang nhấn
  
public:
  void init() {
    pinMode(Config::BUTTON_PIN, INPUT_PULLUP);
  }
  
  void quickUpdate() {
    unsigned long now = millis();
    bool newButtonState = (digitalRead(Config::BUTTON_PIN) == LOW);
    
    if (newButtonState != _physicalButtonState) {
      _lastDebounceTime = now;
    }
    _physicalButtonState = newButtonState;
  }
  
  void update() {
    quickUpdate();
    unsigned long now = millis();
    
    if (now - _lastDebounceTime <= Config::DEBOUNCE_TIME_MS) return;
    
    // Xóa state cũ sau khi đọc
    if (_finalState == ButtonState::SINGLE_CLICK || 
        _finalState == ButtonState::DOUBLE_CLICK || 
        _finalState == ButtonState::RELEASED_HOLD) {
      _finalState = ButtonState::IDLE;
    }

    if (_physicalButtonState) {
      if (_internalState == 0) {
        _internalState = 1;
        _buttonPressTime = now;
      } else if (_internalState == 1 && (now - _buttonPressTime >= Config::HOLDING_TIME_MS)) {
        _internalState = 5; // HELD
        _finalState = ButtonState::HELD;
      } else if (_internalState == 2) { // Nhấn lần 2
        _internalState = 3;
        _buttonPressTime = now;
      }
    } else {
      if (_internalState == 1) { // Nhả lần 1 -> Đợi double click
        _internalState = 2;
        _lastReleaseTime = now;
      } else if (_internalState == 2) {
        if (now - _lastReleaseTime > Config::DOUBLE_CLICK_TIME_MS) { // Hết t/g đợi -> Chốt là Single Click
          _internalState = 0;
          _finalState = ButtonState::SINGLE_CLICK;
        }
      } else if (_internalState == 3) { // Nhả lần 2 -> Chốt là Double Click
        _internalState = 0;
        _finalState = ButtonState::DOUBLE_CLICK;
      } else if (_internalState == 5) { // Nhả sau khi Hold
        _internalState = 0;
        _finalState = ButtonState::RELEASED_HOLD;
      }
    }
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
  AppMode _currentMode = AppMode::MOCHI;
  AppMode _previousMode = AppMode::MOCHI;
  
  // Dữ liệu Video Mochi
  std::vector<VideoInfo*> _mochiVideos;
  uint8_t _currentMochiIdx = 0;
  uint16_t _currentFrame = 0;
  unsigned long _lastFrameTime = 0;
  
  // Dữ liệu Ảnh
  std::vector<ImageInfo> _galleryImages; 
  uint8_t _currentImageIdx = 0;

  // Dữ liệu Dizzy
  VideoInfo* _dizzyVideo;
  
public:
  AppController() {
    // 1. Nạp tất cả video vào chế độ MOCHI
    _mochiVideos = { &full1, &xoadau1, &videoGiaDinh, &videoMacIa }; 
    
    // Video lặp lại khi bị lắc chóng mặt
    _dizzyVideo = &chongmat1;
    
    // 2. Nạp mảng Ảnh tĩnh vào chế độ GALLERY
    // *Lưu ý: Mình gọi tên mảng data y hệt tên file. Bạn nhớ đối chiếu vào các file .h để đảm bảo đúng nhé.
    _galleryImages = {
      {Anh2ChiEm, sizeof(Anh2ChiEm)},
      {Anh2Meo, sizeof(Anh2Meo)},
      {Anh3MeCon, sizeof(Anh3MeCon)},
      {AnhChaMe, sizeof(AnhChaMe)},
      {AnhChiChi, sizeof(AnhChiChi)},
      {AnhMeoDauDau, sizeof(AnhMeoDauDau)}
    };
  }
  
  void init() {
    BuzzerManager::init();
    
    // Phát tiếng vui nhộn khi bật máy
    BuzzerManager::playStartup();
    
    switchToMode(AppMode::MOCHI);
  }
  
  void update() {
    // Xử lý Cảm biến góc rơi/lắc ưu tiên cao nhất
    if (MPU6050Manager::getInstance().isShakeDetected()) {
      if (_currentMode != AppMode::DIZZY) {
        _previousMode = _currentMode; // Lưu lại chế độ đang chạy
        switchToMode(AppMode::DIZZY);
        BuzzerManager::playDizzy(); // Còi kêu báo động chóng mặt
      }
    }

    // Xử lý nút bấm
    ButtonState btn = InputManager::getInstance().getButtonState();
    
    if (btn == ButtonState::SINGLE_CLICK) {
      BuzzerManager::playBeep(); // Bấm là kêu bíp nhỏ
      
      if (_currentMode == AppMode::MOCHI) {
        // Chuyển video Mochi tiếp theo
        _currentMochiIdx = (_currentMochiIdx + 1) % _mochiVideos.size();
        _currentFrame = 0;
      } else if (_currentMode == AppMode::GALLERY) {
        // Chuyển ảnh tĩnh tiếp theo và vẽ ngay ra màn hình
        _currentImageIdx = (_currentImageIdx + 1) % _galleryImages.size();
        DisplayManager::getInstance().drawImage(&_galleryImages[_currentImageIdx]);
      }
    } 
    else if (btn == ButtonState::DOUBLE_CLICK) {
      if (_currentMode == AppMode::MOCHI) {
        // Đúp 2 lần sang thư viện ảnh
        switchToMode(AppMode::GALLERY);
      } else if (_currentMode == AppMode::GALLERY) {
        // Đúp 2 lần về lại màn hình Mochi
        switchToMode(AppMode::MOCHI);
      }
    }

    // Xử lý vẽ hình ảnh/video ra màn hình tự động (chỉ chạy với Video)
    unsigned long now = millis();
    if (_currentMode == AppMode::MOCHI || _currentMode == AppMode::DIZZY) {
      if (now - _lastFrameTime >= Config::FRAME_DELAY_MS) {
        _lastFrameTime = now;
        
        VideoInfo* vid = (_currentMode == AppMode::DIZZY) ? _dizzyVideo : _mochiVideos[_currentMochiIdx];
        
        DisplayManager::getInstance().drawVideoFrame(vid, _currentFrame);
        _currentFrame++;
        
        if (_currentFrame >= vid->num_frames) {
          if (_currentMode == AppMode::DIZZY) {
            // Hết video chóng mặt thì quay về chế độ lúc nãy (Ảnh hoặc Mochi)
            switchToMode(_previousMode);
          } else {
            // Video Mochi thì loop lặp lại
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
    
    if (newMode == AppMode::GALLERY) {
      // Đổi hệ màu (Color Swap) để sửa lỗi màu ám xanh cho Ảnh Tĩnh
      DisplayManager::getInstance().setDynamicColorSwap(true);
      // Vẽ ngay bức ảnh đầu tiên
      DisplayManager::getInstance().drawImage(&_galleryImages[_currentImageIdx]);
    } else {
      // Trả lại hệ màu gốc cho Video Mochi
      DisplayManager::getInstance().setDynamicColorSwap(false);
    }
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
  Serial.println("Initializing system...");
  
  DisplayManager::getInstance().init();
  InputManager::getInstance().init();
  MPU6050Manager::getInstance().init();
  
  // Khởi tạo và chạy Main Controller
  AppController::getInstance().init();
  
  Serial.println("System Ready!");  
}

void loop() {
  InputManager::getInstance().update();
  MPU6050Manager::getInstance().update();
  AppController::getInstance().update();
}