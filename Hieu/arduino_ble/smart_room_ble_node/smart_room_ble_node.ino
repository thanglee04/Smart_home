/*
    * ĐỀ TÀI: Trạm Giám sát Môi trường & Điều khiển Phòng Thông minh
    * Nền tảng: Arduino Nano 33 BLE Sense (Rev1 & Rev2 đều tương thích 100%)
    * Phụ trách BLE & Giao diện: Nguyễn Trung Hiếu - Nhóm 1
    *
* HƯỚNG DẪN SỬ DỤNG:
* 1. Cài thư viện "ArduinoBLE" trong Library Manager của Arduino IDE.
* 2. Chọn Board: "Arduino Nano 33 BLE" (gói Arduino Mbed OS Nano Boards).
* 3. Khi bạn test độc lập (chưa ghép code cảm biến của nhóm): để ENABLE_STANDALONE_TEST = 1.
*    Mạch vẫn phát sóng BLE thật, điều khiển đèn LED RGB thật trên bo mạch từ Web/Điện thoại!
*    Bạn cũng có thể gõ 'c' (vỗ tay), 'a' (báo động an ninh), 'g' (vẫy tay) trong Serial Monitor.
* 4. Khi ghép code với nhóm: đổi ENABLE_STANDALONE_TEST = 0 và truyền biến thật vào hàm bleSet...
*/

#include "ble_module.h"
#include <math.h>

#define ENABLE_STANDALONE_TEST 1

// Trạng thái hệ thống trung tâm (FSM)
RoomMode          currentMode         = MODE_NORMAL;
AlarmState      currentAlarm      = ALARM_NONE;
FanControlMode currentFanMode = FAN_MODE_AUTO_HYSTERESIS;
bool         fanRelayActive = false;

bool         lightManualMode = false;
bool         lightOn        = true;
uint8_t       lightPwmPct       = 75;

// Điều khiển đèn LED RGB tích hợp sẵn trên Nano 33 BLE Sense (Active LOW: LOW = Sáng, HIGH = Tắt)
void updateOnboardLeds() {
 digitalWrite(LED_BUILTIN, bleIsConnected() ? HIGH : LOW);

 if (currentAlarm != ALARM_NONE) {
    // Báo động đỏ nhấp nháy
    bool blink = ((millis() / 250) % 2) == 0;
    digitalWrite(LEDR, blink ? LOW : HIGH);
    digitalWrite(LEDG, HIGH);
        digitalWrite(LEDB, HIGH);
        return;
    }

    if (!lightOn || lightPwmPct == 0) {
        digitalWrite(LEDR, HIGH);
        digitalWrite(LEDG, HIGH);
        digitalWrite(LEDB, HIGH);
        return;
    }

    // Màu LED phản ánh chế độ phòng: Xanh lá (Bình thường), Xanh dương (An ninh), Vàng dịu (Tiết kiệm)
    digitalWrite(LEDR, (currentMode == MODE_ECO) ? LOW : HIGH);
    digitalWrite(LEDG, (currentMode == MODE_NORMAL || currentMode == MODE_ECO) ? LOW : HIGH);
    digitalWrite(LEDB, (currentMode == MODE_SECURITY) ? LOW : HIGH);
}

// ============================================================================
// Hàm Callback nhận lệnh điều khiển 2 chiều từ Web Bluetooth / Điện thoại
// ============================================================================
void handleWebCommand(const BleCommand& cmd) {
    switch (cmd.type) {
        case CMD_SET_ROOM_MODE:
         if (cmd.param1 <= MODE_ECO) {
             currentMode = static_cast<RoomMode>(cmd.param1);
             // Điều chỉnh chu kỳ gửi BLE theo chế độ năng lượng
             bleSetUpdateInterval(currentMode == MODE_ECO ? 3000 : 1000);
             bleSetSystemStatus(currentMode, currentAlarm, SOUND_NONE, 15);
         }
         break;

        case CMD_SET_LIGHT_MODE:
         lightManualMode = (cmd.param1 == 1);
         bleSetOptical(320, lightPwmPct, lightManualMode, lightOn, GESTURE_NONE);
         break;

        case CMD_SET_LIGHT_MANUAL:
         lightManualMode = true;
         lightOn = (cmd.param1 != 0);
         lightPwmPct = (cmd.param2 > 100) ? 100 : cmd.param2;
         bleSetOptical(320, lightOn ? lightPwmPct : 0, lightManualMode, lightOn, GESTURE_NONE);
         break;

        case CMD_RESET_ALARM:
         currentAlarm = ALARM_NONE;
         bleSetSystemStatus(currentMode, ALARM_NONE, SOUND_NONE, 10);
         break;

        case CMD_SET_FAN_MODE:
         if (cmd.param1 <= FAN_MODE_MANUAL_OFF) {
             currentFanMode = static_cast<FanControlMode>(cmd.param1);
             if (currentFanMode == FAN_MODE_MANUAL_ON) fanRelayActive = true;
             if (currentFanMode == FAN_MODE_MANUAL_OFF) fanRelayActive = false;
         }
         break;

        default:
         break;
    }
}

