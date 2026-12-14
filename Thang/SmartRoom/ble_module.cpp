#include "ble_module.h"
#include <math.h>

namespace {

// GATT Service & 4 Characteristics (Mỗi gói <= 13 byte, an toàn tuyệt đối với MTU 20 byte)
BLEService smartRoomService(BLE_SMART_ROOM_SERVICE_UUID);

BLECharacteristic envChar(BLE_CHAR_ENV_UUID, BLERead | BLENotify, 13);
BLECharacteristic opticalChar(BLE_CHAR_OPTICAL_UUID, BLERead | BLENotify, 6);
BLECharacteristic systemChar(BLE_CHAR_SYSTEM_UUID, BLERead | BLENotify, 8, true);
BLECharacteristic commandChar(BLE_CHAR_COMMAND_UUID, BLEWrite | BLEWriteWithoutResponse, 3);

// Bộ đệm trạng thái hiện tại
uint8_t g_envBuf[13]      = {0};
uint8_t g_opticalBuf[6] = {0};
uint8_t g_systemBuf[8] = {0};

bool g_envDirty        = true;
bool g_envReady        = false;
bool g_opticalReady    = false;
bool g_opticalDirty    = true;
bool g_systemDirty      = true;
bool g_urgentFlush        = false;

bool g_wasConnected        = false;
bool g_advertisingActive = false;
uint32_t g_updateIntervalMs = 1000;
uint32_t g_lastNotifyMs      = 0;

BleCommandCallback g_cmdCallback = nullptr;
// Hàm phụ trợ ép kiểu an toàn (chống NaN từ cảm biến chưa sẵn sàng)
int16_t clampInt16(float val, float scale) {
    if (isnan(val) || isinf(val)) return 0;
    float scaled = roundf(val * scale);
    if (scaled > 32767.0f) return 32767;
    if (scaled < -32768.0f) return -32768;
    return static_cast<int16_t>(scaled);
}

uint16_t clampUint16(float val, float scale) {
    if (isnan(val) || isinf(val) || val < 0.0f) return 0;
    float scaled = roundf(val * scale);
    if (scaled > 65535.0f) return 65535;
    return static_cast<uint16_t>(scaled);
}

int8_t clampInt8(float val, float scale) {
    if (isnan(val) || isinf(val)) return 0;
    float scaled = roundf(val * scale);
    if (scaled > 127.0f) return 127;
    if (scaled < -128.0f) return -128;
    return static_cast<int8_t>(scaled);
}

void writeInt16LE(uint8_t* dst, int16_t v) {
    uint16_t u = static_cast<uint16_t>(v);
    dst[0] = static_cast<uint8_t>(u & 0xFF);
    dst[1] = static_cast<uint8_t>((u >> 8) & 0xFF);
}

void writeUint16LE(uint8_t* dst, uint16_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFF);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

void writeUint32LE(uint8_t* dst, uint32_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFF);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

void refreshUptimeInSystemBuf() {
    uint32_t uptimeSec = millis() / 1000UL;
    writeUint32LE(&g_systemBuf[4], uptimeSec);
}

// Callback nội bộ khi Web Bluetooth ghi lệnh vào Characteristic 4
void onCommandWritten(BLEDevice central, BLECharacteristic characteristic) {
    (void)central;
    int len = characteristic.valueLength();
    if (len != 3) return;

    const uint8_t* raw = characteristic.value();
    BleCommand cmd;
    cmd.type = raw[0];
    cmd.param1 = raw[1];
    cmd.param2 = raw[2];

    if (cmd.type == CMD_REQUEST_SYNC) {
        bleForceSyncNow();
        return;
    }

    if (g_cmdCallback != nullptr) {
        g_cmdCallback(cmd);
    }
    // Đẩy phản hồi trạng thái mới lên Web ngay sau khi thực thi lệnh
    bleForceSyncNow();
}

} // namespace

