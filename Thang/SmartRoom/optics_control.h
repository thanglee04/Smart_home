#ifndef OPTICS_CONTROL_H

#define OPTICS_CONTROL_H

#include <Arduino.h>

// Đồng bộ 100% mã số với RoomMode trong ble_module.h của Hiếu
enum OpticsRoomMode : uint8_t {
     OPTICS_MODE_NORMAL = 0, // Bình thường (Đèn trắng)
     OPTICS_MODE_SECURITY = 1, // An ninh / Đi vắng (Đèn xanh dương)
     OPTICS_MODE_ECO         = 2 // Tiết kiệm điện (Đèn vàng dịu, giới hạn 50% sáng)
};

// Đồng bộ 100% mã số với GestureDir trong ble_module.h (đổi tên tiền tố để tránh lỗi trùng với Arduino_APDS9960.h)
enum OpticsGesture : uint8_t {
     OPTICS_GESTURE_NONE = 0,
     OPTICS_GESTURE_UP       = 1,
     OPTICS_GESTURE_DOWN = 2,
     OPTICS_GESTURE_LEFT = 3,
     OPTICS_GESTURE_RIGHT = 4
};

// Khởi tạo APDS9960 & chân PWM (D3, D5, D6)
bool opticsInit();

// Gọi liên tục trong loop()
void opticsUpdate();
void opticsSuspend();
void opticsToggleLight();
bool opticsHasSample();

// --- Các hàm GETTER (lấy dữ liệu đẩy lên BLE / in Serial) ---
uint16_t        opticsGetLux();       // Số đếm Clear đã lọc, chưa hiệu chuẩn lux
uint8_t        opticsGetPwmPercent(); // Độ sáng LED hiện tại (0 - 100%)
bool          opticsIsManualMode();    // false = Auto, true = Manual
bool          opticsIsLightOn();    // true = Bật, false = Tắt
OpticsRoomMode opticsGetRoomMode();           // Chế độ phòng hiện tại

OpticsGesture opticsPopGesture();            // Lấy cử chỉ vừa vẫy (tự reset về NONE sau khi đọc)

// --- Các hàm SETTER (nhận lệnh từ Web Bluetooth / FSM trung tâm) ---
void opticsSetRoomMode(OpticsRoomMode mode);
void opticsSetLightMode(bool manualMode);
void opticsSetLightManual(bool lightOn, uint8_t pwmPct);

#endif