void setup() {
    Serial.begin(115200);

    pinMode(LED_BUILTIN, OUTPUT);
    pinMode(LEDR, OUTPUT);
    pinMode(LEDG, OUTPUT);
    pinMode(LEDB, OUTPUT);
    digitalWrite(LEDR, HIGH);
    digitalWrite(LEDG, HIGH);
    digitalWrite(LEDB, HIGH);

    if (!bleInit("SmartRoom-N1")) {
        while (1) {
            digitalWrite(LEDR, LOW);
            delay(200);
            digitalWrite(LEDR, HIGH);
            delay(200);
        }
    }

    bleRegisterCommandCallback(handleWebCommand);
    Serial.println("BLE SmartRoom-N1 da san sang phat song!");
}

void loop() {
    // 1. Luôn gọi blePoll() đầu vòng lặp (không dùng delay chặn)
    blePoll();
    updateOnboardLeds();

#if ENABLE_STANDALONE_TEST
    // Phần kiểm tra nhanh qua cổng Serial khi chưa nối cảm biến của thành viên khác
    if (Serial.available()) {
        char c = Serial.read();
        if (c == 'c') {
            lightOn = !lightOn;
            bleSetOptical(300, lightOn ? lightPwmPct : 0, lightManualMode, lightOn, GESTURE_NONE);
            bleReportSoundEvent(SOUND_CLAP, 78);
        } else if (c == 'a') {
        currentAlarm = ALARM_ABNORMAL_SOUND;
        bleTriggerUrgentAlert(ALARM_ABNORMAL_SOUND, SOUND_IMPACT_GLASS, 95);
    } else if (c == 'g') {
        currentMode = static_cast<RoomMode>((currentMode + 1) % 3);
        bleSetSystemStatus(currentMode, currentAlarm, SOUND_NONE, 15);
        bleReportGesture(GESTURE_RIGHT);
    }
}

static uint32_t lastSampleMs = 0;
if (millis() - lastSampleMs >= 1000) {
    lastSampleMs = millis();
    float tSec = millis() / 1000.0f;

    // Dao động nhẹ quanh mức phòng thực tế để kiểm tra đường truyền BLE & biểu đồ thời gian thực
    float tempC          = 28.4f + 0.6f * sinf(tSec * 0.08f);
    float humPct         = 64.0f + 2.5f * cosf(tSec * 0.06f);
    float pressHpa           = 1012.4f + 0.4f * sinf(tSec * 0.03f);
    float heatIndexC = tempC + 2.1f;
    float dewPointC = tempC - ((100.0f - humPct) / 5.0f);
    float pressSlope = 0.2f;

    if (currentFanMode == FAN_MODE_AUTO_HYSTERESIS) {
        if (heatIndexC >= 31.0f) fanRelayActive = true;
        else if (heatIndexC <= 29.5f) fanRelayActive = false;
    }

    ComfortLevel comfort = (heatIndexC >= 32.0f) ? COMFORT_HOT :
                       (heatIndexC >= 29.5f) ? COMFORT_WARM : COMFORT_OK;

    uint16_t lux = static_cast<uint16_t>(320 + 60 * sinf(tSec * 0.1f));
    if (!lightManualMode && lightOn) {
        lightPwmPct = static_cast<uint8_t>(constrain(map(lux, 50, 600, 95, 25), 10, 100));
        }

        bleSetEnvironment(tempC, humPct, pressHpa, heatIndexC, dewPointC,
                   pressSlope, WEATHER_STABLE, comfort, fanRelayActive, currentFanMode);
        bleSetOptical(lux, lightOn ? lightPwmPct : 0, lightManualMode, lightOn, GESTURE_NONE);
        bleSetSystemStatus(currentMode, currentAlarm, SOUND_NONE, 18);
    }
#else
    // ==========================================================================
    // NƠI GHÉP CODE CẢM BIẾN THẬT CỦA CÁC THÀNH VIÊN TRONG NHÓM:
    // Chỉ cần truyền biến kết quả từ module của Hân, Quang học, Âm thanh vào đây:
    // bleSetEnvironment(...);
    // bleSetOptical(...);
    // bleSetSystemStatus(...);
    // ==========================================================================
#endif
}
