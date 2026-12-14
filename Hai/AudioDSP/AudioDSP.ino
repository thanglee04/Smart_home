#include <PDM.h>
#include <arduinoFFT.h>
#include <math.h>
#include <string.h>

// =====================================================
// DSP STAGE 8.3 - CLAP VS IMPACT + DOUBLE CLAP
// Arduino Nano 33 BLE Sense Rev2
// PDM 16 kHz | FFT 512 | frame 32 ms | ring 4096
// Nguong PHAT HIEN su kien: giu nguyen Stage 4.
// Moi thay doi so voi 8.2 duoc ghi o cuoi file (muc "THAY DOI").
// =====================================================

// ---------- 1. CAU HINH DSP ----------
#define SAMPLE_RATE            16000
#define FFT_SIZE          512
#define FRAME_MS             32
#define BIN_HZ           ((float)SAMPLE_RATE / FFT_SIZE)
#define RING_SIZE          4096
#define PDM_BUFFER_SIZE          256

#define BASELINE_FRAMES        100
#define SILENCE_FRAMES        4

// Stage 4 - KHONG DOI
#define MIN_ONSET_RMS     100.0f
#define MIN_END_RMS      65.0f
#define ONSET_MULTIPLIER    2.5f
#define END_MULTIPLIER    1.6f
#define HIGH_RMS_MULTIPLIER 1.5f
#define ADAPTIVE_NOISE    0

// Cat su kien keo dai (am thanh bat thuong keo dai van phai bao duoc).
// 31 frame ~ 1 giay. Dat 0 de tat.
#define MAX_EVENT_FRAMES           31

// ---------- 2. NGUONG PHAN LOAI ----------
// Lay tu KHOANG GIA TRI cua cac nhom da thu (65 dong co nhan + so lieu tong hop).
// CHUA kiem chung tren tap test rieng.
#define LONG_OTHER_MS         320     // >= nay va khong phai clap => OTHER
#define CLAP_MAX_MS         160     // dai hon => khong the la CLAP
#define CLAP_MIN_MS        64     // CLAP can >= 2 frame
#define CLAP_HIGH_MIN       1.4f    // clap da thu: HighPct 1.5 .. 60
#define CLAP_CEN_MIN        880.0f // clap da thu: centroid 880 .. 3763
#define CLAP_CEN_MAX         3870.0f // trung diem giua clap (3763) va impact cao (3974)

#define BRIGHT_HIGH_MIN       45.0f // va cham pho cao: HighPct 46..78
#define BRIGHT_CEN_MIN        3870.0f //         centroid 3974..5219

#define DULL_HIGH_MAX         1.0f   // va cham pho thap (ban/chai): HighPct 0.07..1.0
#define DULL_CEN_MAX          1300.0f

#define SURFACE_MAX_MS   32     // vo mat laptop: luon 1 frame
#define SURFACE_MID_MIN  90.0f //            MidPct 92..96
#define SURFACE_HIGH_MAX  5.5f
#define SURFACE_CEN_MIN  1100.0f //           centroid 1243..1507
#define SURFACE_CEN_MAX   1600.0f

// ---------- 3. DOUBLE CLAP ----------
// Khoang cach giua hai thoi diem BAT DAU, do bang SO FRAME (khong phu thuoc millis()).
#define DBL_MIN_MS         200
#define DBL_MAX_MS          900
#define AUDIO_EVENT_QUEUE_SIZE 8

// ---------- 4. PDM VA RING BUFFER ----------
int16_t pdmBuffer[PDM_BUFFER_SIZE];
int16_t ringBuffer[RING_SIZE];
volatile uint32_t writeIndex = 0;
volatile uint32_t readIndex = 0;
volatile uint32_t droppedSamples = 0;

float vReal[FFT_SIZE];
float vImag[FFT_SIZE];
float previousSpectrum[FFT_SIZE / 2 + 1];
float normalizedSpectrum[FFT_SIZE / 2 + 1];
float gWindowSum = 0.0f;

ArduinoFFT<float> FFT(vReal, vImag, FFT_SIZE, SAMPLE_RATE);

// ---------- 5. DAC TRUNG FRAME ----------

struct FrameFeatures {
   uint32_t timeMs, frameIdx;
   float rms, peak, peakFreq, peakAmp;
   float lowPct, midPct, highPct;
   float centroid, zcr, flux;
};