bool bleInit(const char* deviceName) {
    if (!BLE.begin()) {
        return false;
    }

    BLE.setLocalName(deviceName);
    BLE.setDeviceName(deviceName);
    BLE.setAdvertisedService(smartRoomService);

    // Cấu hình khoảng quảng bá mượt & tiết kiệm năng lượng (~100ms = 160 * 0.625ms)
    BLE.setAdvertisingInterval(160);

    smartRoomService.addCharacteristic(envChar);
    smartRoomService.addCharacteristic(opticalChar);
    smartRoomService.addCharacteristic(systemChar);
    smartRoomService.addCharacteristic(commandChar);

    BLE.addService(smartRoomService);

    commandChar.setEventHandler(BLEWritten, onCommandWritten);

    // Web bỏ qua gói rỗng cho tới khi có mẫu cảm biến hợp lệ.
    refreshUptimeInSystemBuf();
    systemChar.writeValue(g_systemBuf, sizeof(g_systemBuf));

    BLE.advertise();
    g_advertisingActive = true;
    g_lastNotifyMs = millis();
    return true;
}

void bleRegisterCommandCallback(BleCommandCallback callback) {
    g_cmdCallback = callback;
}

void bleSetUpdateInterval(uint32_t intervalMs) {
    if (intervalMs < 150) intervalMs = 150; // Giới hạn an toàn tránh nghẽn ngăn xếp BLE
    g_updateIntervalMs = intervalMs;
}

void bleSetAdvertisingEnabled(bool enabled) {
    if (enabled && !g_advertisingActive) {
        BLE.advertise();
        g_advertisingActive = true;
    } else if (!enabled && g_advertisingActive) {
        BLE.stopAdvertise();
        g_advertisingActive = false;
    }
}

bool bleIsConnected() {
    BLEDevice central = BLE.central();
    return (central && central.connected());
}

void bleSetEnvironment(
    float tempC,
    float humidityPct,
    float pressureHpa,
    float heatIndexC,
    float dewPointC,
    float pressureSlopeHpaPerHr,
    WeatherTrend weatherTrend,
    ComfortLevel comfortLevel,
    bool fanRelayOn,
    FanControlMode fanMode
) {
    writeInt16LE(&g_envBuf[0], clampInt16(tempC, 100.0f));
    writeUint16LE(&g_envBuf[2], clampUint16(humidityPct, 100.0f));
    writeUint16LE(&g_envBuf[4], clampUint16(pressureHpa, 10.0f));
    writeInt16LE(&g_envBuf[6], clampInt16(heatIndexC, 100.0f));
    writeInt16LE(&g_envBuf[8], clampInt16(dewPointC, 100.0f));
    g_envBuf[10] = static_cast<uint8_t>(clampInt8(pressureSlopeHpaPerHr, 10.0f));
    g_envBuf[11] = static_cast<uint8_t>(weatherTrend);

    uint8_t flags = (static_cast<uint8_t>(comfortLevel) & 0x03)
               | (fanRelayOn ? 0x10 : 0x00)
               | ((static_cast<uint8_t>(fanMode) & 0x03) << 5);

    if (!g_envReady || g_envBuf[12] != flags) {
        g_urgentFlush = true; // Đổi trạng thái quạt/mức tiện nghi -> cập nhật ngay
    }
    g_envBuf[12] = flags;
    g_envReady = true;
    g_envDirty = true;
}

void bleSetOptical(
    uint16_t ambientLux,
    uint8_t ledPwmPct,
    bool isManualMode,
    bool isLightOn,
    GestureDir lastGesture
) {
    if (ledPwmPct > 100) ledPwmPct = 100;
    uint8_t modeByte = isManualMode ? 1 : 0;
    uint8_t onByte = isLightOn ? 1 : 0;
    uint8_t gestByte = static_cast<uint8_t>(lastGesture);

    if (!g_opticalReady || g_opticalBuf[3] != modeByte || g_opticalBuf[4] != onByte || gestByte != GESTURE_NONE) {
        g_urgentFlush = true;
    }

    writeUint16LE(&g_opticalBuf[0], ambientLux);
    g_opticalBuf[2] = ledPwmPct;
    g_opticalBuf[3] = modeByte;
    g_opticalBuf[4] = onByte;
    if (gestByte != GESTURE_NONE) g_opticalBuf[5] = gestByte;
    g_opticalReady = true;
    g_opticalDirty = true;
}

void bleReportGesture(GestureDir gesture) {
    g_opticalBuf[5] = static_cast<uint8_t>(gesture);
    g_opticalDirty = true;
    g_urgentFlush = true;
}

