/*
  ================================================================================
  🔧 Stage 1：按鈕聲光自檢程式 (Hardware Check — ESP32-C3 Super Mini 專用版)
  課程：《AI 創意程式設計：按鈕無限城》單元三 ‧ 首次燒錄驗收專用

  🎯 本程式用途（驗收 3 大硬體功能，全過關就能安心鎖螺絲封盒！）：
    1. 開機自動播放 Do-Mi-Sol-高Do 旋律 ＋ 按鈕 LED 閃爍 3 下（驗證蜂鳴器＋LED）
    2. 每拍一下大按鈕：LED 立即亮起 ＋ 蜂鳴器依序彈出「升階音階」（驗證微動開關＋非阻塞防彈跳）
    3. 長按大按鈕 2 秒：播放「過關慶祝音樂」（預告單鍵長按魔法！）
    4. 開啟序列埠監控（115200 baud）可即時看到拍擊次數、按住毫秒數與電池電壓

  🔌 硬體標準接線（ESP32-C3 Super Mini，完全避開 GPIO2 / GPIO8 / GPIO9 開機腳！）：
    - 電源模組：5V (紅線)、G (GND 黑線)  ⚠️ 14500 鋰電池切勿接 3.3V！
      └ 建議將 220~470µF 電解電容直接跨焊在主板背面 5V(長腳+) 與 G(條紋短腳-) 相鄰焊點
    - 按鈕模組（右側最上連續 3 孔）：
      └ GPIO5 (藍線 LED+)、GPIO6 (綠線微動，零開機禁忌！)、GPIO7 (咖啡線虛擬GND)
    - 蜂鳴器（左側第 4、5 孔）：
      └ GPIO4 (橘線 +)、GPIO3 (黑線虛擬GND)
    - 電量偵測（左側第 8 孔）：
      └ GPIO0 (A0 / ADC1_CH0) 接「兩顆 100kΩ 做 1:1 分壓」（開關後 5V — 100kΩ — A0 — 100kΩ — GND）

  ⚠️ 編譯與燒錄小提醒：
    - 原生 USB 免裝驅動！Arduino IDE 請開啟「USB CDC On Boot: Enabled」
    - arduino-cli 燒錄 FQBN：esp32:esp32:esp32c3:CDCOnBoot=cdc
    - loop() 全程使用 millis() 非阻塞設計，絕不使用 delay()！
  ================================================================================
*/

#include <Arduino.h>

// 音符結構定義放最上方，避免 Arduino 自動產生函式原型時找不到型別
struct NoteStep {
  uint16_t freq;      // 頻率 Hz（0 代表休止符）
  uint16_t duration;  // 持續毫秒 ms
};

// ==================== 1. 硬體腳位定義（與實體線色 100% 對應）====================
const uint8_t PIN_LED       = 5;  // GPIO5 (藍線)   按鈕內部 LED 正極 (+)
const uint8_t PIN_BUTTON    = 6;  // GPIO6 (綠線)   微動開關訊號（INPUT_PULLUP，非開機腳！）
const uint8_t PIN_BTN_VGND  = 7;  // GPIO7 (咖啡線) 按鈕 ＆ LED 共用虛擬接地 (0V)
const uint8_t PIN_BUZZER    = 4;  // GPIO4 (橘線)   無源蜂鳴器正極 (+)
const uint8_t PIN_BUZZ_VGND = 3;  // GPIO3 (黑線)   蜂鳴器虛擬接地（靜音時轉 INPUT 消底噪）
const uint8_t PIN_BAT_ADC   = 0;  // GPIO0 (A0/ADC1) 接兩顆 100kΩ (1:1分壓) 測 14500 電池電量

// ==================== 1.5 標配強化：GPIO0 (ADC1) 鋰電池電量偵測 ====================
// 外部兩顆 100kΩ 組成 1:1 分壓（分壓比 = 2.0），4.2V 滿電降為 2.1V 安全進入 ADC1
const float BAT_DIVIDER_RATIO = 2.00f;
const float BAT_MAX_VOLTAGE   = 4.20f;
const float BAT_MIN_VOLTAGE   = 3.30f;
unsigned long lastBatReportMs = 0;

float readBatteryVoltage() {
  long sumMv = 0;
  for (int i = 0; i < 8; i++) {
    sumMv += analogReadMilliVolts(PIN_BAT_ADC);
  }
  float avgMv = sumMv / 8.0f;
  return (avgMv / 1000.0f) * BAT_DIVIDER_RATIO;
}

