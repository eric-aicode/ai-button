/*
  ================================================================================
  🔧 Stage 1：按鈕聲光自檢程式 (Hardware Check)
  課程：《AI 創意程式設計：按鈕無限城》單元三 ‧ 首次燒錄驗收專用

  🎯 本程式用途（驗收 3 大硬體功能，全過關就能安心鎖螺絲封盒！）：
    1. 開機自動播放 Do-Mi-Sol-高Do 旋律 ＋ 按鈕 LED 閃爍 3 下（驗證蜂鳴器＋LED）
    2. 每拍一下大按鈕：LED 立即亮起 ＋ 蜂鳴器依序彈出「升階音階」（驗證微動開關＋非阻塞防彈跳）
    3. 長按大按鈕 2 秒：播放「過關慶祝音樂」（預告單鍵長按魔法！）
    4. 開啟序列埠監控（115200 baud）可即時看到拍擊次數與按住毫秒數

  🔌 硬體標準接線（ESP8266 D1 mini V4.0.0 Type-C 版）：
    - 電源模組：VBUS (5V 紅線)、GND (黑線)  ⚠️ 14500 鋰電池切勿接 3.3V！
    - 按鈕模組：GPIO14 (D5 藍線 LED+)、GPIO0 (D3 綠線微動)、GPIO2 (D4 咖啡線虛擬GND)
    - 蜂鳴器  ：GPIO12 (D6 橘線 +)、GPIO13 (D7 黑線虛擬GND)
    - 進階選配：A0 串 100kΩ 電阻接 VBUS（即時測 14500 電池電量）；
               VBUS 與 GND 並聯 220~470µF 電解電容（長腳+接 VBUS，防掉壓重啟且不誤觸發 TP4056 保護）

  ⚠️ 編譯與安全鐵律：
    - 開發板一律維持預設 LOLIN(WEMOS) D1 R2 & mini（不可改 MMU 設定！）
    - GPIO0 為燒錄啟動腳位，插電或開電源瞬間請勿按住按鈕！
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
const uint8_t PIN_BUTTON    = 0;   // GPIO0  (D3 綠線)   微動開關訊號（INPUT_PULLUP）
const uint8_t PIN_BTN_VGND  = 2;   // GPIO2  (D4 咖啡線) 按鈕 ＆ LED 共用虛擬接地 (0V)
const uint8_t PIN_LED       = 14;  // GPIO14 (D5 藍線)   按鈕內部 LED 正極 (+)
const uint8_t PIN_BUZZER    = 12;  // GPIO12 (D6 橘線)   無源蜂鳴器正極 (+)
const uint8_t PIN_BUZZ_VGND = 13;  // GPIO13 (D7 黑線)   蜂鳴器虛擬接地（靜音時轉 INPUT 消底噪）
const uint8_t PIN_BAT_ADC   = A0;  // A0（進階選配）串接 100kΩ 電阻至 VBUS 偵測 14500 電量

// ==================== 1.5 進階選配：A0 鋰電池電量偵測 ====================
// D1 mini 內建 220k + 100k 分壓；外部再串 100kΩ ➔ 總分壓比 (100+220+100)/100 = 4.2
const float BAT_MAX_VOLTAGE = 4.20f;
const float BAT_MIN_VOLTAGE = 3.30f;
unsigned long lastBatReportMs = 0;

float readBatteryVoltage() {
  long sum = 0;
  for (int i = 0; i < 8; i++) {
    sum += analogRead(PIN_BAT_ADC);
  }
  float avgRaw = sum / 8.0f;
  return (avgRaw / 1023.0f) * BAT_MAX_VOLTAGE;
}

int calcBatteryPercent(float v) {
  if (v <= BAT_MIN_VOLTAGE) return 0;
  if (v >= BAT_MAX_VOLTAGE) return 100;
  return (int)((v - BAT_MIN_VOLTAGE) / (BAT_MAX_VOLTAGE - BAT_MIN_VOLTAGE) * 100.0f + 0.5f);
}

void reportBatteryToSerial() {
  float v = readBatteryVoltage();
  if (v < 2.20f) {
    Serial.println("🔋 [A0 電量偵測] 讀值偏低（尚未接 100kΩ 分壓電阻，不影響正常使用）");
  } else {
    int pct = calcBatteryPercent(v);
    Serial.print("🔋 [A0 電量偵測] 目前電壓 = ");
    Serial.print(v, 2);
    Serial.print(" V（約 ");
    Serial.print(pct);
    Serial.println("%）");
  }
}

// ==================== 2. 非阻塞音效播放器（不使用 delay）====================
// 開機歡迎音：Do - Mi - Sol - 高Do
const NoteStep MELODY_BOOT[] = {
  {523, 100}, {659, 100}, {784, 100}, {1047, 220}
};

// 長按 2 秒過關慶祝音
const NoteStep MELODY_VICTORY[] = {
  {523, 90}, {659, 90}, {784, 90}, {1047, 140}, {784, 90}, {1047, 280}
};

// 每次拍擊循環彈奏 C 大調 8 音階（療癒又有感！）
const uint16_t SCALE_NOTES[8] = {523, 587, 659, 698, 784, 880, 988, 1047};

// 音效狀態變數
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
  // 平常狀態：按住按鈕就亮燈，放開就熄滅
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

  // 啟用按鈕與 LED 共用虛擬接地 (GPIO2 = LOW)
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
  Serial.println("==========================================");
  Serial.println("⚡ 按鈕無限城 Stage 1 硬體聲光自檢啟動！");
  Serial.println("------------------------------------------");
  Serial.println("  GPIO14 (藍) : 按鈕 LED 正極 (+)");
  Serial.println("  GPIO12 (橘) : 無源蜂鳴器正極 (+)");
  Serial.println("  GPIO13 (黑) : 蜂鳴器虛擬 GND");
  Serial.println("  GPIO0  (綠) : 按鈕微動開關訊號");
  Serial.println("  GPIO2  (咖) : 按鈕＆LED 共用虛擬 GND");
  Serial.println("------------------------------------------");
  Serial.println("👉 拍一下按鈕：亮燈 ＋ 彈奏升階音階");
  Serial.println("👉 長按 2 秒 ：播放過關慶祝音樂！");
  Serial.println("==========================================");
  reportBatteryToSerial();
  lastBatReportMs = millis();
}

// ==================== 6. 主迴圈 loop()（全程 0 delay！）====================
void loop() {
  unsigned long now = millis();

  // 更新音效與燈效（非阻塞）
  updateAudio();

  // 讀取微動開關原始訊號（INPUT_PULLUP：按下 = LOW，放開 = HIGH）
  bool reading = digitalRead(PIN_BUTTON);
  if (reading != rawLastState) {
    lastDebounceMs = now;
    rawLastState = reading;
  }

  // 超過 25ms 確認不是機械彈跳雜訊，更新穩定狀態
  if ((now - lastDebounceMs) >= DEBOUNCE_MS && reading != stableState) {
    stableState = reading;

    if (stableState == LOW) {
      // 【剛拍下按鈕】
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
      // 【剛放開按鈕】
      unsigned long heldMs = now - pressStartMs;
      Serial.print("⚪ [放開] 本次按住時間 = ");
      Serial.print(heldMs);
      Serial.println(" ms");
    }
  }

  // 偵測長按 2 秒慶祝彩蛋
  if (stableState == LOW && !longPressTriggered && (now - pressStartMs) >= LONG_PRESS_MS) {
    longPressTriggered = true;
    startMelody(MELODY_VICTORY, sizeof(MELODY_VICTORY) / sizeof(NoteStep));
    triggerLedBlink(5);
    Serial.println("🎉 [長按 2 秒達成] 硬體三合一驗收大成功！可以安心鎖螺絲封盒囉！");
  }

  // 每 5 秒非阻塞回報一次 A0 電池電壓（若已接 100kΩ 電阻）
  if ((now - lastBatReportMs) >= 5000) {
    lastBatReportMs = now;
    reportBatteryToSerial();
  }

  updateLed(stableState == LOW);
}
