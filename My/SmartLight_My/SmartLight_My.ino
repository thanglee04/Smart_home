#include "optics_control.h"

unsigned long lastPrintMs = 0;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000);

    if (!opticsInit()) {
        Serial.println("LOI: Khong tim thay cam bien APDS9960!");
        while (1);
    }
    Serial.println("=== MODULE QUANG HOC & CU CHI SAN SANG ===");
    Serial.println("Vay TRAI/PHAI: Doi che do (Normal/Security/Eco)");
    Serial.println("Vay LEN/XUONG: Tang/Giam do sang hoac Bat/Tat");
}

void loop() {
    opticsUpdate();

    // In ngay khi phát hiện cử chỉ tay
    OpticsGesture g = opticsPopGesture();
    if (g != OPTICS_GESTURE_NONE) {
        const char* gNames[] = {"NONE", "LEN (UP)", "XUONG (DOWN)", "TRAI (LEFT)", "PHAI (RIGHT)"};
        Serial.print(">>> NHAN CU CHI: ");
        Serial.println(gNames[g]);
    }

    // In thông số định kỳ mỗi 500ms
    if (millis() - lastPrintMs >= 500) {
        lastPrintMs = millis();
        const char* modeNames[] = {"NORMAL", "SECURITY", "ECO"};

        Serial.print("Che do: ");
        Serial.print(modeNames[opticsGetRoomMode()]);
        Serial.print(" | Den: ");
        Serial.print(opticsIsManualMode() ? "Manual" : "Auto");
        Serial.print(" | Lux: ");
        Serial.print(opticsGetLux());
        Serial.print(" | PWM: ");
        Serial.print(opticsGetPwmPercent());
        Serial.println("%");
    }
}
