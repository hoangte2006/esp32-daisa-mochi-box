#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>        // ThÆ° viá»‡n I2C cho MPU6050

// ===== CONFIG =====
namespace Config {
  // Hiá»ƒn thá»‹
  constexpr uint8_t DISPLAY_ROTATION = 0;  // Äiá»u chá»‰nh rotation cho ST7789 1.3"
  constexpr uint8_t FRAME_DELAY_MS = 100;
  
  // GPIO vĂ  cáº£m biáº¿n
  constexpr uint8_t BUTTON_PIN = 1;
  constexpr uint8_t DEBOUNCE_TIME_MS = 15;       // Giáº£m Ä‘á»ƒ pháº£n á»©ng nhanh hÆ¡n
  constexpr uint16_t HOLDING_TIME_MS = 400;
  
  // ThĂªm cáº¥u hĂ¬nh cho viá»‡c tĂ¡ch biá»‡t input processing
  constexpr bool PRIORITIZE_INPUT = true;          // Æ¯u tiĂªn xá»­ lĂ½ Ä‘áº§u vĂ o
  constexpr unsigned long INPUT_CHECK_INTERVAL = 5; // Kiá»ƒm tra input thÆ°á»ng xuyĂªn hÆ¡n
  
  // Audio
  constexpr uint8_t AUDIO_VOLUME = 28; // Ă‚m lÆ°á»£ng (0-30)
  
  // Cáº¥u hĂ¬nh cho MPU6050
  constexpr uint8_t SDA_PIN = 8;          // ChĂ¢n SDA cho I2C
  constexpr uint8_t SCL_PIN = 9;          // ChĂ¢n SCL cho I2C
  constexpr uint8_t MPU6050_I2C_ADDR = 0x68; // Äá»‹a chá»‰ I2C cá»§a MPU6050
  constexpr float SHAKE_THRESHOLD = 1.2;     // NgÆ°á»¡ng phĂ¡t hiá»‡n shake (g)
  constexpr unsigned long SHAKE_DETECTION_TIME = 1000; // Thá»i gian phĂ¡t hiá»‡n shake (ms)
  constexpr unsigned long SHAKE_COOLDOWN_TIME = 1000;  // Thá»i gian chá» trÆ°á»›c khi cĂ³ thá»ƒ phĂ¡t hiá»‡n shake tiáº¿p theo
}

// ===== CĂC KIá»‚U Dá»® LIá»†U =====
typedef struct _VideoInfo {
  const uint8_t* const* frames;
  const uint16_t* frames_size;
  uint16_t num_frames;
  uint8_t audio_idx;
} VideoInfo;

// ===== KHAI BĂO VIDEOS =====
// Táº¡m thá»i comment cĂ¡c video khĂ´ng cĂ³
// #include "video01.h"
// #include "video02.h"
// #include "video03.h"
// #include "video04.h"
// #include "video05.h"
// #include "video06.h"
// #include "video07.h"
// #include "video08.h"
// #include "video09.h"
// #include "video10.h"
// #include "video11.h"
// #include "video12.h"
// #include "video13.h"
// #include "video14.h"
// #include "video15.h"
// #include "video16.h"
// #include "video17.h"
// #include "video18.h"

#include "Anh2ChiEm.h"
#include "Anh2Meo.h"
#include "Anh3MeCon.h"
#include "AnhChaMe.h"
#include "AnhChiChi.h"
#include "AnhMeoDauDau.h"
#include "videoGiaDinh.h"
#include "videoMacIa.h"

#include "full1.h"
#include "chongmat1.h"
#include "xoadau1.h"

enum class AppMode {
  MOCHI,
  GALLERY
};

// ===== BUTTON STATE MACHINE =====
enum class ButtonState {
  IDLE,           // KhĂ´ng cĂ³ nĂºt nháº¥n
  PRESSED,        // NĂºt vá»«a Ä‘Æ°á»£c nháº¥n, Ä‘ang chá» xem lĂ  nháº¥n thÆ°á»ng hay giá»¯
  HELD,           // NĂºt Ä‘ang Ä‘Æ°á»£c giá»¯
  RELEASED_SHORT, // NĂºt vá»«a Ä‘Æ°á»£c nháº£ sau khi nháº¥n ngáº¯n
  RELEASED_HOLD   // NĂºt vá»«a Ä‘Æ°á»£c nháº£ sau khi giá»¯
};

