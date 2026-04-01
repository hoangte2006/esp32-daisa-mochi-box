// ===== BUZZER =====
class BuzzerManager {
public:
    void init() { pinMode(Config::BUZZER_PIN, OUTPUT); digitalWrite(Config::BUZZER_PIN, HIGH); }
    void playPing() { tone(Config::BUZZER_PIN, 2500, 50); delay(60); noTone(Config::BUZZER_PIN); digitalWrite(Config::BUZZER_PIN, HIGH); }
    void playDizzy() { for(int i=0; i<6; i++) { tone(Config::BUZZER_PIN, 1500+(i*100), 30); delay(40); } noTone(Config::BUZZER_PIN); digitalWrite(Config::BUZZER_PIN, HIGH); }
    static BuzzerManager& getInstance() { static BuzzerManager instance; return instance; }
};

// ===== INPUT (Trị cảm biến Latching) =====
class InputManager {
private:
    bool _lastState = false;
    unsigned long _lastEdge = 0;
    int _count = 0;
    bool _sTap = false, _dTap = false;
public:
    void init() { pinMode(Config::BUTTON_PIN, INPUT_PULLUP); _lastState = (digitalRead(Config::BUTTON_PIN) == LOW); }
    void update() {
        unsigned long now = millis();
        bool cur = (digitalRead(Config::BUTTON_PIN) == LOW);
        if (cur != _lastState) {
            unsigned long diff = now - _lastEdge;
            if (diff > 50) { 
                _lastEdge = now; _lastState = cur; _count++;
                if (_count >= 2 && diff < Config::TAP_WINDOW_MS) { _dTap = true; _count = 0; _sTap = false; }
            }
        }
        if (_count == 1 && (now - _lastEdge > Config::TAP_WINDOW_MS)) { _sTap = true; _count = 0; }
    }
    bool checkS() { bool r = _sTap; _sTap = false; return r; }
    bool checkD() { bool r = _dTap; _dTap = false; return r; }
    static InputManager& getInstance() { static InputManager instance; return instance; }
};

// ===== AUDIO =====
class AudioManager {
private:
    DFRobotDFPlayerMini _df;
    HardwareSerial _ser;
public:
    AudioManager() : _ser(1) {}
    void init() { _ser.begin(9600, SERIAL_8N1, 21, 20); _df.begin(_ser); _df.volume(Config::AUDIO_VOLUME); }
    void play(uint8_t t) { _df.play(t); }
    void stop() { _df.stop(); }
    static AudioManager& getInstance() { static AudioManager instance; return instance; }
};

// (Giữ nguyên MPU6050Manager của ní...)

// ===== VIDEO PLAYER (2 LAYER MASTER) =====
class VideoPlayer {
private:
    std::vector<VideoInfo*> _v;
    SystemLayer _layer = SystemLayer::MOCHI_MODE;
    uint8_t _idx = 0;
    uint16_t _f = 0;
    unsigned long _lt = 0;
    bool _sp = false;
    uint8_t _sIdx = 0; uint16_t _sF = 0;
public:
    VideoPlayer() { _v = { &full1, &chongmat1, &xoadau1, &videoMacIa, &videoGiaDinh }; }
    void init() { DisplayManager::getInstance().init(); _idx = 0; playA(); }
    void update() {
        auto& in = InputManager::getInstance(); in.update();
        if (in.checkD()) { // Double tap chuyển lớp
            BuzzerManager::getInstance().playPing();
            _layer = (_layer == SystemLayer::MOCHI_MODE) ? SystemLayer::ALBUM_MODE : SystemLayer::MOCHI_MODE;
            _idx = (_layer == SystemLayer::ALBUM_MODE) ? 3 : 0; 
            _f = 0; _sp = false; playA();
        }
        if (in.checkS()) { // Single tap đổi hình
            if (_layer == SystemLayer::ALBUM_MODE) { _idx = (_idx == 3) ? 4 : 3; }
            else { _idx = 0; } // Loop video chính
            _f = 0; playA();
        }
        unsigned long n = millis();
        if (n - _lt >= Config::FRAME_DELAY_MS) {
            _lt = n; DisplayManager::getInstance().drawFrame(_v[_idx], _f);
            _f++; if (_f >= _v[_idx]->num_frames) _f = 0;
        }
    }
    void playA() { uint8_t t = _v[_idx]->audio_idx; if(t!=0) AudioManager::getInstance().play(t); else AudioManager::getInstance().stop(); }
    static VideoPlayer& getInstance() { static VideoPlayer instance; return instance; }
};

void setup() { 
    Serial.begin(115200); 
    BuzzerManager::getInstance().init(); 
    AudioManager::getInstance().init();
    InputManager::getInstance().init();
    VideoPlayer::getInstance().init(); 
}
void loop() { VideoPlayer::getInstance().update(); yield(); }