// ---------- 6. TRANG THAI ----------
uint32_t baselineCount = 0;
float baselineSum = 0.0f, noiseFloor = 0.0f;
float onsetThreshold = MIN_ONSET_RMS, endThreshold = MIN_END_RMS;
bool calibrationDone = false;

bool eventActive = false;
uint32_t eventStartMs = 0, eventStartFrame = 0, eventLastFrame = 0;
uint32_t silenceCount = 0, eventFrames = 0;

float sumRMS = 0, maxRMS = 0, maxPeak = 0;
float sumZCR = 0, maxZCR = 0, sumFlux = 0, maxFlux = 0;
float sumLow = 0, sumMid = 0, sumHigh = 0, sumCentroid = 0;
float peakFreqAtMaxRMS = 0, peakAmpAtMaxRMS = 0;
uint32_t highRMSFrames = 0;
float highRMSThreshold = 0, rmsFirst = 0, rmsLast = 0;
uint32_t maxRMSFrameIndex = 0;
uint32_t totalFramesProcessed = 0;

char currentLabel[32] = "unlabeled";
char eventLabel[32] = "unlabeled";
char labelBuf[32];
uint8_t labelLen = 0;

uint32_t procSumUs = 0, procMaxUs = 0, procCount = 0;
const char* ruleFired = "";

// ---------- 7. API SU KIEN AM THANH ----------
enum AudioEvent { EV_NONE, EV_CLAP, EV_DOUBLE_CLAP, EV_IMPACT, EV_OTHER };

AudioEvent audioEventQueue[AUDIO_EVENT_QUEUE_SIZE];
uint8_t audioQueueHead = 0, audioQueueTail = 0, audioQueueCount = 0;
uint32_t droppedAudioEvents = 0;

bool pendingClap = false;
uint32_t pendingClapFrame = 0;

void pushAudioEvent(AudioEvent e) {
  if (audioQueueCount >= AUDIO_EVENT_QUEUE_SIZE) { droppedAudioEvents++; return; }
  audioEventQueue[audioQueueHead] = e;
  audioQueueHead = (audioQueueHead + 1) % AUDIO_EVENT_QUEUE_SIZE;
  audioQueueCount++;
}

AudioEvent getAudioEvent() {
 if (audioQueueCount == 0) return EV_NONE;
 AudioEvent e = audioEventQueue[audioQueueTail];
 audioQueueTail = (audioQueueTail + 1) % AUDIO_EVENT_QUEUE_SIZE;
 audioQueueCount--;

    return e;
}

uint32_t getDroppedAudioEventCount() { return droppedAudioEvents; }

// ---------- 8. PDM CALLBACK ----------
void onPDMdata() {
 while (PDM.available() > 0) {
   int bytesAvailable = PDM.available();
   const int maxBytes = PDM_BUFFER_SIZE * (int)sizeof(int16_t);
   if (bytesAvailable > maxBytes) bytesAvailable = maxBytes;
   bytesAvailable -= bytesAvailable % 2;
   if (bytesAvailable <= 0) return;

        int bytesRead = PDM.read(pdmBuffer, bytesAvailable);
        if (bytesRead <= 0) return;
        int samplesRead = bytesRead / (int)sizeof(int16_t);

        for (int i = 0; i < samplesRead; i++) {
          if ((uint32_t)(writeIndex - readIndex) >= RING_SIZE) { droppedSamples++; continue; }
          ringBuffer[writeIndex % RING_SIZE] = pdmBuffer[i];
          writeIndex++;
        }
    }
}

// ---------- 9. LAY FRAME ----------
bool getFrame() {
  uint32_t r = readIndex;
  if ((uint32_t)(writeIndex - r) < FFT_SIZE) return false;
  for (int i = 0; i < FFT_SIZE; i++) {
    vReal[i] = (float)ringBuffer[(r + i) % RING_SIZE];
    vImag[i] = 0.0f;
  }
  readIndex = r + FFT_SIZE;
  return true;
}