// ===== PLAYER MODE =====
enum class PlayerMode {
  STOPPED,        // Cháº¿ Ä‘á»™ dá»«ng (mĂ n hĂ¬nh Ä‘en)
  PLAYING,        // Cháº¿ Ä‘á»™ phĂ¡t video vĂ  audio
  PAUSED          // Cháº¿ Ä‘á»™ táº¡m dá»«ng (giá»¯ mĂ n hĂ¬nh hiá»‡n táº¡i, khĂ´ng phĂ¡t Ă¢m thanh)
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
  unsigned long _lastShakeTime = 0; // Thá»i gian cá»§a láº§n shake cuá»‘i cĂ¹ng
  
  // Bá»™ lá»c Ä‘á»ƒ tĂ­nh gia tá»‘c tuyá»‡t Ä‘á»‘i
  float _lastMagnitude = 1.0; // Khá»Ÿi táº¡o vá»›i 1g (trá»ng lá»±c)
  int _shakeCount = 0; // Äáº¿m sá»‘ láº§n shake trong khoáº£ng thá»i gian
  unsigned long _shakeWindowStart = 0; // Thá»i Ä‘iá»ƒm báº¯t Ä‘áº§u cá»­a sá»• phĂ¡t hiá»‡n shake
  
public:
  MPU6050Manager() {}
  
  void init() {
    // Khá»Ÿi táº¡o I2C
    Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
    
    // Kiá»ƒm tra káº¿t ná»‘i vá»›i MPU6050
    Wire.beginTransmission(_i2cAddress);
    uint8_t error = Wire.endTransmission();
    
    if (error == 0) {
      // ÄĂ¡nh thá»©c MPU6050 (thoĂ¡t khá»i cháº¿ Ä‘á»™ sleep)
      writeRegister(0x6B, 0x00);
      
      // Cáº¥u hĂ¬nh accelerometer range Â±2g
      writeRegister(0x1C, 0x00);
      
      // Cáº¥u hĂ¬nh Low Pass Filter
      writeRegister(0x1A, 0x03);
      
      delay(100);
      _initialized = true;
      Serial.println("MPU6050 initialized successfully");
    } else {
      Serial.printf("Failed to initialize MPU6050, error: %d\n", error);
    }
  }
  
  void update() {
    if (!_initialized) {
      return;
    }
    
    unsigned long currentTime = millis();
    
    // Äá»c dá»¯ liá»‡u má»—i 20ms
    if (currentTime - _lastReadTime >= 20) {
      _lastReadTime = currentTime;
      
      // Äá»c dá»¯ liá»‡u accelerometer
      readAccelData();
      
      // TĂ­nh Ä‘á»™ lá»›n gia tá»‘c tá»•ng
      float magnitude = sqrt(_accelX * _accelX + _accelY * _accelY + _accelZ * _accelZ);
      
      // TĂ­nh sá»± thay Ä‘á»•i gia tá»‘c (phĂ¡t hiá»‡n shake)
      float deltaAccel = abs(magnitude - _lastMagnitude);
      _lastMagnitude = magnitude;
      
      // Kiá»ƒm tra cooldown period
      if (currentTime - _lastShakeTime < Config::SHAKE_COOLDOWN_TIME) {
        return; // Váº«n trong thá»i gian chá»
      }
      
      // PhĂ¡t hiá»‡n shake náº¿u thay Ä‘á»•i gia tá»‘c vÆ°á»£t ngÆ°á»¡ng
      if (deltaAccel > Config::SHAKE_THRESHOLD) {
        // Náº¿u chÆ°a cĂ³ cá»­a sá»• shake nĂ o, báº¯t Ä‘áº§u cá»­a sá»• má»›i
        if (_shakeCount == 0) {
          _shakeWindowStart = currentTime;
        }
        
        _shakeCount++;
        Serial.printf("Shake event %d! Delta: %.2f g\n", _shakeCount, deltaAccel);
        
        // Kiá»ƒm tra náº¿u cĂ³ Ä‘á»§ shake trong khoáº£ng thá»i gian quy Ä‘á»‹nh
        if (_shakeCount >= 3 && (currentTime - _shakeWindowStart) <= Config::SHAKE_DETECTION_TIME) {
          if (!_shakeDetected) {
            _shakeDetected = true;
            _lastShakeTime = currentTime;
            Serial.printf("STRONG SHAKE DETECTED! %d shakes in %lu ms\n", 
                         _shakeCount, currentTime - _shakeWindowStart);
          }
        }
      }
      
      // Reset cá»­a sá»• shake náº¿u quĂ¡ thá»i gian quy Ä‘á»‹nh
      if (_shakeCount > 0 && (currentTime - _shakeWindowStart) > Config::SHAKE_DETECTION_TIME) {
        _shakeCount = 0;
        Serial.println("Shake window reset");
      }
    }
  }
  
