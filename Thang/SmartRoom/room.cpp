#include "room.h"
#include "EnvModule.h"
#include "audio.h"
#include "ble_module.h"
#include "optics_control.h"

namespace {
enum class PowerState { RUN, SUSPENDING, SLEEP, RESUMING };
PowerState power = PowerState::RESUMING;
RoomMode mode = MODE_NORMAL;
FanControlMode fanMode = FAN_MODE_AUTO_HYSTERESIS;
AlarmState alarm = ALARM_NONE;

bool bleReady = false;
bool environmentReady = false;
bool opticsReady = false;
bool audioReady = false;
bool fanOn = false;

void applyMode(RoomMode next) {
    mode = next;
    if (opticsGetRoomMode() != static_cast<OpticsRoomMode>(mode)) {
        opticsSetRoomMode(static_cast<OpticsRoomMode>(mode));
    }
    bleSetUpdateInterval(mode == MODE_ECO ? 3000 : 1000);
}

void driveFan(bool requested) {
    fanOn = power == PowerState::RUN && requested;
    digitalWrite(D2, fanOn ? HIGH : LOW);
}

WeatherTrend weather(int trend) {
    if (trend < 0) return WEATHER_FALLING_RAIN;
    if (trend > 0) return WEATHER_RISING_CLEAR;
    return WEATHER_STABLE;
}

ComfortLevel comfort(float heatIndex) {
    if (heatIndex >= 32.0f) return COMFORT_HOT;
    if (heatIndex >= 29.5f) return COMFORT_WARM;
    return COMFORT_OK;
}

// Cập nhật bộ đệm trước khi blePoll() gửi phản hồi, kể cả trong callback lệnh.
void updateOutputs() {
    const EnvData env = envGetData();
    const bool valid = environmentReady && envHasSample();
    const bool automatic = fanMode == FAN_MODE_AUTO_HYSTERESIS;
    driveFan(automatic ? valid && env.coolingActive : fanMode == FAN_MODE_MANUAL_ON);

    if (!bleReady) return;
    if (valid) {
        bleSetEnvironment(env.temperature, env.humidity, env.pressure * 10.0f,
                          env.heatIndex, env.dewPoint, env.pressureSlope * 10.0f,
                          weather(env.weatherTrend), comfort(env.heatIndex), fanOn, fanMode);
    }
    if (opticsReady && opticsHasSample()) {
        bleSetOptical(opticsGetLux(), opticsGetPwmPercent(),
                      opticsIsManualMode(), opticsIsLightOn());
    }
    bleSetSystemStatus(mode, alarm, SOUND_NONE, audioLevel());
}

void handleWebCommand(const BleCommand& command) {
    if (power != PowerState::RUN) return;
    switch (command.type) {
        case CMD_SET_ROOM_MODE:
            if (command.param1 > MODE_ECO) return;
            applyMode(static_cast<RoomMode>(command.param1));
            break;
        case CMD_SET_LIGHT_MODE:
            if (!opticsReady || command.param1 > 1) return;
            opticsSetLightMode(command.param1 == 1);
            break;
        case CMD_SET_LIGHT_MANUAL:
            if (!opticsReady || command.param1 > 1 || command.param2 > 100) return;
            opticsSetLightManual(command.param1 == 1, command.param2);
            break;
        case CMD_RESET_ALARM:
            alarm = ALARM_NONE;
            break;
        case CMD_SET_FAN_MODE:
            if (command.param1 > FAN_MODE_MANUAL_OFF) return;
            fanMode = static_cast<FanControlMode>(command.param1);
            break;
        default:
            return;
    }
    updateOutputs();
}

void handleGesture(OpticsGesture gesture) {
    if (gesture == OPTICS_GESTURE_NONE) return;
    // My đã xử lý cả chuyển chế độ và độ sáng trước khi trả sự kiện.
    if (gesture == OPTICS_GESTURE_LEFT || gesture == OPTICS_GESTURE_RIGHT) {
        applyMode(static_cast<RoomMode>(opticsGetRoomMode()));
    }
    if (bleReady) bleReportGesture(static_cast<GestureDir>(gesture));
}

void handleSound(AudioEvent event) {
    switch (event) {
        case EV_CLAP:
        case EV_DOUBLE_CLAP:
            if (event == EV_CLAP && mode == MODE_NORMAL && opticsReady) {
                opticsToggleLight();
            }
            if (bleReady) bleReportSoundEvent(SOUND_CLAP, audioLevel());
            break;
        case EV_IMPACT:
            // GATT dùng chung một mã va đập. Chỉ chốt cảnh báo khi đi vắng.
            if (mode == MODE_SECURITY && alarm == ALARM_NONE) {
                alarm = ALARM_ABNORMAL_SOUND;
                if (bleReady) bleTriggerUrgentAlert(alarm, SOUND_IMPACT_GLASS, audioLevel());
            } else if (bleReady) {
                bleReportSoundEvent(SOUND_IMPACT_GLASS, audioLevel());
            }
            break;
        case EV_OTHER:  // Đã ghi kết quả phân loại trên Serial.
        case EV_NONE:
            break;
    }
}

void reportStatus(bool connected) {
    static uint32_t lastReport = 0;
    const uint32_t now = millis();
    if (now - lastReport < 5000 || !Serial) return;
    lastReport = now;
    Serial.print("ms=");
    Serial.print(now);
    Serial.print(" BLE=");
    Serial.print(connected);
    Serial.print(" mode=");
    Serial.print(mode);
    Serial.print(" alarm=");
    Serial.print(alarm);
    Serial.print(" fanMode=");
    Serial.print(fanMode);
    Serial.print(" D2=");
    Serial.print(fanOn);
    Serial.print(" HI=");
    if (environmentReady && envHasSample()) Serial.print(envGetData().heatIndex);
    else Serial.print("NA");
    Serial.print(" Clear=");
    if (opticsReady && opticsHasSample()) Serial.print(opticsGetLux());
    else Serial.print("NA");
    Serial.print(" PWM=");
    Serial.print(opticsGetPwmPercent());
    printAudioStats();
}
}  // namespace