// ---------- 10. XU LY FRAME ----------
void processFrame(FrameFeatures &f) {
 float mean = 0.0f, sumSquares = 0.0f, peakValue = 0.0f;
 int zeroCrossings = 0;

    for (int i = 0; i < FFT_SIZE; i++) mean += vReal[i];
    mean /= FFT_SIZE;

    for (int i = 0; i < FFT_SIZE; i++) {
      vReal[i] -= mean;
      float a = fabsf(vReal[i]);
      if (a > peakValue) peakValue = a;
      sumSquares += vReal[i] * vReal[i];
      if (i > 0 && ((vReal[i] >= 0.0f) != (vReal[i - 1] >= 0.0f))) zeroCrossings++;
    }
    f.rms = sqrtf(sumSquares / FFT_SIZE);
    f.peak = peakValue;
    f.zcr = (float)zeroCrossings / (FFT_SIZE - 1);

    FFT.windowing(FFTWindow::Hamming, FFTDirection::Forward);
    FFT.compute(FFTDirection::Forward);
    FFT.complexToMagnitude();

    float lowE = 0, midE = 0, highE = 0, totalE = 0, weightedE = 0, magSum = 0, maxMag = 0;
    int maxBin = 8;
    for (int i = 8; i <= FFT_SIZE / 2; i++) {
      float m = vReal[i], p = m * m;
      magSum += m;
      totalE += p;
      if (i <= 15)     lowE += p;
      else if (i <= 127) midE += p;
      else            highE += p;
      weightedE += (i * BIN_HZ) * p;
      if (m > maxMag) { maxMag = m; maxBin = i; }
    }
    if (totalE > 0.0f) {
      f.lowPct = 100.0f * lowE / totalE;
      f.midPct = 100.0f * midE / totalE;
      f.highPct = 100.0f * highE / totalE;
      f.centroid = weightedE / totalE;
    } else {
      f.lowPct = f.midPct = f.highPct = f.centroid = 0.0f;
    }
    f.peakFreq = maxBin * BIN_HZ;
    f.peakAmp = (gWindowSum > 0.0f) ? (2.0f * maxMag / gWindowSum) : 0.0f;

    for (int i = 0; i <= FFT_SIZE / 2; i++) normalizedSpectrum[i] = 0.0f;
    if (magSum > 0.0f) for (int i = 8; i <= FFT_SIZE / 2; i++) normalizedSpectrum[i] = vReal[i] / magSum;
    float fluxSum = 0.0f;
    for (int i = 8; i <= FFT_SIZE / 2; i++) {
      float d = normalizedSpectrum[i] - previousSpectrum[i];
      if (d > 0.0f) fluxSum += d * d;
      previousSpectrum[i] = normalizedSpectrum[i];
    }
    f.flux = sqrtf(fluxSum);

    f.timeMs = millis();
    f.frameIdx = totalFramesProcessed;
    totalFramesProcessed++;
}

// ---------- 11. QUAN LY SU KIEN ----------
void startEvent(const FrameFeatures &f) {
 eventActive = true;
 eventStartMs = f.timeMs;
 eventStartFrame = eventLastFrame = f.frameIdx;
 silenceCount = 0;
 eventFrames = 0;

    strncpy(eventLabel, currentLabel, sizeof(eventLabel) - 1);
    eventLabel[sizeof(eventLabel) - 1] = '\0';

    sumRMS = maxRMS = maxPeak = 0;
    sumZCR = maxZCR = sumFlux = maxFlux = 0;

    sumLow = sumMid = sumHigh = sumCentroid = 0;
    peakFreqAtMaxRMS = peakAmpAtMaxRMS = 0;
    highRMSFrames = 0;
    rmsFirst = rmsLast = 0;
    maxRMSFrameIndex = 0;
    highRMSThreshold = onsetThreshold * HIGH_RMS_MULTIPLIER;
}

void addFrameToEvent(const FrameFeatures &f) {
 if (eventFrames == 0) rmsFirst = f.rms;
 eventFrames++;
 rmsLast = f.rms;

    sumRMS += f.rms; sumZCR += f.zcr; sumFlux += f.flux;
    sumLow += f.lowPct; sumMid += f.midPct; sumHigh += f.highPct;
    sumCentroid += f.centroid;

    if (f.rms >= highRMSThreshold) highRMSFrames++;
    if (f.peak > maxPeak) maxPeak = f.peak;
    if (f.zcr > maxZCR) maxZCR = f.zcr;
    if (f.flux > maxFlux) maxFlux = f.flux;
    if (f.rms > maxRMS) {
      maxRMS = f.rms;
      maxRMSFrameIndex = eventFrames - 1;
      peakFreqAtMaxRMS = f.peakFreq;
      peakAmpAtMaxRMS = f.peakAmp;
    }
    eventLastFrame = f.frameIdx;
}