  bool isShakeDetected() {
    bool detected = _shakeDetected;
    if (detected) {
      _shakeDetected = false; // Reset sau khi Ä‘á»c
    }
    return detected;
  }
  
  void getAcceleration(float &x, float &y, float &z) {
    x = _accelX;
    y = _accelY;
    z = _accelZ;
  }
  
private:
  void writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(_i2cAddress);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
  }
  
  uint8_t readRegister(uint8_t reg) {
    Wire.beginTransmission(_i2cAddress);
    Wire.write(reg);
    Wire.endTransmission(false);
    Wire.requestFrom(_i2cAddress, (uint8_t)1);
    return Wire.read();
  }
  
  void readAccelData() {
    Wire.beginTransmission(_i2cAddress);
    Wire.write(0x3B); // ACCEL_XOUT_H register
    Wire.endTransmission(false);
    Wire.requestFrom(_i2cAddress, (uint8_t)6);
    
    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();
    
    // Chuyá»ƒn Ä‘á»•i sang Ä‘Æ¡n vá»‹ g (Â±2g range)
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

// Cáº¥u hĂ¬nh LovyanGFX cho ESP32-C3 vá»›i ST7735 128x160
class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;

public:
  LGFX(void)
  {
    // Cáº¥u hĂ¬nh SPI Bus
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 3;
      cfg.freq_write = 40000000;    // TÄƒng tá»‘c Ä‘á»™ SPI cho ST7789
      cfg.freq_read  = 20000000;
      cfg.spi_3wire  = true;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO; // KĂ­ch hoáº¡t DMA
      cfg.pin_sclk = 4;    // SCK (TFT_SCLK)
      cfg.pin_mosi = 6;    // SDA (TFT_MOSI)
      cfg.pin_miso = -1;   // KhĂ´ng sá»­ dá»¥ng
      cfg.pin_dc   = 3;    // DC/RS (TFT_DC)
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    // Cáº¥u hĂ¬nh Panel cho mĂ n hĂ¬nh ST7789 1.3" 240x240
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = -1;     // Sá»­ dá»¥ng CS cho á»•n Ä‘á»‹nh hÆ¡n
      cfg.pin_rst          = 10;    // RST (TFT_RST)
      cfg.pin_busy         = -1;
      cfg.panel_width      = 240;   // KĂ­ch thÆ°á»›c váº­t lĂ½ 240x240
      cfg.panel_height     = 240;   // KĂ­ch thÆ°á»›c váº­t lĂ½ 240x240
      cfg.offset_x         = 0;     // ST7789 1.3" thÆ°á»ng cĂ³ offset 0
      cfg.offset_y         = 0;     // ST7789 1.3" thÆ°á»ng cĂ³ offset 0
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = false;
      cfg.invert           = true;  // ST7789 thÆ°á»ng cáº§n Ä‘áº£o ngÆ°á»£c mĂ u
      cfg.rgb_order        = false;  // RGB
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true;

      _panel_instance.config(cfg);
    }

    setPanel(&_panel_instance);
  }
};

// ===== QUáº¢N LĂ HIá»‚N THá» =====
class DisplayManager {
private:
  LGFX _tft;
  
public:
  DisplayManager() : _tft() {}
  
  void init() {
    // Cáº¥u hĂ¬nh backlight lĂ  chĂ¢n GPIO 7
    pinMode(7, OUTPUT);
    digitalWrite(7, HIGH); // BLK ON
    
    _tft.init();
    _tft.setRotation(Config::DISPLAY_ROTATION);
    _tft.fillScreen(TFT_BLACK);
  }
  
  LGFX* getTft() { return &_tft; }
  
  // Äiá»u khiá»ƒn Ä‘Ă¨n ná»n mĂ n hĂ¬nh (GPIO 7)
  void setBacklight(bool on) {
    digitalWrite(7, on ? HIGH : LOW);
  }
  
  void drawFrame(const VideoInfo* video, uint16_t frameIndex) {
    const uint8_t* jpg_data = (const uint8_t*)pgm_read_ptr(&video->frames[frameIndex]);
    uint16_t jpg_size = pgm_read_word(&video->frames_size[frameIndex]);
  
    _tft.drawJpg(jpg_data, jpg_size, 0, 0);
  }
  
  static DisplayManager& getInstance() {
    static DisplayManager instance;
    return instance;
  }
};

