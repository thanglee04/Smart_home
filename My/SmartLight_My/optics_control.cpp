#include "optics_control.h"

#include <Arduino_APDS9960.h>

// --- CẤU HÌNH PHẦN CỨNG (LED RGB Âm chung) ---
const bool IS_COMMON_ANODE = false;

const int PIN_R = 3; // D3
const int PIN_G = 5; // D5
const int PIN_B = 6; // D6

// --- CẤU HÌNH HIỆU CHUẨN & ĐỘ MƯỢT ---
const int LIGHT_MAX_RAW = 1500;                // Khớp với mức ~2100 khi rọi đèn bạn vừa đo
const unsigned long LIGHT_INTERVAL = 3000; // Cứ 3 giây đo lại ánh sáng 1 lần
const unsigned long LIGHT_TIMEOUT = 300; // Chờ tối đa 300ms để đo xong ánh sáng
const unsigned long FADE_INTERVAL = 15; // Cập nhật PWM mỗi 15ms
const int FADE_STEP = 4;                   // Tốc độ chuyển sáng

// --- BIẾN TRẠNG THÁI NỘI BỘ ---
static OpticsRoomMode currentMode = OPTICS_MODE_NORMAL;
static OpticsGesture pendingGesture = OPTICS_GESTURE_NONE;

static bool    hasLightSample = false;
static float   smoothRaw       = 0.0f;
static uint16_t ambientLux      = 0;
static bool    manualMode       = false;
static bool    lightOn     = true;
static uint8_t manualPwmPct = 75;
static uint8_t targetPwmPct = 75;

static int curR = 0, curG = 0, curB = 0;
static int targetR = 0, targetG = 0, targetB = 0;

static unsigned long lastLightMs = 0;
static unsigned long lastFadeMs = 0;
static bool       readingLight = false;
static unsigned long lightStartMs = 0;

static void updateTargetColor() {
    if (!lightOn) {
        targetPwmPct = 0;
        targetR = targetG = targetB = 0;
        return;
    }

    uint8_t pwmPct = manualMode ? manualPwmPct : targetPwmPct;

    if (currentMode == OPTICS_MODE_ECO && pwmPct > 50) {
        pwmPct = 50;
    }

    int br = map(pwmPct, 0, 100, 0, 255);

    switch (currentMode) {
        case OPTICS_MODE_NORMAL:
         targetR = br;
         targetG = br;
         targetB = br;
         break;

        case OPTICS_MODE_SECURITY:
         targetR = 0;
         targetG = (br * 25) / 100;
         targetB = br;
         break;

        case OPTICS_MODE_ECO:
         targetR = br;
         targetG = (br * 60) / 100;
         targetB = (br * 10) / 100;
         break;
    }
}

static void handleRawGesture(int rawGesture) {
    switch (rawGesture) {
        case GESTURE_RIGHT:
         pendingGesture = OPTICS_GESTURE_RIGHT;
         lightOn = true;

         currentMode = static_cast<OpticsRoomMode>((currentMode + 1) % 3);
         break;

        case GESTURE_LEFT:
         pendingGesture = OPTICS_GESTURE_LEFT;
         lightOn = true;
         currentMode = static_cast<OpticsRoomMode>((currentMode + 2) % 3);
         break;

        case GESTURE_UP:
         pendingGesture = OPTICS_GESTURE_UP;
         lightOn = true;
         manualMode = true;
         manualPwmPct = (manualPwmPct + 20 > 100) ? 100 : (manualPwmPct + 20);
         break;

        case GESTURE_DOWN:
         pendingGesture = OPTICS_GESTURE_DOWN;
         if (!manualMode) {
             lightOn = !lightOn;
         } else {
             if (manualPwmPct <= 20) {
                 lightOn = false;
                 manualPwmPct = 0;
             } else {
                 manualPwmPct -= 20;
             }
         }
         break;

        default:
         break;
    }
    updateTargetColor();
}

static int stepTowards(int current, int target, int step) {
    if (current < target) return min(current + step, target);
    if (current > target) return max(current - step, target);
    return current;
}