// ---------- 12. PHAN LOAI ----------
// Luat theo thu tu uu tien. Moi luat co ten (cot Rule) de truy vet.
const char* classifyEvent(uint32_t durationMs, float midPct, float highPct, float centroid) {
  if (durationMs > CLAP_MAX_MS) {
    if (durationMs >= LONG_OTHER_MS) { ruleFired = "LONG_OTHER"; return "OTHER"; }
    ruleFired = "GRAY_LONG"; return "UNCERTAIN";
  }
  if (highPct >= BRIGHT_HIGH_MIN && centroid >= BRIGHT_CEN_MIN)                  { ruleFired = "BRIGHT";
return "IMPACT"; }
  if (highPct <= DULL_HIGH_MAX && centroid <= DULL_CEN_MAX)                    { ruleFired = "DULL";
return "IMPACT"; }
  if (durationMs <= SURFACE_MAX_MS && midPct >= SURFACE_MID_MIN &&
      highPct <= SURFACE_HIGH_MAX &&
      centroid >= SURFACE_CEN_MIN && centroid <= SURFACE_CEN_MAX)                   { ruleFired =
"SURFACE"; return "IMPACT"; }
  if (durationMs >= CLAP_MIN_MS && highPct >= CLAP_HIGH_MIN &&
      centroid >= CLAP_CEN_MIN && centroid <= CLAP_CEN_MAX)                  { ruleFired = "CLAP_OK";
return "CLAP"; }
  ruleFired = "GRAY_ZONE";
  return "UNCERTAIN";
}

// ---------- 13. DOUBLE CLAP ----------
static inline uint32_t framesToMs(uint32_t fr) { return fr * FRAME_MS; }

void emitPendingSingleClap() {

    if (!pendingClap) return;
    pushAudioEvent(EV_CLAP);
    Serial.println("# SINGLE_CLAP");
    pendingClap = false;
}

// Goi sau moi frame. Bao SINGLE_CLAP ngay khi cua so het va khong co su kien nao
// BAT DAU trong cua so dang do (neu co thi cho no ket thuc de phan loai).
void serviceDoubleClapTimeout() {
  if (!pendingClap) return;
  if (framesToMs(totalFramesProcessed - pendingClapFrame) <= DBL_MAX_MS) return;
  if (eventActive && framesToMs(eventStartFrame - pendingClapFrame) <= DBL_MAX_MS) return;
  emitPendingSingleClap();
}

void updateAudioEvent(const char* label) {
 if (strcmp(label, "CLAP") == 0) {
   if (!pendingClap) {             // tieng vo dau tien
     pendingClap = true;
     pendingClapFrame = eventStartFrame;
     return;
   }
   uint32_t gap = framesToMs(eventStartFrame - pendingClapFrame);
   if (gap < DBL_MIN_MS) return;          // qua gan: tieng doi/vang cua cung mot cu vo
   if (gap <= DBL_MAX_MS) {              // hop le
     pushAudioEvent(EV_DOUBLE_CLAP);
     Serial.println("# DOUBLE_CLAP");
     pendingClap = false;
     return;
   }
   emitPendingSingleClap();            // qua muon: tieng cu la don, tieng nay la tieng dau moi
   pendingClap = true;
   pendingClapFrame = eventStartFrame;
   return;
 }

    // IMPACT / OTHER cat ngang cum vo tay. UNCERTAIN khong mang thong tin nen khong cat.
    if (strcmp(label, "IMPACT") == 0)    { emitPendingSingleClap(); pushAudioEvent(EV_IMPACT); }
    else if (strcmp(label, "OTHER") == 0) { emitPendingSingleClap(); pushAudioEvent(EV_OTHER); }
}