// ===== QUáº¢N LĂ AUDIO =====
class AudioManager {
private:
  DFRobotDFPlayerMini _dfPlayer;
  HardwareSerial _dfSerial;
  bool _isPlaying = false;
  uint8_t _currentTrack = 0;
  unsigned long _lastCommandTime = 0;
  static constexpr unsigned long MIN_COMMAND_INTERVAL = 50;

public:
  AudioManager() : _dfSerial(1) {} // Sá»­ dá»¥ng HardwareSerial 1 cho ESP32-C3
  
  void init() {
    // Khá»Ÿi táº¡o Serial cho DFPlayer (RX: GPIO 21, TX: GPIO 20)
    _dfSerial.begin(9600, SERIAL_8N1, 21, 20);
    
    Serial.println("Initializing DFPlayer...");
    if (!_dfPlayer.begin(_dfSerial)) {
      Serial.println("Failed to initialize DFPlayer!");
    } else {
      Serial.println("DFPlayer Mini initialized!");
      _dfPlayer.setTimeOut(500);
      _dfPlayer.volume(Config::AUDIO_VOLUME);
      _dfPlayer.EQ(DFPLAYER_EQ_NORMAL);
    }
  }
  
  void play(uint8_t trackNumber) {
    if (millis() - _lastCommandTime < MIN_COMMAND_INTERVAL) {
      delay(MIN_COMMAND_INTERVAL);
    }
    
    // Dá»«ng audio hiá»‡n táº¡i trÆ°á»›c khi phĂ¡t má»›i
    if (_isPlaying) {
      _dfPlayer.stop();
      delay(50);
    }
    _dfPlayer.play(trackNumber);
    _currentTrack = trackNumber;
    _isPlaying = true;
    _lastCommandTime = millis();
    
    Serial.printf("Playing audio track: %d\n", trackNumber);
  }
  
  void stop() {
    if (!_isPlaying) {
      return;
    }
    
    if (millis() - _lastCommandTime < MIN_COMMAND_INTERVAL) {
      delay(MIN_COMMAND_INTERVAL);
    }
    
    _dfPlayer.stop();
    _isPlaying = false;
    _lastCommandTime = millis();
  }
  
  static AudioManager& getInstance() {
    static AudioManager instance;
    return instance;
  }
};

// ===== INPUT MANAGER =====
class InputManager {
private:

  unsigned long _lastClickTime = 0;
  int _clickCount = 0;
  bool _doubleClick = false;

  ButtonState _buttonState = ButtonState::IDLE;
  unsigned long _buttonPressTime = 0;
  unsigned long _lastButtonReleaseTime = 0;
  int _lastReading = HIGH;
  unsigned long _lastDebounceTime = 0;
  unsigned long _lastUpdateTime = 0;
  
  // Tráº¡ng thĂ¡i nĂºt váº­t lĂ½
  bool _physicalButtonState = false; // LOW (nháº¥n) = true, HIGH (nháº£) = false
  
public:
  void init() {
    pinMode(Config::BUTTON_PIN, INPUT_PULLUP);
    _lastUpdateTime = millis();
  }
  
  // Cáº­p nháº­t nhanh - chá»‰ Ä‘á»c tráº¡ng thĂ¡i nĂºt
  void quickUpdate() {
    unsigned long now = millis();
    if (now - _lastUpdateTime >= Config::INPUT_CHECK_INTERVAL) {
      _lastUpdateTime = now;
      
      // Äá»c tráº¡ng thĂ¡i nĂºt váº­t lĂ½ (Ä‘áº£o ngÆ°á»£c vĂ¬ INPUT_PULLUP)
      bool newButtonState = (digitalRead(Config::BUTTON_PIN) == LOW);
      
      // Náº¿u tráº¡ng thĂ¡i thay Ä‘á»•i, cáº­p nháº­t thá»i gian debounce
      if (newButtonState != _physicalButtonState) {
        _lastDebounceTime = now;
      }
      _physicalButtonState = newButtonState;
    }
  }
  
  // Cáº­p nháº­t Ä‘áº§y Ä‘á»§ - xá»­ lĂ½ state machine
  void update() {
    quickUpdate(); // Äáº£m báº£o cĂ³ dá»¯ liá»‡u má»›i nháº¥t
    processButton();
    // ÄĂ£ loáº¡i bá» pháº§n updateDoubleClickState()
  }
  
