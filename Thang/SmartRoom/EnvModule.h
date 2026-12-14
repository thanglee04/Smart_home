#ifndef ENV_MODULE_H
#define ENV_MODULE_H

#include <Arduino.h>

// Cấu hình phiên bản bo mạch (đang bật sẵn cho Rev2)
// #define BOARD_REV1
#define BOARD_REV2

// Cấu trúc gói dữ liệu đầu ra để gửi sang module BLE và hiển thị
struct EnvData {
   float rawTemp;       // Nhiệt độ thô chưa lọc (°C)
   float temperature;   // Nhiệt độ đã lọc (°C)
   float humidity;     // Độ ẩm đã lọc (%)
   float pressure;     // Áp suất đã lọc (kPa)
   float heatIndex;    // Chỉ số nóng bức (°C)
   float dewPoint;     // Điểm sương (°C)
   float pressureSlope; // Độ dốc biến thiên áp suất (kPa/giờ)
   int weatherTrend;     // -1: Mưa/Dông, 0: Ổn định, 1: Quang đãng
   bool coolingActive; // Trạng thái thiết bị làm mát (LED/Relay quạt)
};

bool envInit(int relayPin);
void envSleep();       // Tắt cảm biến khi MCU vào chế độ Sleep
bool envWake();         // Bật lại cảm biến khi MCU thức dậy
void envUpdate();       // Lấy mẫu theo lịch, mỗi lượt đọc tối đa một đại lượng HS300x
bool envHasSample();
EnvData envGetData(); // Lấy dữ liệu môi trường mới nhất

#endif
