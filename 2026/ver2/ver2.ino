// 2026-12-19 - V2
#include <Arduino.h>

const uint8_t PIN_LID  = 3;   // Servo lid
const uint8_t PIN_ARM  = 7;   // Servo arm
const uint8_t PIN_SW   = 8;   // Toggle switch
const uint8_t PIN_TILT = A2;  // Tilt sensor
const uint8_t PIN_R = 2, PIN_G = 5, PIN_B = 9; // RGB

// Matrix
const uint8_t M_DIN = 10;
const uint8_t M_CS  = A0;
const uint8_t M_CLK = A3; 

// m3モード発動・解除の回数設定
const uint8_t M3_START = 10;
const uint8_t M3_END   = 40;

uint8_t count = 0;
uint8_t mode = 1;
const uint8_t sh = 70, eh = 0;   // Angle lid (70:閉, 0:開)
const uint8_t ss = 0,  es = 120; // Angle arm
uint8_t targetLid = 70, targetArm = 0;

unsigned long lastLedUpdate = 0;
uint8_t ledStep = 0;
uint8_t curRgb = 0; // bit0:R, bit1:G, bit2:B
bool isNoiseMode = false;
uint8_t noiseTick = 0;

uint8_t tiltBase = HIGH;
bool wasTilted = false;

unsigned long lastIdlePlayTime = 0;
unsigned long lastRefreshTime = 0;

// 表情データ
const byte eye_normal[8]      = {0x00, 0x00, 0x3C, 0x00, 0x00, 0x3C, 0x00, 0x00}; 
const byte eye_surprise[8]    = {0x00, 0x18, 0x24, 0x24, 0x18, 0x00, 0x00, 0x00}; 
const byte eye_open_center[8] = {0x00, 0x00, 0x3C, 0x18, 0x18, 0x00, 0x00, 0x00}; 
const byte eye_look_left[8]   = {0x00, 0x00, 0x3C, 0x0C, 0x0C, 0x00, 0x00, 0x00}; 
const byte eye_look_right[8]  = {0x00, 0x00, 0x3C, 0x30, 0x30, 0x00, 0x00, 0x00}; 

// 超軽量疑似乱数（xorshift16）
uint16_t lfsr = 0xACE1;
uint8_t fastRand() {
  lfsr ^= lfsr << 7;
  lfsr ^= lfsr >> 9;
  lfsr ^= lfsr << 8;
  return (uint8_t)lfsr;
}

void slowShiftOut(uint8_t data) {
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(M_DIN, (data & (0x80 >> i)) ? HIGH : LOW);
    delayMicroseconds(60); 
    digitalWrite(M_CLK, HIGH);
    delayMicroseconds(60); 
    digitalWrite(M_CLK, LOW);
    delayMicroseconds(60); 
  }
}

void sendMax7219Dual(byte reg, byte data1, byte data2) {
  digitalWrite(M_CS, LOW);
  delayMicroseconds(100); 
  slowShiftOut(reg);   
  slowShiftOut(data2); 
  slowShiftOut(reg);   
  slowShiftOut(data1); 
  delayMicroseconds(100); 
  digitalWrite(M_CS, HIGH);
  delayMicroseconds(300); 
}

void sendMax7219All(byte reg, byte data) {
  sendMax7219Dual(reg, data, data);
}

void wakeMatrix() {
  sendMax7219All(0x0F, 0x00); 
  sendMax7219All(0x09, 0x00); 
  sendMax7219All(0x0B, 0x07); 
  sendMax7219All(0x0A, 0x00); 
  sendMax7219All(0x0C, 0x01); 
}

void drawFace(const byte data[]) {
  for (uint8_t i = 0; i < 8; i++) {
    sendMax7219Dual(i + 1, data[i], data[i]);
  }
}

void clearMatrix() {
  for (uint8_t i = 1; i <= 8; i++) sendMax7219All(i, 0x00);
}

// 角度→パルス幅（乗算命令を使わずシフト加算で x11 + 500）
inline int angleToPulse(uint8_t a) {
  return ((int)a << 3) + ((int)a << 1) + a + 500;
}

// 1フレーム（20ms）分のサーボ・RGB・ノイズ処理
void stepFrame(uint8_t rgbMask, bool doNoise) {
  int pulseLid = angleToPulse(targetLid);
  int pulseArm = angleToPulse(targetArm);

  if (rgbMask & 1) digitalWrite(PIN_R, HIGH);
  if (rgbMask & 2) digitalWrite(PIN_G, HIGH);
  if (rgbMask & 4) digitalWrite(PIN_B, HIGH);

  digitalWrite(PIN_LID, HIGH); delayMicroseconds(pulseLid); digitalWrite(PIN_LID, LOW);
  digitalWrite(PIN_ARM, HIGH); delayMicroseconds(pulseArm); digitalWrite(PIN_ARM, LOW);

  digitalWrite(PIN_R, LOW);
  digitalWrite(PIN_G, LOW);
  digitalWrite(PIN_B, LOW);

  int remaining = 20000 - pulseLid - pulseArm;

  if (doNoise) {
    noiseTick++;
    if (noiseTick & 1) {
      // 奇数フレーム：約37.5%密度でランダム1行描画
      uint8_t row = (fastRand() & 0x07) + 1;
      uint8_t d1 = (fastRand() & fastRand()) | (fastRand() & fastRand() & fastRand());
      uint8_t d2 = (fastRand() & fastRand()) | (fastRand() & fastRand() & fastRand());
      sendMax7219Dual(row, d1, d2);
    } else {
      // 偶数フレーム：テストモード誤爆・輝度異常・消灯を防ぐレジスタを1つずつ再送
      static const uint8_t fixReg[4] = {0x0F, 0x0A, 0x0B, 0x0C};
      static const uint8_t fixVal[4] = {0x00, 0x00, 0x07, 0x01};
      uint8_t idx = (noiseTick >> 1) & 3;
      sendMax7219All(fixReg[idx], fixVal[idx]);
    }
    remaining -= 3500;
  }

  if (remaining > 0) delayMicroseconds(remaining);
}