  ButtonState getButtonState() {
    ButtonState currentState = _buttonState;
    
    // Reset transient states
    if (_buttonState == ButtonState::RELEASED_SHORT || _buttonState == ButtonState::RELEASED_HOLD) {
      _buttonState = ButtonState::IDLE;
    }
    
    return currentState;
  }

private:
  // Xá»­ lĂ½ tráº¡ng thĂ¡i nĂºt dá»±a trĂªn _physicalButtonState
  void processButton() {
    unsigned long now = millis();
    
    // Chá»‰ xá»­ lĂ½ sau khi vÆ°á»£t qua thá»i gian debounce
    if (now - _lastDebounceTime <= Config::DEBOUNCE_TIME_MS) {
      return;
    }
    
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

    // Xá»­ lĂ½ tráº¡ng thĂ¡i nĂºt dá»±a trĂªn _physicalButtonState
    if (_physicalButtonState) {  // NĂºt Ä‘ang Ä‘Æ°á»£c nháº¥n
      if (_buttonState == ButtonState::IDLE) {
        _buttonState = ButtonState::PRESSED;
        _buttonPressTime = now;
        Serial.println("Button pressed");
      }
      else if (_buttonState == ButtonState::PRESSED && 
               now - _buttonPressTime >= Config::HOLDING_TIME_MS) {
        _buttonState = ButtonState::HELD;
        Serial.println("Button hold detected");
      }
    }
    else {  // NĂºt Ä‘ang Ä‘Æ°á»£c nháº£
      if (_buttonState == ButtonState::PRESSED) {
        if (now - _buttonPressTime < Config::HOLDING_TIME_MS) {
          _buttonState = ButtonState::RELEASED_SHORT;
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
          _lastButtonReleaseTime = now;
          Serial.println("Button released (short press)");
        } else {
          _buttonState = ButtonState::RELEASED_HOLD;
          _lastButtonReleaseTime = now;
          Serial.println("Button released (after hold)");
        }
      }
      else if (_buttonState == ButtonState::HELD) {
        _buttonState = ButtonState::RELEASED_HOLD;
        _lastButtonReleaseTime = now;
        Serial.println("Button released (after hold)");
      }
    }
  }
  
  // ÄĂ£ loáº¡i bá» phÆ°Æ¡ng thá»©c updateDoubleClickState()

public:
  static InputManager& getInstance() {
    static InputManager instance;
    return instance;
  }
};

bool isDoubleClick() {
  if (_doubleClick) {
    _doubleClick = false;
    return true;
  }
  return false;
}

// ===== VIDEO PLAYER =====
class VideoPlayer {
private:

  AppMode _appMode = AppMode::MOCHI;

  std::vector<VideoInfo*> _galleryVideos;
  uint8_t _galleryIndex = 0;

  std::vector<VideoInfo*> _videos;
  uint8_t _currentIndex = 0;
  uint16_t _currentFrame = 0;
  PlayerMode _currentMode = PlayerMode::STOPPED; // Báº¯t Ä‘áº§u á»Ÿ cháº¿ Ä‘á»™ dá»«ng
  unsigned long _lastFrameTime = 0;
  bool _playingSpecialVideo = false; // Flag Ä‘á»ƒ theo dĂµi video Ä‘áº·c biá»‡t
  uint16_t _savedFrame = 0; // LÆ°u vá»‹ trĂ­ frame khi bá»‹ ngáº¯t quĂ£ng
  bool _playingButtonHoldVideo = false; // Flag Ä‘á»ƒ theo dĂµi video button hold
  
public:
  VideoPlayer() {
    // Sá»­ dá»¥ng full1 (video chĂ­nh), chongmat1 (video shake), vĂ  xoadau1 (video button hold)
    _videos = {
      &full1,      // Index 0: Video chĂ­nh
      &chongmat1,  // Index 1: Video shake
      &xoadau1     // Index 2: Video button hold
    };

    _galleryVideos = {
      &Anh2ChiEm,
      &Anh2Meo,
      &Anh3MeCon,
      &AnhChaMe,
      &AnhChiChi,
      &AnhMeoDauDau,
      &videoGiaDinh,
      &videoMacIa
    };
    // Báº¯t Ä‘áº§u vá»›i video Ä‘áº§u tiĂªn
    _currentIndex = 0;
    
    Serial.printf("Loaded %d video files\n", _videos.size());
    for(int i = 0; i < _videos.size(); i++) {
      Serial.printf("Video %d: %d frames, audio track %d\n", 
                   i, _videos[i]->num_frames, _videos[i]->audio_idx);
    }
  }
  