static void writeLedPin(int pin, int val) {
    analogWrite(pin, IS_COMMON_ANODE ? (255 - val) : val);
}

bool opticsInit() {
    pinMode(PIN_R, OUTPUT);
    pinMode(PIN_G, OUTPUT);
    pinMode(PIN_B, OUTPUT);

    writeLedPin(PIN_R, 0);
    writeLedPin(PIN_G, 0);
    writeLedPin(PIN_B, 0);

    if (!APDS.begin()) {
        return false;
    }

    APDS.setGestureSensitivity(75);
    updateTargetColor();
    return true;
}

void opticsUpdate() {
    unsigned long now = millis();

    // Cứ mỗi 1 giây, reset nhanh APDS để nhả chế độ cử chỉ sang đọc ánh sáng
    if (!readingLight && (now - lastLightMs >= LIGHT_INTERVAL)) {
        APDS.end();
        APDS.begin();
        readingLight = true;
        lightStartMs = now;
    }

    if (readingLight) {
        if (APDS.colorAvailable()) {
         int r, g, b, c;
         APDS.readColor(r, g, b, c);

         if (!hasLightSample) {
          smoothRaw = (float)c;

             hasLightSample = true;
         } else {
             smoothRaw = 0.6f * smoothRaw + 0.4f * (float)c;
         }

         ambientLux = (uint16_t)constrain((int)smoothRaw, 0, 65535);

         if (!manualMode) {
             int autoPwm = map(constrain((int)smoothRaw, 0, LIGHT_MAX_RAW), 0,
LIGHT_MAX_RAW, 100, 0);
             targetPwmPct = (uint8_t)constrain(autoPwm, 0, 100);
             updateTargetColor();
         }

         // Đọc xong ánh sáng -> reset lại để quay về quét cử chỉ
         APDS.end();
         APDS.begin();
         APDS.setGestureSensitivity(75);
         readingLight = false;
         lastLightMs = now;
     } else if (now - lightStartMs >= LIGHT_TIMEOUT) {
         APDS.end();
         APDS.begin();
         APDS.setGestureSensitivity(75);
         readingLight = false;
         lastLightMs = now;
     }
 } else {
     // Thời gian còn lại quét cử chỉ tay liên tục
     if (APDS.gestureAvailable()) {
         int g = APDS.readGesture();
         if (g != GESTURE_NONE) {
             handleRawGesture(g);
         }
     }
 }

 // Làm mượt PWM (Smooth Fade)
 if (now - lastFadeMs >= FADE_INTERVAL) {
     lastFadeMs = now;
     curR = stepTowards(curR, targetR, FADE_STEP);

        curG = stepTowards(curG, targetG, FADE_STEP);
        curB = stepTowards(curB, targetB, FADE_STEP);

        writeLedPin(PIN_R, curR);
        writeLedPin(PIN_G, curG);
        writeLedPin(PIN_B, curB);
    }
}

// --- GETTERS ---
uint16_t opticsGetLux() { return ambientLux; }

uint8_t opticsGetPwmPercent() {
    int maxCh = max(curR, max(curG, curB));
    return (uint8_t)map(maxCh, 0, 255, 0, 100);
}

bool opticsIsManualMode() { return manualMode; }
bool opticsIsLightOn()       { return lightOn; }
OpticsRoomMode opticsGetRoomMode() { return currentMode; }

OpticsGesture opticsPopGesture() {
    OpticsGesture g = pendingGesture;
    pendingGesture = OPTICS_GESTURE_NONE;
    return g;
}

// --- SETTERS (cho Web Bluetooth / FSM) ---
void opticsSetRoomMode(OpticsRoomMode mode) {
    currentMode = mode;
    updateTargetColor();
}

void opticsSetLightMode(bool isManual) {
    manualMode = isManual;
    updateTargetColor();
}

void opticsSetLightManual(bool on, uint8_t pwmPct) {
    manualMode = true;
    lightOn = on;

     manualPwmPct = (pwmPct > 100) ? 100 : pwmPct;
     updateTargetColor();
}
