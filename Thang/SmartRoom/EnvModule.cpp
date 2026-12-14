#include "EnvModule.h"
#include <math.h>
#include <Arduino_LPS22HB.h>

#if defined(BOARD_REV1)
 #include <Arduino_HTS221.h>
#elif defined(BOARD_REV2)
 #include <Arduino_HS300x.h>
#endif

static const int FILTER_SIZE = 10;
static const unsigned long SAMPLE_INTERVAL_MS = 500;
static const unsigned long TREND_INTERVAL_MS = 60000;
static const float PRESSURE_SLOPE_THRESHOLD = 0.15;
static const float HI_ON_THRESHOLD       = 32.0;
static const float HI_OFF_THRESHOLD       = 29.5;

static EnvData currentData;
static int controlPin = D4;
static float tempBuf[FILTER_SIZE], humBuf[FILTER_SIZE], pressBuf[FILTER_SIZE];

static float tempSum = 0, humSum = 0, pressSum = 0;
static int bufIndex = 0, sampleCount = 0;

static float baselinePressure = 0.0;
static bool hasBaseline = false;
static unsigned long lastSampleTime = 0, lastTrendTime = 0;
static bool waitingForHumidity = false;
static float pendingTemperature;

bool envInit(int relayPin) {
 controlPin = relayPin;
 pinMode(controlPin, OUTPUT);
 digitalWrite(controlPin, LOW);

    for (int i = 0; i < FILTER_SIZE; i++) {
      tempBuf[i] = humBuf[i] = pressBuf[i] = 0.0;
    }
    tempSum = humSum = pressSum = 0.0;
    bufIndex = sampleCount = 0;
    hasBaseline = false;
    // Giữ bộ nhớ vùng trễ qua một lượt tạm dừng, xóa các mẫu cũ.
    const bool previousCooling = currentData.coolingActive;
    currentData = {};
    currentData.coolingActive = previousCooling;
    waitingForHumidity = false;
    lastSampleTime = millis();

    if (!envWake()) return false;
    // Tránh vòng chờ ONE_SHOT trong thư viện khi lỗi I2C.
    BARO.setOutputRate(RATE_10_HZ);
    return true;
}

void envSleep() {
#if defined(BOARD_REV1)
  HTS.end();
#elif defined(BOARD_REV2)
  HS300x.end();
#endif
  BARO.end();
}

bool envWake() {
#if defined(BOARD_REV1)
  return (HTS.begin() && BARO.begin());
#elif defined(BOARD_REV2)
  return (HS300x.begin() && BARO.begin());
#else
  return false;
#endif
}

static void applyMovingAverage(float rawT, float rawH, float rawP) {
 tempSum -= tempBuf[bufIndex];
 humSum -= humBuf[bufIndex];
 pressSum -= pressBuf[bufIndex];

    tempBuf[bufIndex] = rawT;
    humBuf[bufIndex] = rawH;
    pressBuf[bufIndex] = rawP;

    tempSum += rawT;
    humSum += rawH;
    pressSum += rawP;

    bufIndex = (bufIndex + 1) % FILTER_SIZE;

    if (sampleCount < FILTER_SIZE) sampleCount++;

    currentData.rawTemp    = rawT;
    currentData.temperature = tempSum / sampleCount;
    currentData.humidity = humSum / sampleCount;
    currentData.pressure = pressSum / sampleCount;
}

static float calcDewPoint(float T, float RH) {
  const float a = 17.625;
  const float b = 243.04;
  float alpha = log(RH / 100.0) + (a * T) / (b + T);
  return (b * alpha) / (a - alpha);
}

static float calcHeatIndex(float T, float RH) {
  if (T < 26.7 || RH < 40.0) return T;
  float Tf = T * 1.8 + 32.0;
  float HIf = -42.379 + 2.04901523 * Tf + 10.14333127 * RH
           - 0.22475541 * Tf * RH - 0.00683783 * Tf * Tf
           - 0.05481717 * RH * RH + 0.00122874 * Tf * Tf * RH
           + 0.00085282 * Tf * RH * RH - 0.00000199 * Tf * Tf * RH * RH;
  return (HIf - 32.0) / 1.8;
}

static void updatePressureTrend(unsigned long now) {
 if (!hasBaseline && sampleCount >= FILTER_SIZE) {
   baselinePressure = currentData.pressure;
   lastTrendTime = now;
   hasBaseline = true;
   currentData.pressureSlope = 0.0;
   currentData.weatherTrend = 0;
   return;
 }

    if (hasBaseline && (now - lastTrendTime >= TREND_INTERVAL_MS)) {
      float deltaP = currentData.pressure - baselinePressure;
      float deltaHours = (now - lastTrendTime) / 3600000.0;
      currentData.pressureSlope = deltaP / deltaHours;

        if (currentData.pressureSlope <= -PRESSURE_SLOPE_THRESHOLD) {
          currentData.weatherTrend = -1;
        } else if (currentData.pressureSlope >= PRESSURE_SLOPE_THRESHOLD) {
          currentData.weatherTrend = 1;
        } else {
          currentData.weatherTrend = 0;
        }

        baselinePressure = currentData.pressure;
        lastTrendTime = now;
    }
}

static void applyHysteresis() {
    if (currentData.heatIndex >= HI_ON_THRESHOLD) {
        currentData.coolingActive = true;
    } else if (currentData.heatIndex <= HI_OFF_THRESHOLD) {
        currentData.coolingActive = false;
    }
    // Đồng bộ cả D4 sau khi khôi phục trong vùng trễ.
    digitalWrite(controlPin, currentData.coolingActive ? HIGH : LOW);
}

void envUpdate() {
    // Mỗi lần đọc HS300x mất khoảng 36 ms. Nhường một lượt cho BLE và FFT.
    const unsigned long now = millis();
    if (!waitingForHumidity) {
        if (now - lastSampleTime < SAMPLE_INTERVAL_MS) return;
        lastSampleTime = now;
#if defined(BOARD_REV1)
        pendingTemperature = HTS.readTemperature();
#else
        pendingTemperature = HS300x.readTemperature();
#endif
        waitingForHumidity = true;
        return;
    }
    waitingForHumidity = false;
#if defined(BOARD_REV1)
    const float rawH = HTS.readHumidity();
#else
    const float rawH = HS300x.readHumidity();
#endif
    const float rawP = BARO.readPressure(KILOPASCAL);
    if (!isfinite(pendingTemperature) || !isfinite(rawH) || rawH <= 0 || rawH > 100 ||
        !isfinite(rawP) || rawP < 26 || rawP > 126) {
        if (Serial) Serial.println("ENV: invalid sample");
        return;
    }

    applyMovingAverage(pendingTemperature, rawH, rawP);
    currentData.dewPoint = calcDewPoint(currentData.temperature, currentData.humidity);
    currentData.heatIndex = calcHeatIndex(currentData.temperature, currentData.humidity);
    updatePressureTrend(now);
    applyHysteresis();
}

bool envHasSample() {
    return sampleCount > 0;
}

EnvData envGetData() {
  return currentData;
}