  void init() {
    // Khá»Ÿi táº¡o vá»›i mĂ n hĂ¬nh Ä‘en, sau Ä‘Ă³ tá»± Ä‘á»™ng báº¯t Ä‘áº§u phĂ¡t video
    DisplayManager::getInstance().getTft()->fillScreen(TFT_BLACK);
    
    // Tá»± Ä‘á»™ng báº¯t Ä‘áº§u phĂ¡t video ngay khi khá»Ÿi Ä‘á»™ng, khĂ´ng cáº§n nháº¥n nĂºt
    _currentMode = PlayerMode::PLAYING;
    _currentIndex = 0; // Báº¯t Ä‘áº§u vá»›i video17 (bĂ¬nh thÆ°á»ng)
    _currentFrame = 0;
    _lastFrameTime = millis();
    DisplayManager::getInstance().setBacklight(true); // Báº­t Ä‘Ă¨n ná»n
    playCurrentAudio(); // PhĂ¡t audio náº¿u cĂ³
    
    Serial.println("Player initialized and automatically started playback");
  }
  
  void update() {
    // Äáº£m báº£o luĂ´n cáº­p nháº­t nhanh Ä‘áº§u vĂ o trÆ°á»›c khi lĂ m báº¥t cá»© viá»‡c gĂ¬ khĂ¡c
    InputManager::getInstance().quickUpdate();
    
    // Kiá»ƒm tra shake detection tá»« MPU6050 (Æ°u tiĂªn cao nháº¥t)
    handleShakeDetection();
    
    // Xá»­ lĂ½ button input (Æ°u tiĂªn tháº¥p hÆ¡n shake)
    handleButtonInput();
    
    // Chá»‰ cáº­p nháº­t frame náº¿u Ä‘ang á»Ÿ cháº¿ Ä‘á»™ PLAYING
    if (_currentMode == PlayerMode::PLAYING) {
      unsigned long currentTime = millis();
      
      if (currentTime - _lastFrameTime >= Config::FRAME_DELAY_MS) {
        _lastFrameTime = currentTime;
        
        // Hiá»ƒn thá»‹ frame hiá»‡n táº¡i
        DisplayManager::getInstance().drawFrame(getCurrentVideo(), _currentFrame);
        
        // TÄƒng chá»‰ sá»‘ frame
        _currentFrame++;
        if (_currentFrame >= getCurrentVideo()->num_frames) {
          // Khi video káº¿t thĂºc
          if (_playingSpecialVideo) {
            // Náº¿u Ä‘ang phĂ¡t video Ä‘áº·c biá»‡t (chongmat1), quay láº¡i video chĂ­nh
            _playingSpecialVideo = false;
            _currentIndex = 0; // Quay láº¡i full1
            _currentFrame = _savedFrame; // Quay láº¡i vá»‹ trĂ­ frame Ä‘Ă£ lÆ°u
            playCurrentAudio();
            Serial.printf("Video chongmat1 káº¿t thĂºc, quay láº¡i video full1 táº¡i frame %d\n", _savedFrame);
          } else if (_playingButtonHoldVideo) {
            // Náº¿u Ä‘ang phĂ¡t video button hold (xoadau1), loop láº¡i video nĂ y
            _currentFrame = 0;
            playCurrentAudio();
            Serial.println("Video xoadau1 loop láº¡i");
          } else {
            // Náº¿u Ä‘ang phĂ¡t video chĂ­nh, loop láº¡i tá»« Ä‘áº§u
            _currentFrame = 0;
            playCurrentAudio();
          }
        }
        
        // Cáº­p nháº­t nhanh input sau khi váº½ frame
        InputManager::getInstance().quickUpdate();
      }
    }
  }
  
private:
  // Xá»­ lĂ½ phĂ¡t hiá»‡n shake (Æ°u tiĂªn cao nháº¥t)
  void handleShakeDetection() {
    if (MPU6050Manager::getInstance().isShakeDetected()) {
      // Shake cĂ³ Æ°u tiĂªn cao nháº¥t - cĂ³ thá»ƒ ngáº¯t cáº£ video button hold
      if (!_playingSpecialVideo && _currentMode == PlayerMode::PLAYING) {
        // LÆ°u vá»‹ trĂ­ frame hiá»‡n táº¡i
        if (_playingButtonHoldVideo) {
          // Náº¿u Ä‘ang phĂ¡t video button hold, váº«n lÆ°u frame cá»§a video chĂ­nh
          // (frame Ä‘Ă£ Ä‘Æ°á»£c lÆ°u khi báº¯t Ä‘áº§u button hold)
          Serial.println("Shake ngáº¯t video button hold");
        } else {
          // Náº¿u Ä‘ang phĂ¡t video chĂ­nh, lÆ°u frame hiá»‡n táº¡i
          _savedFrame = _currentFrame;
        }
        
        // Táº¯t flag button hold náº¿u Ä‘ang báº­t vĂ  chuyá»ƒn sang shake
        _playingButtonHoldVideo = false;
        _playingSpecialVideo = true;
        _currentIndex = 1; // Chuyá»ƒn sang chongmat1
        _currentFrame = 0;
        playCurrentAudio();
        Serial.printf("Shake detected! LÆ°u frame %d, chuyá»ƒn sang video chongmat1\n", _savedFrame);
      }
    }
  }
  
