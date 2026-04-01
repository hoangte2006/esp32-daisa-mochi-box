#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <vector>
#include <DFRobotDFPlayerMini.h>
#include <HardwareSerial.h>
#include <Wire.h>        // ThÆ° viá»‡n I2C cho MPU6050

// ===== CONFIG =====
namespace Config {
    constexpr uint8_t DISPLAY_ROTATION = 0; 
    constexpr uint8_t FRAME_DELAY_MS = 100;
    
    // Cảm biến chạm chân B (Latching - Chạm là giữ)
    constexpr uint8_t BUTTON_PIN = 1;
    constexpr uint16_t TAP_WINDOW_MS = 500;  // Thời gian bắt Double Tap

    constexpr uint8_t BUZZER_PIN = 20; 
    constexpr uint8_t SDA_PIN = 8;
    constexpr uint8_t SCL_PIN = 9;
    constexpr uint8_t MPU6050_I2C_ADDR = 0x68;
    constexpr float SHAKE_THRESHOLD = 1.2;
    constexpr unsigned long SHAKE_COOLDOWN_TIME = 1000;
    constexpr unsigned long SHAKE_DETECTION_TIME = 1000;
    
    constexpr uint8_t AUDIO_VOLUME = 28; 
}

// ===== CÁC KIỂU DỮ LIỆU =====
typedef struct _VideoInfo {
    const uint8_t* const* frames;
    const uint16_t* frames_size;
    uint16_t num_frames;
    uint8_t audio_idx;
} VideoInfo;

enum class SystemLayer { MOCHI_MODE, ALBUM_MODE };
enum class PlayerMode { STOPPED, PLAYING };

// ===== KHAI BÁO VIDEOS =====
#include "videoMacIa.h"
#include "videoGiaDinh.h"
#include "full1.h"
#include "chongmat1.h"
#include "xoadau1.h"

// ===== BUZZER MANAGER =====
class BuzzerManager {
public:
    void init() {
        pinMode(Config::BUZZER_PIN, OUTPUT);
        digitalWrite(Config::BUZZER_PIN, HIGH); 
    }
    void playStartup() {
        for(int i = 0; i < 3; i++) {
            tone(Config::BUZZER_PIN, 1000 + (i*200), 100); 
            delay(150);
        }
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    void playPing() {
        tone(Config::BUZZER_PIN, 2500, 50);
        delay(60);
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    void playDizzy() {
        for(int i = 0; i < 6; i++) {
            tone(Config::BUZZER_PIN, 1500 + (i*100), 30);
            delay(40);
        }
        noTone(Config::BUZZER_PIN);
        digitalWrite(Config::BUZZER_PIN, HIGH);
    }
    static BuzzerManager& getInstance() { static BuzzerManager instance; return instance; }
};

// ===== MPU6050 SHAKE DETECTION MANAGER =====
class MPU6050Manager {
private:
    bool _initialized = false;
    unsigned long _lastReadTime = 0;
    float _accelX, _accelY, _accelZ;
    float _lastMagnitude = 1.0;
    bool _shakeDetected = false;
    int _shakeCount = 0;
    unsigned long _shakeWindowStart = 0;
    unsigned long _lastShakeTime = 0;

public:
    void init() {
        Wire.begin(Config::SDA_PIN, Config::SCL_PIN);
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        if (Wire.endTransmission() == 0) {
            writeRegister(0x6B, 0x00); // Wake up
            writeRegister(0x1C, 0x00); // 2g Range
            _initialized = true;
            Serial.println("MPU6050 OK");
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
                    _shakeDetected = true;
                    _lastShakeTime = now;
                    _shakeCount = 0;
                }
            }
            if (_shakeCount > 0 && (now - _shakeWindowStart) > Config::SHAKE_DETECTION_TIME) _shakeCount = 0;
        }
    }

    bool isShakeDetected() { bool d = _shakeDetected; _shakeDetected = false; return d; }

private:
    void writeRegister(uint8_t reg, uint8_t val) {
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        Wire.write(reg); Wire.write(val); Wire.endTransmission();
    }
    void readAccel() {
        Wire.beginTransmission(Config::MPU6050_I2C_ADDR);
        Wire.write(0x3B); Wire.endTransmission(false);
        Wire.requestFrom(Config::MPU6050_I2C_ADDR, (uint8_t)6);
        int16_t ax = (Wire.read()<<8)|Wire.read();
        int16_t ay = (Wire.read()<<8)|Wire.read();
        int16_t az = (Wire.read()<<8)|Wire.read();
        _accelX = ax/16384.0; _accelY = ay/16384.0; _accelZ = az/16384.0;
    }

public:
    static MPU6050Manager& getInstance() { static MPU6050Manager instance; return instance; }
};