// ---------- 14. IN SU KIEN ----------
void printEvent() {
 if (eventFrames == 0) return;

    float count = (float)eventFrames;
    uint32_t durationMs = (eventLastFrame - eventStartFrame + 1) * FRAME_MS;

    float rmsMean = sumRMS / count;
    float lowMean = sumLow / count, midMean = sumMid / count, highMean = sumHigh / count;
    float centroidMean = sumCentroid / count;

    float rmsPeakRatio = (rmsMean > 0.0f) ? maxRMS / rmsMean : 0.0f;
    float highRMSRatio = (float)highRMSFrames / count;
    float rmsRiseRatio = (rmsFirst > 0.0f) ? maxRMS / rmsFirst : 0.0f;
    float rmsEndRatio = (maxRMS > 0.0f) ? rmsLast / maxRMS : 0.0f;

 float rmsPeakPosition = (eventFrames > 1) ? (float)maxRMSFrameIndex / (float)(eventFrames - 1) :
0.0f;

    const char* label = classifyEvent(durationMs, midMean, highMean, centroidMean);

    Serial.print(eventStartMs);      Serial.print(',');
    Serial.print(durationMs);        Serial.print(',');
    Serial.print(eventFrames);        Serial.print(',');
    Serial.print(rmsMean, 2);        Serial.print(',');
    Serial.print(maxRMS, 2);          Serial.print(',');
    Serial.print(maxPeak, 2);        Serial.print(',');
    Serial.print(peakFreqAtMaxRMS, 2); Serial.print(',');
    Serial.print(peakAmpAtMaxRMS, 4); Serial.print(',');
    Serial.print(lowMean, 2);        Serial.print(',');
    Serial.print(midMean, 2);        Serial.print(',');
    Serial.print(highMean, 2);       Serial.print(',');
    Serial.print(centroidMean, 2);     Serial.print(',');
    Serial.print(sumZCR / count, 5); Serial.print(',');
    Serial.print(maxZCR, 5);         Serial.print(',');
    Serial.print(sumFlux / count, 6); Serial.print(',');
    Serial.print(maxFlux, 6);        Serial.print(',');
    Serial.print(droppedSamples);       Serial.print(',');
    Serial.print(rmsPeakRatio, 3);     Serial.print(',');
    Serial.print(highRMSThreshold, 2); Serial.print(',');
    Serial.print(highRMSFrames);        Serial.print(',');
    Serial.print(highRMSRatio, 3);     Serial.print(',');
    Serial.print(rmsFirst, 2);      Serial.print(',');
    Serial.print(rmsLast, 2);       Serial.print(',');
    Serial.print(rmsRiseRatio, 3);    Serial.print(',');
    Serial.print(rmsEndRatio, 3);      Serial.print(',');
    Serial.print(rmsPeakPosition, 3); Serial.print(',');
    Serial.print(ruleFired);       Serial.print(',');
    Serial.print(label);        Serial.print(',');
    Serial.println(eventLabel);

    updateAudioEvent(label);
}

// ---------- 15. PHAT HIEN SU KIEN ----------
void closeEvent() {
  printEvent();
  eventActive = false;
  silenceCount = 0;
}

void detectEvent(const FrameFeatures &f) {
 if (!eventActive) {
   if (f.rms >= onsetThreshold) {
     startEvent(f);
     addFrameToEvent(f);
   }
#if ADAPTIVE_NOISE
   else {
     noiseFloor = 0.995f * noiseFloor + 0.005f * f.rms;
     onsetThreshold = noiseFloor * ONSET_MULTIPLIER;
     endThreshold = noiseFloor * END_MULTIPLIER;

      if (onsetThreshold < MIN_ONSET_RMS) onsetThreshold = MIN_ONSET_RMS;
      if (endThreshold < MIN_END_RMS) endThreshold = MIN_END_RMS;
      if (endThreshold >= onsetThreshold) endThreshold = onsetThreshold * 0.6f;
   }
#endif
   return;
 }

  if (f.rms >= endThreshold) {
    silenceCount = 0;
    addFrameToEvent(f);
#if MAX_EVENT_FRAMES > 0
    if (eventFrames >= MAX_EVENT_FRAMES) closeEvent();
#endif
  } else if (++silenceCount >= SILENCE_FRAMES) {
    closeEvent();
  }
}