void bleSetSystemStatus(
    RoomMode roomMode,
    AlarmState alarmState,
    SoundEvent soundEvent,
    uint8_t soundLevelPct
) {
    if (soundLevelPct > 100) soundLevelPct = 100;
    uint8_t modeByte = static_cast<uint8_t>(roomMode);
    uint8_t alarmByte = static_cast<uint8_t>(alarmState);
    uint8_t soundByte = static_cast<uint8_t>(soundEvent);

    if (g_systemBuf[0] != modeByte || g_systemBuf[1] != alarmByte || soundByte != SOUND_NONE) {
        g_urgentFlush = true;
    }

    g_systemBuf[0] = modeByte;
    g_systemBuf[1] = alarmByte;
    if (soundByte != SOUND_NONE) g_systemBuf[2] = soundByte;
    g_systemBuf[3] = soundLevelPct;
    g_systemDirty = true;
}

void bleReportSoundEvent(SoundEvent event, uint8_t soundLevelPct) {
    if (soundLevelPct > 100) soundLevelPct = 100;
    g_systemBuf[2] = static_cast<uint8_t>(event);
    g_systemBuf[3] = soundLevelPct;
    g_systemDirty = true;
    g_urgentFlush = true;
}

void bleTriggerUrgentAlert(AlarmState alarmState, SoundEvent causeEvent, uint8_t soundLevelPct) {
    if (soundLevelPct > 100) soundLevelPct = 100;
    g_systemBuf[1] = static_cast<uint8_t>(alarmState);
    g_systemBuf[2] = static_cast<uint8_t>(causeEvent);
    g_systemBuf[3] = soundLevelPct;
    g_systemDirty = true;
    g_urgentFlush = true;
}
void bleForceSyncNow() {
    g_envDirty         = true;
    g_opticalDirty = true;
    g_systemDirty = true;
    g_urgentFlush = true;
}

void bleClearSensorData() {
    // Chỉ gọi sau khi đã ngắt central. Xóa luôn sự kiện chưa gửi.
    g_envReady = false;
    g_opticalReady = false;
    g_opticalBuf[5] = GESTURE_NONE;
    g_systemBuf[2] = SOUND_NONE;
    envChar.writeValue(g_envBuf, 0);
    opticalChar.writeValue(g_opticalBuf, 0);
}

void blePoll() {
    BLE.poll();

    BLEDevice central = BLE.central();
    bool connectedNow = (central && central.connected());

    // Vừa có thiết bị mới kết nối -> đồng bộ gói dữ liệu mới nhất lên ngay
    if (connectedNow && !g_wasConnected) {
        g_wasConnected = true;
        bleForceSyncNow();
    }
    // Thiết bị vừa ngắt kết nối -> tự động bật lại quảng bá để kết nối lại không cần bấm Reset
    else if (!connectedNow && g_wasConnected) {
        g_wasConnected = false;
        if (g_advertisingActive) {
            BLE.advertise();
        }
    }

    uint32_t now = millis();
    bool timeElapsed = (now - g_lastNotifyMs) >= g_updateIntervalMs;

    if (!g_urgentFlush && !timeElapsed) {
        return;
    }
    g_lastNotifyMs = now;
    refreshUptimeInSystemBuf();

    // Luôn cập nhật giá trị GATT (cả Read lẫn Notify nếu đang kết nối)
    if (g_envReady && (g_envDirty || timeElapsed)) {
        envChar.writeValue(g_envBuf, sizeof(g_envBuf));
        g_envDirty = false;
    }

    if (g_opticalReady && (g_opticalDirty || timeElapsed)) {
        opticalChar.writeValue(g_opticalBuf, sizeof(g_opticalBuf));
        // Sau khi bắn sự kiện cử chỉ 1 lần, đặt lại về NONE cho chu kỳ kế tiếp để tránh lặp
        g_opticalBuf[5] = GESTURE_NONE;
        g_opticalDirty = false;
    }

    if (g_systemDirty || timeElapsed) {
        systemChar.writeValue(g_systemBuf, sizeof(g_systemBuf));
        // Sự kiện âm thanh tức thời (như tiếng vỗ tay) được reset về NONE sau khi bắn gói
        g_systemBuf[2] = SOUND_NONE;
        g_systemDirty = false;
    }

    g_urgentFlush = false;
}