// ===== CẤU HÌNH LOVYANGFX (ST7789 240x240) =====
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
            cfg.freq_read  = 20000000;
            cfg.spi_3wire  = true;
            cfg.use_lock   = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk = 4;  // SCK
            cfg.pin_mosi = 6;  // MOSI
            cfg.pin_miso = -1;
            cfg.pin_dc   = 3;  // DC
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs           = -1;
            cfg.pin_rst          = 10; // RST
            cfg.panel_width      = 240;
            cfg.panel_height     = 240;
            cfg.offset_x         = 0;
            cfg.offset_y         = 0;
            cfg.invert           = true;
            cfg.rgb_order        = false;
            _panel_instance.config(cfg);
        }
        setPanel(&_panel_instance);
    }
};

// ===== DISPLAY MANAGER =====
class DisplayManager {
private:
    LGFX _tft;
public:
    void init() {
        pinMode(7, OUTPUT); digitalWrite(7, HIGH); // Backlight ON
        _tft.init();
        _tft.setRotation(Config::DISPLAY_ROTATION);
        _tft.fillScreen(TFT_BLACK);
    }
    LGFX* getTft() { return &_tft; }
    void setBacklight(bool on) { digitalWrite(7, on ? HIGH : LOW); }
    
    void drawFrame(const VideoInfo* video, uint16_t frameIndex) {
        const uint8_t* jpg_data = (const uint8_t*)pgm_read_ptr(&video->frames[frameIndex]);
        uint16_t jpg_size = pgm_read_word(&video->frames_size[frameIndex]);
        _tft.drawJpg(jpg_data, jpg_size, 0, 0);
    }
    static DisplayManager& getInstance() { static DisplayManager instance; return instance; }
};

// ===== AUDIO MANAGER (DFPLAYER) =====
class AudioManager {
private:
    DFRobotDFPlayerMini _dfPlayer;
    HardwareSerial _dfSerial;
    bool _isPlaying = false;
    unsigned long _lastCmd = 0;
public:
    AudioManager() : _dfSerial(1) {}
    void init() {
        _dfSerial.begin(9600, SERIAL_8N1, 21, 20); // RX:21, TX:20
        if (_dfPlayer.begin(_dfSerial)) {
            _dfPlayer.volume(Config::AUDIO_VOLUME);
        }
    }
    void play(uint8_t track) {
        if (millis() - _lastCmd < 100) delay(100);
        _dfPlayer.play(track);
        _isPlaying = true;
        _lastCmd = millis();
    }
    void stop() {
        if (_isPlaying) { _dfPlayer.stop(); _isPlaying = false; }
    }
    static AudioManager& getInstance() { static AudioManager instance; return instance; }
};

// ===== INPUT MANAGER (Đặc trị cảm biến Chạm-Giữ chân B) =====
class InputManager {
private:
    bool _lastState = false;
    unsigned long _lastEdgeTime = 0;
    int _count = 0;
    bool _sTap = false;
    bool _dTap = false;
public:
    void init() {
        pinMode(Config::BUTTON_PIN, INPUT_PULLUP);
        _lastState = (digitalRead(Config::BUTTON_PIN) == LOW);
    }
    void update() {
        unsigned long now = millis();
        bool curState = (digitalRead(Config::BUTTON_PIN) == LOW);

        // Bắt mạch Latching: Mỗi lần đổi trạng thái (chạm hoặc buông) là 1 nhịp
        if (curState != _lastState) {
            unsigned long diff = now - _lastEdgeTime;
            if (diff > 50) { // Chống nhiễu nhẹ
                _lastEdgeTime = now;
                _lastState = curState;
                _count++;
                if (_count >= 2 && diff < Config::TAP_WINDOW_MS) {
                    _dTap = true; _count = 0; _sTap = false;
                }
            }
        }
        if (_count == 1 && (now - _lastEdgeTime > Config::TAP_WINDOW_MS)) {
            _sTap = true; _count = 0;
        }
    }
    bool checkSingle() { bool r = _sTap; _sTap = false; return r; }
    bool checkDouble() { bool r = _dTap; _dTap = false; return r; }
    static InputManager& getInstance() { static InputManager instance; return instance; }
};

// ===== VIDEO PLAYER - QUẢN LÝ ĐA VŨ TRỤ =====
class VideoPlayer {
private:
    std::vector<VideoInfo*> _videos;
    SystemLayer _layer = SystemLayer::MOCHI_MODE;
    PlayerMode _mode = PlayerMode::STOPPED;

    uint8_t _idx = 0;       // Chỉ số video hiện tại
    uint16_t _frame = 0;    // Khung hình hiện tại
    unsigned long _lastTime = 0;

    // Định nghĩa vị trí Video trong Vector
    const uint8_t SHAKE_IDX = 1;   // chongmat1
    const uint8_t HOLD_IDX  = 2;   // xoadau1
    const uint8_t MACIA_IDX = 3;   // videoMacIa
    const uint8_t FAMILY_IDX = 4;  // videoGiaDinh