  // Xá»­ lĂ½ button input (Æ°u tiĂªn tháº¥p hÆ¡n shake)
  void handleButtonInput() {
    auto& inputManager = InputManager::getInstance();
    ButtonState buttonState = inputManager.getButtonState();
    

      if (buttonState == ButtonState::RELEASED_SHORT) {
      if (_appMode == AppMode::GALLERY) {
        _galleryIndex++;
        if (_galleryIndex >= _galleryVideos.size()) {
          _galleryIndex = 0;
        }
        _currentFrame = 0;
        playCurrentAudio();
      }
    }

    if (inputManager.isDoubleClick()) {
      if (_appMode == AppMode::MOCHI) {
        _appMode = AppMode::GALLERY;
        _galleryIndex = 0;
        _currentFrame = 0;
        Serial.println("👉 GALLERY MODE");
      } else {
        _appMode = AppMode::MOCHI;
        _currentIndex = 0;
        _currentFrame = 0;
        Serial.println("👉 MOCHI MODE");
      }
    }

    // Xá»­ lĂ½ button hold (chá»‰ khi khĂ´ng Ä‘ang phĂ¡t video shake)
    if (buttonState == ButtonState::HELD) {
      // Chuyá»ƒn sang video xoadau1 náº¿u chÆ°a Ä‘ang phĂ¡t vĂ  khĂ´ng Ä‘ang phĂ¡t video shake
      if (!_playingButtonHoldVideo && !_playingSpecialVideo && _currentMode == PlayerMode::PLAYING) {
        // LÆ°u vá»‹ trĂ­ frame hiá»‡n táº¡i cá»§a video chĂ­nh
        _savedFrame = _currentFrame;
        
        _playingButtonHoldVideo = true;
        _currentIndex = 2; // Chuyá»ƒn sang xoadau1
        _currentFrame = 0;
        playCurrentAudio();
        Serial.printf("Button hold detected! LÆ°u frame %d, chuyá»ƒn sang video xoadau1\n", _savedFrame);
      }
    }
    
    // Xá»­ lĂ½ button release tá»« hold (chá»‰ khi khĂ´ng Ä‘ang phĂ¡t video shake)
    if (buttonState == ButtonState::RELEASED_HOLD) {
      // Quay láº¡i video chĂ­nh náº¿u Ä‘ang phĂ¡t video button hold vĂ  khĂ´ng Ä‘ang phĂ¡t video shake
      if (_playingButtonHoldVideo && !_playingSpecialVideo && _currentMode == PlayerMode::PLAYING) {
        _playingButtonHoldVideo = false;
        _currentIndex = 0; // Quay láº¡i full1
        _currentFrame = _savedFrame; // Quay láº¡i vá»‹ trĂ­ frame Ä‘Ă£ lÆ°u
        playCurrentAudio();
        Serial.printf("Button released from hold! Quay láº¡i video full1 táº¡i frame %d\n", _savedFrame);
      }
    }
  }
  
