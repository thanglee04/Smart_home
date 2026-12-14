#ifndef BLE_MODULE_H
#define BLE_MODULE_H

#include <Arduino.h>
#include <ArduinoBLE.h>

// ============================================================================
// BLE GATT UUIDs (128-bit lowercase - chuẩn tương thích Web Bluetooth & nRF)
// ============================================================================
#define BLE_SMART_ROOM_SERVICE_UUID "19b10000-e8f2-537e-4f6c-d104768a1214"
#define BLE_CHAR_ENV_UUID             "19b10001-e8f2-537e-4f6c-d104768a1214"
#define BLE_CHAR_OPTICAL_UUID           "19b10002-e8f2-537e-4f6c-d104768a1214"
#define BLE_CHAR_SYSTEM_UUID            "19b10003-e8f2-537e-4f6c-d104768a1214"
#define BLE_CHAR_COMMAND_UUID             "19b10004-e8f2-537e-4f6c-d104768a1214"

// ============================================================================
// Các kiểu liệt kê (Enums) dùng chung cho toàn nhóm khi ghép code
// ============================================================================

// Chế độ hoạt động của phòng (FSM)
enum RoomMode : uint8_t {
 MODE_NORMAL = 0, // Bình thường
 MODE_SECURITY = 1, // An ninh (Đi vắng)
 MODE_ECO       = 2 // Tiết kiệm điện
};

// Xu hướng thời tiết cục bộ theo độ dốc áp suất
enum WeatherTrend : uint8_t {
     WEATHER_STABLE          = 0, // Ổn định
     WEATHER_RISING_CLEAR = 1, // Áp suất tăng - Quang đãng
     WEATHER_FALLING_RAIN = 2 // Áp suất giảm - Có khả năng mưa
};

// Mức đánh giá tiện nghi nhiệt (Heat Index)
enum ComfortLevel : uint8_t {
     COMFORT_OK      = 0, // Dễ chịu
     COMFORT_WARM         = 1, // Hơi nóng
     COMFORT_HOT      = 2, // Nóng bức
     COMFORT_DANGER = 3 // Nguy hiểm nhiệt
};

// Chế độ điều khiển Quạt / Điều hòa mô phỏng (Hysteresis)
enum FanControlMode : uint8_t {
     FAN_MODE_AUTO_HYSTERESIS = 0, // Tự động theo thuật toán Hysteresis
     FAN_MODE_MANUAL_ON            = 1, // Bật cưỡng bức từ Web
     FAN_MODE_MANUAL_OFF           = 2 // Tắt cưỡng bức từ Web
};

// Cử chỉ tay từ cảm biến APDS9960
enum GestureDir : uint8_t {
     GESTURE_NONE = 0,
     GESTURE_UP    = 1,
     GESTURE_DOWN = 2,
     GESTURE_LEFT = 3,
     GESTURE_RIGHT = 4
};
// Trạng thái cảnh báo an ninh
enum AlarmState : uint8_t {
     ALARM_NONE         = 0, // An toàn
     ALARM_ABNORMAL_SOUND = 1, // Tiếng động mạnh / kính vỡ khi đi vắng
     ALARM_FIRE_SIREN      = 2, // Phát hiện tiếng còi báo cháy / tần số cao
     ALARM_HIGH_TEMP        = 3 // Nhiệt độ vượt ngưỡng nguy hiểm
};

// Sự kiện âm thanh từ Micro PDM + FFT
enum SoundEvent : uint8_t {
     SOUND_NONE        = 0, // Yên tĩnh / bình thường
     SOUND_CLAP        = 1, // Tiếng vỗ tay bật/tắt thiết bị
     SOUND_IMPACT_GLASS = 2, // Tiếng va đập lớn / kính vỡ
     SOUND_SIREN       = 3 // Tiếng còi hú / báo động
};

// Mã lệnh điều khiển từ Web Bluetooth gửi xuống mạch
enum BleCmdType : uint8_t {
     CMD_SET_ROOM_MODE         = 0x01, // param1: RoomMode (0..2)
     CMD_SET_LIGHT_MODE = 0x02, // param1: 0 = Auto ánh sáng, 1 = Thủ công
     CMD_SET_LIGHT_MANUAL = 0x03, // param1: 0/1 (Tắt/Bật), param2: PWM (0..100%)
     CMD_RESET_ALARM        = 0x04, // Xóa cảnh báo an ninh
     CMD_SET_FAN_MODE        = 0x05, // param1: FanControlMode (0..2)
     CMD_REQUEST_SYNC        = 0xFF // Yêu cầu mạch đồng bộ toàn bộ dữ liệu ngay
};

struct BleCommand {
     uint8_t type;
     uint8_t param1;
     uint8_t param2;
};

typedef void (*BleCommandCallback)(const BleCommand& cmd);
// ============================================================================
// API Công khai của Module BLE (dành cho các thành viên gọi trong loop/setup)
// ============================================================================

// Khởi tạo phần cứng BLE, GATT Service & bắt đầu phát sóng Advertising
bool bleInit(const char* deviceName = "SmartRoom-N1");

// Gọi liên tục trong loop() - KHÔNG chặn (non-blocking), xử lý kết nối & gửi định kỳ
void blePoll();
void bleClearSensorData();

// Kiểm tra hiện có điện thoại/máy tính nào đang kết nối BLE không
bool bleIsConnected();

// Đăng ký hàm nhận lệnh điều khiển từ Web gửi xuống (cho module FSM trung tâm)
void bleRegisterCommandCallback(BleCommandCallback callback);

// Tùy chỉnh chu kỳ bắn gói tin định kỳ (mặc định: 1000ms, chế độ Eco có thể đặt 3000ms)
void bleSetUpdateInterval(uint32_t intervalMs);

// Bật/tắt phát sóng BLE khi test chế độ Ngủ sâu (dành cho bạn đo Năng lượng)
void bleSetAdvertisingEnabled(bool enabled);

// 1. Dành cho module Cảm biến Môi trường & Tiện nghi (Hân)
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
     FanControlMode fanMode = FAN_MODE_AUTO_HYSTERESIS
);

// 2. Dành cho module Quang học & Cử chỉ (APDS9960)
void bleSetOptical(
     uint16_t ambientLux,
     uint8_t ledPwmPct,
     bool isManualMode,
     bool isLightOn,
     GestureDir lastGesture = GESTURE_NONE
);

// Báo ngay lập tức khi vừa có cử chỉ vẫy tay (kể cả vẫy cùng 1 hướng liên tiếp)
void bleReportGesture(GestureDir gesture);

// 3. Dành cho module Tích hợp FSM & Xử lý Âm thanh (PDM + FFT)
void bleSetSystemStatus(
     RoomMode roomMode,
     AlarmState alarmState,
     SoundEvent soundEvent,
     uint8_t soundLevelPct
);

// Báo ngay lập tức khi phát hiện tiếng vỗ tay hoặc âm thanh lạ
void bleReportSoundEvent(SoundEvent event, uint8_t soundLevelPct);

// Kích hoạt bắn gói cảnh báo khẩn cấp NGAY LẬP TỨC không chờ chu kỳ định kỳ
void bleTriggerUrgentAlert(AlarmState alarmState, SoundEvent causeEvent, uint8_t soundLevelPct = 100);

// Ép gửi đồng bộ cả 3 gói dữ liệu ngay lập tức
void bleForceSyncNow();
#endif // BLE_MODULE_H