// ---------- 16. CALIBRATION ----------
void calibrateNoise(const FrameFeatures &f) {
 baselineSum += f.rms;
 baselineCount++;
 if (baselineCount < BASELINE_FRAMES) return;

    noiseFloor = baselineSum / baselineCount;
    onsetThreshold = noiseFloor * ONSET_MULTIPLIER;
    endThreshold = noiseFloor * END_MULTIPLIER;
    if (onsetThreshold < MIN_ONSET_RMS) onsetThreshold = MIN_ONSET_RMS;
    if (endThreshold < MIN_END_RMS) endThreshold = MIN_END_RMS;
    if (endThreshold >= onsetThreshold) endThreshold = onsetThreshold * 0.6f;
    calibrationDone = true;

    Serial.println();
    Serial.println("# CALIBRATION_DONE");
    Serial.print("# NoiseFloor_RMS=");    Serial.println(noiseFloor, 2);
    Serial.print("# OnsetThreshold=");   Serial.println(onsetThreshold, 2);
    Serial.print("# EndThreshold=");     Serial.println(endThreshold, 2);
    Serial.print("# High_RMS_Threshold="); Serial.println(onsetThreshold * HIGH_RMS_MULTIPLIER, 2);
    Serial.println("# READY_FOR_AUDIO_EVENTS");
    Serial.println("# Go nhan + Enter, dang lop-khoangcach-nguoi-tap, vd: clap-1m-A-train");
    Serial.println();
}

// ---------- 17. NHAN SERIAL ----------
void pollSerialLabel() {
 while (Serial.available() > 0) {
   char c = (char)Serial.read();
   if (c == '\r') continue;
   if (c == '\n') {
     if (labelLen > 0) {
       labelBuf[labelLen] = '\0';
       strncpy(currentLabel, labelBuf, sizeof(currentLabel) - 1);
       currentLabel[sizeof(currentLabel) - 1] = '\0';
       Serial.print("# LABEL=");
       Serial.println(currentLabel);

          }
          labelLen = 0;
        } else if (labelLen < sizeof(labelBuf) - 1) {
          labelBuf[labelLen++] = c;
        }
    }
}

// ---------- 18. SETUP ----------
void setup() {
 Serial.begin(115200);
 uint32_t startWait = millis();
 while (!Serial && (millis() - startWait < 4000)) delay(10);

    for (int i = 0; i < FFT_SIZE; i++)
      gWindowSum += 0.54f - 0.46f * cosf(2.0f * PI * i / (FFT_SIZE - 1));

    Serial.println("# DSP STAGE 8.3 - CLAP VS IMPACT + DOUBLE CLAP");
    Serial.println("# Keep quiet during first 3.2 seconds");
    Serial.println("# Detection thresholds unchanged from Stage 4");
    Serial.println("# Classes: CLAP, IMPACT, UNCERTAIN, OTHER");
    Serial.println("# Double clap: 200-900 ms between starts (frame-based)");
    Serial.println();
    Serial.println(
     "Start_ms,Duration_ms,Frames,RMS_mean,RMS_max,Peak_max,"
     "PeakFreq_at_RMSmax,PeakAmp_at_RMSmax,LowPct_mean,MidPct_mean,HighPct_mean,"
     "Centroid_mean,ZCR_mean,ZCR_max,Flux_mean,Flux_max,Dropped,"
     "RMS_peak_ratio,High_RMS_threshold,High_RMS_frames,High_RMS_ratio,"
     "RMS_first,RMS_last,RMS_rise_ratio,RMS_end_ratio,RMS_peak_position,"
     "Rule,Class,Label");

    PDM.onReceive(onPDMdata);
    PDM.setBufferSize(512);
    // Doi gain => doi RMS va cac dac trung => phai thu lai du lieu.

    if (!PDM.begin(1, SAMPLE_RATE)) {
      Serial.println("# ERROR: PDM microphone failed to start");
      while (1) delay(1000);
    }
    Serial.println("# PDM microphone started");
}

// ---------- 19. LOOP ----------
void loop() {
 pollSerialLabel();
 if (!getFrame()) return;

    FrameFeatures features;
    uint32_t t0 = micros();
    processFrame(features);
    uint32_t dt = micros() - t0;

    if (!calibrationDone) { calibrateNoise(features); return; }

    procSumUs += dt;
    if (dt > procMaxUs) procMaxUs = dt;

    procCount++;

    detectEvent(features);
    serviceDoubleClapTimeout();

    if (procCount >= 500 && !eventActive) {
      Serial.print("# PROC_US avg="); Serial.print(procSumUs / procCount);
      Serial.print(" max=");      Serial.print(procMaxUs);
      Serial.print(" droppedSamples="); Serial.print(droppedSamples);
      Serial.print(" droppedAudioEvents="); Serial.println(droppedAudioEvents);
      procSumUs = procMaxUs = procCount = 0;
    }

}