void roomInit() {
    Serial.begin(115200);
    pinMode(D2, OUTPUT);
    driveFan(false);
    pinMode(D7, INPUT_PULLUP);
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    bleReady = bleInit("SmartRoom-N1");
    if (!bleReady) Serial.println("BLE init failed");
    bleRegisterCommandCallback(handleWebCommand);
    resumeModules();
}

void roomUpdate() {
    if (power != PowerState::RUN) return;
    if (bleReady) blePoll();
    if (audioReady) {
        audioUpdate();
        // Mỗi lượt lấy một sự kiện để BLE kịp gửi trước khi lấy sự kiện tiếp theo.
        handleSound(getAudioEvent());
    }
    if (opticsReady) {
        opticsUpdate();
        handleGesture(opticsPopGesture());
    }
    if (environmentReady) envUpdate();
    updateOutputs();
    const bool connected = bleReady && bleIsConnected();
    digitalWrite(LED_BUILTIN, connected ? HIGH : LOW);
    reportStatus(connected);
}

bool suspendModules() {
    if (power != PowerState::RUN) return false;
    power = PowerState::SUSPENDING;
    driveFan(false);
    digitalWrite(LED_BUILTIN, LOW);
    if (bleReady) {
        bleSetAdvertisingEnabled(false);
        if (bleIsConnected()) BLE.disconnect();
        const uint32_t started = millis();
        while (bleIsConnected()) {
            if (millis() - started >= 2000) {
                power = PowerState::RUN;
                bleSetAdvertisingEnabled(true);
                updateOutputs();
                Serial.println("BLE disconnect timeout");
                return false;
            }
            blePoll();
        }
        blePoll();
        BLE.stopAdvertise();
        bleClearSensorData();
    }
    if (audioReady) audioSuspend();
    if (opticsReady) opticsSuspend();
    if (environmentReady) envSleep();
    digitalWrite(D4, LOW);
    power = PowerState::SLEEP;
    return true;
}

bool resumeModules() {
    if (power == PowerState::RUN) return environmentReady && opticsReady && audioReady && bleReady;
    power = PowerState::RESUMING;
    driveFan(false);
    environmentReady = envInit(D4);
    opticsReady = opticsInit();
    audioReady = audioInit();
    if (!environmentReady) Serial.println("HS300x/LPS22HB init failed");
    if (!opticsReady) Serial.println("APDS9960 init failed");
    if (!audioReady) Serial.println("PDM init failed");
    applyMode(mode);
    power = PowerState::RUN;
    updateOutputs();
    if (bleReady) {
        bleSetAdvertisingEnabled(true);
        bleForceSyncNow();
    }
    return environmentReady && opticsReady && audioReady && bleReady;
}