void updateRGB() {
  if (count >= M3_START) {
    curRgb = 1; // 赤固定
    return;
  }
  if (isNoiseMode) {
    curRgb = fastRand() & 7;
    return;
  }

  unsigned long currentMillis = millis();
  if (currentMillis - lastLedUpdate >= 500) {
    lastLedUpdate = currentMillis;
    if (++ledStep >= 5) ledStep = 0;
    const uint8_t rgbTable[5] = {1, 2, 4, 7, 0};
    curRgb = rgbTable[ledStep];
  }
}

void waitMs(uint16_t ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    updateRGB();
    stepFrame(curRgb, isNoiseMode);
  }
}

// 待機遊び用のウェイト（スイッチONか傾き検知したら即座にtrueを返して中断）
bool idleWait(uint16_t ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    if (digitalRead(PIN_SW) == HIGH || digitalRead(PIN_TILT) != tiltBase) {
      return true;
    }
    stepFrame(0, false);
  }
  return false;
}

// 待機中の遊びアニメーション（4パターンからランダム）
void playIdleAnim() {
  wakeMatrix();
  uint8_t kind = fastRand() & 3;

  if (kind == 0) {
    // 0: キョロキョロ
    drawFace(eye_open_center); if (idleWait(400)) return;
    drawFace(eye_look_left);   if (idleWait(500)) return;
    drawFace(eye_look_right);  if (idleWait(500)) return;
    drawFace(eye_open_center); if (idleWait(300)) return;
  } else if (kind == 1) {
    // 1: パチパチまばたき（2回）
    for (uint8_t i = 0; i < 2; i++) {
      clearMatrix();        if (idleWait(120)) return;
      drawFace(eye_normal); if (idleWait(180)) return;
    }
  } else if (kind == 2) {
    // 2: デジタルレイン（約2.5秒）
    uint8_t r1[8] = {0}, r2[8] = {0};
    for (uint8_t f = 0; f < 24; f++) {
      for (int8_t i = 7; i > 0; i--) { r1[i] = r1[i - 1]; r2[i] = r2[i - 1]; }
      r1[0] = (f < 16) ? (fastRand() & fastRand()) : 0;
      r2[0] = (f < 16) ? (fastRand() & fastRand()) : 0;
      for (uint8_t i = 0; i < 8; i++) sendMax7219Dual(i + 1, r1[i], r2[i]);
      if (idleWait(80)) return;
    }
  } else {
    // 3: スキャンライン往復（約2秒）
    for (uint8_t step = 0; step < 32; step++) {
      uint8_t pos = (step < 16) ? step : (31 - step);
      uint8_t d1 = (pos < 8)  ? (0x80 >> pos) : 0;
      uint8_t d2 = (pos >= 8) ? (0x80 >> (pos - 8)) : 0;
      for (uint8_t i = 1; i <= 8; i++) sendMax7219Dual(i, d1, d2);
      if (idleWait(45)) return;
    }
  }

  wakeMatrix();
  drawFace(eye_normal);
}