int calcBatteryPercent(float v) {
  if (v <= BAT_MIN_VOLTAGE) return 0;
  if (v >= BAT_MAX_VOLTAGE) return 100;
  return (int)((v - BAT_MIN_VOLTAGE) / (BAT_MAX_VOLTAGE - BAT_MIN_VOLTAGE) * 100.0f + 0.5f);
}

void reportBatteryToSerial() {
  float v = readBatteryVoltage();
  if (v < 2.20f) {
    Serial.println("🔋 [GPIO0 電量偵測] 讀值偏低（尚未接兩顆 100kΩ 分壓電阻，不影響正常使用）");
  } else {
    int pct = calcBatteryPercent(v);
    Serial.print("🔋 [GPIO0 電量偵測] 目前電壓 = ");
    Serial.print(v, 2);
    Serial.print(" V（約 ");
    Serial.print(pct);
    Serial.println("%）");
  }
}

// ==================== 2. 非阻塞音效播放器（不使用 delay）====================
const NoteStep MELODY_BOOT[] = {
  {523, 100}, {659, 100}, {784, 100}, {1047, 220}
};

const NoteStep MELODY_VICTORY[] = {
  {523, 90}, {659, 90}, {784, 90}, {1047, 140}, {784, 90}, {1047, 280}
};

const uint16_t SCALE_NOTES[8] = {523, 587, 659, 698, 784, 880, 988, 1047};

const NoteStep* activeMelody = nullptr;
uint8_t melodyLength = 0;
uint8_t melodyIndex = 0;
unsigned long toneEndMs = 0;
bool isTonePlaying = false;

void stopBuzzerClean() {
  noTone(PIN_BUZZER);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUZZ_VGND, INPUT); // 靜音時切為高阻抗，徹底消除微弱底噪！
  isTonePlaying = false;
}

void startSingleTone(uint16_t freq, uint16_t durationMs) {
  activeMelody = nullptr;
  melodyLength = 0;
  if (freq == 0) {
    stopBuzzerClean();
    return;
  }
  pinMode(PIN_BUZZ_VGND, OUTPUT);
  digitalWrite(PIN_BUZZ_VGND, LOW);
  tone(PIN_BUZZER, freq);
  toneEndMs = millis() + durationMs;
  isTonePlaying = true;
}

void startMelody(const NoteStep* melody, uint8_t len) {
  activeMelody = melody;
  melodyLength = len;
  melodyIndex = 0;
  if (len > 0) {
    if (melody[0].freq > 0) {
      pinMode(PIN_BUZZ_VGND, OUTPUT);
      digitalWrite(PIN_BUZZ_VGND, LOW);
      tone(PIN_BUZZER, melody[0].freq);
    } else {
      stopBuzzerClean();
    }
    toneEndMs = millis() + melody[0].duration;
    isTonePlaying = true;
  }
}

void updateAudio() {
  if (!isTonePlaying) return;
  if ((long)(millis() - toneEndMs) < 0) return;

  if (activeMelody != nullptr && (melodyIndex + 1) < melodyLength) {
    melodyIndex++;
    uint16_t f = activeMelody[melodyIndex].freq;
    uint16_t d = activeMelody[melodyIndex].duration;
    if (f > 0) {
      pinMode(PIN_BUZZ_VGND, OUTPUT);
      digitalWrite(PIN_BUZZ_VGND, LOW);
      tone(PIN_BUZZER, f);
    } else {
      noTone(PIN_BUZZER);
    }
    toneEndMs = millis() + d;
  } else {
    activeMelody = nullptr;
    stopBuzzerClean();
  }
}

// ==================== 3. 非阻塞 LED 閃爍狀態 ====================
uint8_t blinkRemaining = 0;
unsigned long blinkNextMs = 0;
bool blinkPhaseOn = false;

void triggerLedBlink(uint8_t times) {
  blinkRemaining = times * 2;
  blinkPhaseOn = false;
  blinkNextMs = millis();
}