    uint8_t _albumSubIdx = 0;      // 0: MacIa, 1: GiaDinh
    uint8_t _mainVideoCount = 1;   // Số lượng video Mochi chính (full1)

    // Lưu vết để quay lại sau khi Shake
    uint8_t _sIdx = 0;
    uint16_t _sFrame = 0;
    bool _isSpecial = false;

public:
    VideoPlayer() {
        // Thứ tự cực kỳ quan trọng, phải khớp với file .h
        _videos = { &full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh };
    }

    void init() {
        DisplayManager::getInstance().init();
        _mode = PlayerMode::PLAYING;
        _idx = 0;
        _frame = 0;
        playAudio();
        Serial.println("System Started: MOCHI_MODE");
    }

    void update() {
        auto& input = InputManager::getInstance();
        input.update(); // Cập nhật trạng thái chạm

        // 1. Xử lý LẮC (Ưu tiên số 1 - Luôn bắt dù ở bất cứ đâu)
        if (MPU6050Manager::getInstance().isShakeDetected() && !_isSpecial) {
            _sIdx = _idx;
            _sFrame = _frame;
            _isSpecial = true;
            _idx = SHAKE_IDX;
            _frame = 0;
            BuzzerManager::getInstance().playDizzy();
            playAudio();
            Serial.println("Action: Shake detected!");
        }

        // 2. Xử lý CHẠM 2 LẦN (Chuyển đổi Lớp)
        if (input.checkDouble()) {
            BuzzerManager::getInstance().playPing();
            _isSpecial = false; // Thoát trạng thái đặc biệt nếu đang có
            
            if (_layer == SystemLayer::MOCHI_MODE) {
                _layer = SystemLayer::ALBUM_MODE;
                _idx = MACIA_IDX; // Mặc định vào MacIa
                _albumSubIdx = 0;
                Serial.println("Mode: Switched to ALBUM_MODE");
            } else {
                _layer = SystemLayer::MOCHI_MODE;
                _idx = 0; // Quay về video Mochi đầu tiên
                Serial.println("Mode: Switched back to MOCHI_MODE");
            }
            _frame = 0;
            playAudio();
        }

        // 3. Xử lý CHẠM 1 LẦN (Đổi hiệu ứng/Ảnh)
        if (input.checkSingle()) {
            if (_layer == SystemLayer::ALBUM_MODE) {
                // Đổi qua lại giữa 2 ảnh kỷ niệm
                _albumSubIdx = (_albumSubIdx + 1) % 2;
                _idx = (_albumSubIdx == 0) ? MACIA_IDX : FAMILY_IDX;
                Serial.printf("Album: Showing image %d\n", _albumSubIdx);
            } else {
                // Đổi hiệu ứng Mochi (nếu ní có thêm video full2, full3...)
                _idx = (_idx + 1) % _mainVideoCount;
                Serial.println("Mochi: Next effect");
            }
            _frame = 0;
            playAudio();
        }

        // 4. VẼ LÊN MÀN HÌNH (Render)
        if (_mode == PlayerMode::PLAYING) {
            unsigned long now = millis();
            if (now - _lastTime >= Config::FRAME_DELAY_MS) {
                _lastTime = now;
                
                // Đẩy ảnh ra màn hình qua LovyanGFX
                DisplayManager::getInstance().drawFrame(_videos[_idx], _frame);
                
                _frame++;
                
                // Xử lý khi hết Video/Ảnh
                if (_frame >= _videos[_idx]->num_frames) {
                    if (_isSpecial && _idx == SHAKE_IDX) {
                        // Hết video chóng mặt thì quay lại chỗ cũ
                        _isSpecial = false;
                        _idx = _sIdx;
                        _frame = _sFrame;
                        playAudio();
                    } else {
                        _frame = 0; // Tự động Loop
                    }
                }
            }
        }
    }

    void playAudio() {
        uint8_t track = _videos[_idx]->audio_idx;
        if (track != 0) AudioManager::getInstance().play(track);
        else AudioManager::getInstance().stop();
    }

    static VideoPlayer& getInstance() { static VideoPlayer instance; return instance; }
};

// ===== HÀM THỰC THI CHÍNH (STANDARD ENTRY) =====

void setup() {
    Serial.begin(115200);
    
    // Khởi tạo các module
    BuzzerManager::getInstance().init();
    BuzzerManager::getInstance().playStartup();
    
    AudioManager::getInstance().init();
    InputManager::getInstance().init();
    MPU6050Manager::getInstance().init();
    
    // Khởi tạo Player (bao gồm cả Display)
    VideoPlayer::getInstance().init();
    
    Serial.println("System 100% Ready!");
}

void loop() {
    // Cập nhật cảm biến gia tốc
    MPU6050Manager::getInstance().update();
    
    // Cập nhật logic Player (đã bao gồm InputManager)
    VideoPlayer::getInstance().update();
    
    // Yield cho hệ thống ESP32 chạy ổn định
    yield();
}