void runReaction() {
  if (count >= M3_START) {
    isNoiseMode = true;
    targetLid = eh;
    waitMs(50); // スイッチ押されてから押し返しまで50ms待機
    targetArm = es; waitMs(250);
    targetArm = 75; waitMs(150);
    count++;

    if (count >= M3_END) {
      count = 0;
      isNoiseMode = false;
      targetArm = ss; waitMs(300);
      targetLid = sh; waitMs(300);
      curRgb = 0;
      wakeMatrix();
      delay(10);
      drawFace(eye_normal);
    }
    return;
  }

  // --- 通常リアクション（1〜10） ---
  isNoiseMode = (mode == 3 || mode == 6 || mode == 9);

  if (mode == 1) {
    targetLid = eh; waitMs(500); targetArm = es; waitMs(500); targetArm = ss; waitMs(500); targetLid = sh;
  } else if (mode == 2) {
    targetLid = eh; waitMs(250); targetArm = es; waitMs(150); targetArm = ss; waitMs(250); targetLid = sh;
  } else if (mode == 3) {
    targetLid = eh; waitMs(1000); targetLid = sh; waitMs(1000); targetLid = eh; waitMs(150); targetArm = es; waitMs(150); targetArm = ss; waitMs(150); targetLid = sh;
  } else if (mode == 4) {
    targetLid = eh; waitMs(350); targetArm = 80; waitMs(500); targetArm = 65; waitMs(300); targetArm = es; waitMs(200); targetArm = ss; waitMs(300); targetLid = sh;
  } else if (mode == 5) {
    waitMs(5000); targetLid = eh; waitMs(250); targetArm = es; waitMs(250); targetArm = ss; waitMs(250); targetLid = sh;
  } else if (mode == 6) {
    targetLid = eh; waitMs(2000); targetArm = es; waitMs(2000); targetArm = ss; waitMs(2000); targetLid = sh;
  } else if (mode == 7) {
    targetLid = eh; waitMs(300); targetArm = es; waitMs(250); targetArm = 65; waitMs(500); targetArm = es; waitMs(1500); targetArm = ss; waitMs(250); targetLid = sh;
  } else if (mode == 8) {
    for (uint8_t i = 0; i < 3; i++) { targetLid = 20; waitMs(150); targetLid = 60; waitMs(150); }
    targetLid = eh; waitMs(200); targetArm = es; waitMs(250); targetArm = ss; waitMs(200); targetLid = sh;
  } else if (mode == 9) {
    targetLid = eh; waitMs(350); for (uint8_t i = 0; i < 3; i++) { targetArm = 100; waitMs(150); targetArm = 70; waitMs(150); }
    targetArm = es; waitMs(150); targetArm = ss; waitMs(200); targetLid = sh;
  } else if (mode == 10) {
    targetLid = eh; waitMs(250); targetArm = 75; targetLid = 0; waitMs(150); targetLid = eh; waitMs(100); targetArm = 90; waitMs(150);
    waitMs(100); targetArm = 100; waitMs(150); targetArm = es; waitMs(150); targetArm = ss; waitMs(350); targetLid = sh;
  }

  isNoiseMode = false;
  curRgb = 0;
  wakeMatrix();
  delay(10);
  drawFace(eye_normal);

  if (++mode > 10) mode = 1;
  count++;
}

void setup() {
  pinMode(PIN_LID,  OUTPUT);
  pinMode(PIN_ARM,  OUTPUT);
  pinMode(PIN_SW,   INPUT_PULLUP);
  pinMode(PIN_TILT, INPUT_PULLUP);
  pinMode(PIN_R,    OUTPUT);
  pinMode(PIN_G,    OUTPUT);
  pinMode(PIN_B,    OUTPUT);
  pinMode(M_DIN,    OUTPUT);
  pinMode(M_CS,     OUTPUT);
  pinMode(M_CLK,    OUTPUT);
  digitalWrite(M_CS, HIGH);
  delay(500);

  wakeMatrix(); 
  delay(10); 

  // 全点灯
  for (uint8_t i = 1; i <= 8; i++) sendMax7219All(i, 0xFF);

  targetLid = sh;
  targetArm = ss;

  // 起動時の白点灯（約1秒）
  for (uint8_t i = 0; i < 50; i++) stepFrame(7, false);

  wakeMatrix();
  delay(10);
  drawFace(eye_normal);

  tiltBase = digitalRead(PIN_TILT);
  lastIdlePlayTime = millis();
  lastRefreshTime = millis();
}

void loop() {
  if (digitalRead(PIN_SW) == LOW) {
    // --- 傾き検知（パニック演出） ---
    if (digitalRead(PIN_TILT) != tiltBase) {
      wasTilted = true;
      bool rattle = ((millis() >> 7) & 1);
      if (count >= M3_START) {
        targetLid = rattle ? eh : eh + 20;
        targetArm = 75;
      } else {
        targetLid = rattle ? sh : sh - 20;
        targetArm = ss;
      }
      stepFrame(fastRand() & 7, true);
      return;
    }

    if (wasTilted) {
      wasTilted = false;
      wakeMatrix();
      delay(10);
      if (count < M3_START) drawFace(eye_normal);
      lastIdlePlayTime = millis();
      lastRefreshTime = millis();
    }

    if (count >= M3_START) {
      // m3モード待機：蓋全開・アーム75度構え・赤点灯＋ノイズ
      targetLid = eh;
      targetArm = 75;
      stepFrame(1, true);
    } else {
      // 通常待機（2秒ごとにリフレッシュ＋起動コマンド再送）
      targetLid = sh;
      targetArm = ss;
      stepFrame(0, false);

      unsigned long now = millis();
      if (now - lastRefreshTime >= 2000) {
        wakeMatrix();
        drawFace(eye_normal);
        lastRefreshTime = now;
      }

      if (now - lastIdlePlayTime >= 8000) {
        playIdleAnim();
        lastIdlePlayTime = millis();
        lastRefreshTime = millis();
      }
    }
  } else {
    wasTilted = false;
    wakeMatrix();  
    delay(10);     
    if (count < M3_START) drawFace(eye_surprise);
    runReaction();
    lastIdlePlayTime = millis(); 
    lastRefreshTime = millis();
  }
}