void updateLed(bool buttonHeld) {
  if (blinkRemaining > 0) {
    if ((long)(millis() - blinkNextMs) >= 0) {
      blinkPhaseOn = !blinkPhaseOn;
      digitalWrite(PIN_LED, blinkPhaseOn ? HIGH : LOW);
      blinkRemaining--;
      blinkNextMs = millis() + 110;
    }
    return;
  }
  digitalWrite(PIN_LED, buttonHeld ? HIGH : LOW);
}

// ==================== 4. 非阻塞按鍵防彈跳狀態機 ====================
const unsigned long DEBOUNCE_MS = 25;
const unsigned long LONG_PRESS_MS = 2000;

bool rawLastState = HIGH;
bool stableState = HIGH;
unsigned long lastDebounceMs = 0;
unsigned long pressStartMs = 0;
bool longPressTriggered = false;
unsigned long tapCount = 0;

// ==================== 5. 初始化 setup() ====================
void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db); // 支援量測至 ~2.5V–3.1V（安全涵蓋 2.1V）

  // 啟用按鈕與 LED 共用虛擬接地 (GPIO7 = LOW)
  pinMode(PIN_BTN_VGND, OUTPUT);
  digitalWrite(PIN_BTN_VGND, LOW);

  // 設定按鍵與 LED 腳位
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  // 蜂鳴器初始靜音（消底噪）
  pinMode(PIN_BUZZER, OUTPUT);
  stopBuzzerClean();

  // 開機自我檢核：播 Do-Mi-Sol-Do ＋ 閃燈 3 下
  startMelody(MELODY_BOOT, sizeof(MELODY_BOOT) / sizeof(NoteStep));
  triggerLedBlink(3);

  Serial.println();
  Serial.println("================================================");
  Serial.println("🟣 按鈕無限城 Stage 1（ESP32-C3 Super Mini）啟動！");
  Serial.println("------------------------------------------------");
  Serial.println("  GPIO5 (藍) : 按鈕 LED 正極 (+)");
  Serial.println("  GPIO6 (綠) : 按鈕微動開關訊號（非開機腳！）");
  Serial.println("  GPIO7 (咖) : 按鈕＆LED 共用虛擬 GND");
  Serial.println("  GPIO4 (橘) : 無源蜂鳴器正極 (+)");
  Serial.println("  GPIO3 (黑) : 蜂鳴器虛擬 GND");
  Serial.println("  GPIO0 (A0) : 兩顆 100kΩ (1:1分壓) 電量偵測");
  Serial.println("------------------------------------------------");
  Serial.println("👉 拍一下按鈕：亮燈 ＋ 彈奏升階音階");
  Serial.println("👉 長按 2 秒 ：播放過關慶祝音樂！");
  Serial.println("================================================");
  reportBatteryToSerial();
  lastBatReportMs = millis();
}

// ==================== 6. 主迴圈 loop()（全程 0 delay！）====================
void loop() {
  unsigned long now = millis();

  updateAudio();

  bool reading = digitalRead(PIN_BUTTON);
  if (reading != rawLastState) {
    lastDebounceMs = now;
    rawLastState = reading;
  }

  if ((now - lastDebounceMs) >= DEBOUNCE_MS && reading != stableState) {
    stableState = reading;

    if (stableState == LOW) {
      tapCount++;
      pressStartMs = now;
      longPressTriggered = false;

      uint16_t noteFreq = SCALE_NOTES[(tapCount - 1) % 8];
      startSingleTone(noteFreq, 110);

      Serial.print("🔴 [拍擊 #");
      Serial.print(tapCount);
      Serial.print("] LED 亮起！音效頻率 = ");
      Serial.print(noteFreq);
      Serial.println(" Hz");
    } else {
      unsigned long heldMs = now - pressStartMs;
      Serial.print("⚪ [放開] 本次按住時間 = ");
      Serial.print(heldMs);
      Serial.println(" ms");
    }
  }

  if (stableState == LOW && !longPressTriggered && (now - pressStartMs) >= LONG_PRESS_MS) {
    longPressTriggered = true;
    startMelody(MELODY_VICTORY, sizeof(MELODY_VICTORY) / sizeof(NoteStep));
    triggerLedBlink(5);
    Serial.println("🎉 [長按 2 秒達成] ESP32-C3 硬體三合一驗收大成功！可以安心鎖螺絲封盒囉！");
  }

  if ((now - lastBatReportMs) >= 5000) {
    lastBatReportMs = now;
    reportBatteryToSerial();
  }

  updateLed(stableState == LOW);
}