  // Xá»­ lĂ½ Ä‘áº§u vĂ o
  void handleInput() {
    auto& inputManager = InputManager::getInstance();
    ButtonState buttonState = inputManager.getButtonState();
    
    // Xá»­ lĂ½ nĂºt nháº¥n theo mĂ´ hĂ¬nh Ä‘Æ¡n giáº£n
    if (buttonState == ButtonState::RELEASED_SHORT) {
      // Xá»­ lĂ½ nháº¥n nĂºt theo mĂ´ hĂ¬nh Ä‘Æ¡n giáº£n: STOPPED -> PLAYING -> STOPPED
      switch (_currentMode) {
        case PlayerMode::STOPPED:
          // Khi Ä‘ang dá»«ng, nháº¥n nĂºt sáº½ báº¯t Ä‘áº§u phĂ¡t
          _currentMode = PlayerMode::PLAYING;
          _currentIndex = 0; // LuĂ´n báº¯t Ä‘áº§u vá»›i video17 (bĂ¬nh thÆ°á»ng)
          _currentFrame = 0; // Báº¯t Ä‘áº§u tá»« frame Ä‘áº§u tiĂªn
          _lastFrameTime = millis(); // Reset thá»i gian Ä‘á»ƒ phĂ¡t ngay láº­p tá»©c
          DisplayManager::getInstance().setBacklight(true); // Báº­t Ä‘Ă¨n ná»n
          playCurrentAudio(); // PhĂ¡t audio náº¿u cĂ³
          Serial.println("Báº¯t Ä‘áº§u phĂ¡t video");
          break;
          
        case PlayerMode::PLAYING:
          // Khi Ä‘ang phĂ¡t, nháº¥n nĂºt sáº½ dá»«ng láº¡i
          _currentMode = PlayerMode::STOPPED;
          AudioManager::getInstance().stop(); // Dá»«ng audio
          clearScreen(); // XĂ³a mĂ n hĂ¬nh vá» mĂ u Ä‘en
          Serial.println("Dá»«ng phĂ¡t video");
          break;
          
        case PlayerMode::PAUSED:
          // TrÆ°á»ng há»£p dá»± phĂ²ng, náº¿u sau nĂ y cáº§n thĂªm cháº¿ Ä‘á»™ pause
          _currentMode = PlayerMode::STOPPED;
          clearScreen();
          Serial.println("Dá»«ng phĂ¡t video");
          break;
      }
    }
  }
  
  // PhĂ¡t audio cho video hiá»‡n táº¡i
  void playCurrentAudio() {
    uint8_t audioTrack = getCurrentVideo()->audio_idx;
    // Chá»‰ phĂ¡t audio náº¿u audio_idx khĂ¡c 0
    if (audioTrack != 0) {
      AudioManager::getInstance().play(audioTrack);
    } else {
      // Náº¿u audio_idx = 0, dá»«ng audio Ä‘ang phĂ¡t (náº¿u cĂ³)
      AudioManager::getInstance().stop();
      Serial.println("KhĂ´ng cĂ³ audio Ä‘á»ƒ phĂ¡t (audio_idx = 0)");
    }
  }
  
  // Láº¥y video hiá»‡n táº¡i
VideoInfo* getCurrentVideo() const {
  if (_appMode == AppMode::MOCHI) {
    return _videos[_currentIndex];
  } else {
    return _galleryVideos[_galleryIndex];
  }
}
  
  // XĂ³a mĂ n hĂ¬nh vá» mĂ u Ä‘en vĂ  táº¯t Ä‘Ă¨n ná»n
  void clearScreen() {
    DisplayManager::getInstance().getTft()->fillScreen(TFT_BLACK);
    DisplayManager::getInstance().setBacklight(false); // Táº¯t backlight khi mĂ n hĂ¬nh Ä‘en
  }


public:
  static VideoPlayer& getInstance() {
    static VideoPlayer instance;
    return instance;
  }
};

// ===== PROGRAM ENTRY POINTS =====
void setup() {
  Serial.begin(115200);
  Serial.println("Initializing...");
  
  // ThĂªm mĂ£ debug cho mĂ n hĂ¬nh
  Serial.println("Initializing display...");
  DisplayManager::getInstance().init();
  
  LGFX* tft = DisplayManager::getInstance().getTft();
  Serial.printf("Display initialized: %dx%d pixels\n", tft->width(), tft->height());
  
  AudioManager::getInstance().init();
  InputManager::getInstance().init();
  VideoPlayer::getInstance().init();
  
  // Khá»Ÿi táº¡o MPU6050 cho phĂ¡t hiá»‡n shake
  MPU6050Manager::getInstance().init();
  
  Serial.println("Initialization complete - system ready in STOPPED mode");  
}

void loop() {
  // Váº«n giá»¯ láº¡i viá»‡c cáº­p nháº­t Ä‘áº§u vĂ o Ä‘á»ƒ cĂ¡c pháº§n khĂ¡c cá»§a code hoáº¡t Ä‘á»™ng bĂ¬nh thÆ°á»ng
  InputManager::getInstance().quickUpdate();
  InputManager::getInstance().update();

  // Cáº­p nháº­t MPU6050 Ä‘á»ƒ phĂ¡t hiá»‡n shake
  MPU6050Manager::getInstance().update();

  // Cáº­p nháº­t video player (bao gá»“m xá»­ lĂ½ shake detection)
  VideoPlayer::getInstance().update();
}