// 2026-06-16 - V2
#include <Arduino.h>

const int PIN_LID = 3;   // Servo lid
const int PIN_ARM = 7;   // Servo arm
const int PIN_SW  = 8;   // Toggle switch
const int PIN_R = 5, PIN_G = 2, PIN_B = 9; // RGB

// Matrix
const int M_DIN = 10;
const int M_CS  = A0;
const int M_CLK = A3; 

int mode = 1;
int sh = 70, eh = 0;   // Angle lid
int ss = 0, es = 110;  // Angle arm
int targetLid = 0, targetArm = 0;

unsigned long lastLedUpdate = 0;
int ledStep = 0;

int target_R = 0, target_G = 0, target_B = 0;

unsigned long lastLookAroundTime = 0;

byte eye_normal[8]   = {0x00, 0x00, 0x00, 0x3C, 0x3C, 0x00, 0x00, 0x00}; 
byte eye_surprise[8] = {0x00, 0x18, 0x24, 0x24, 0x18, 0x00, 0x00, 0x00}; 
byte eye_full[8]     = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}; 

byte eye_open_center[8] = {0x00, 0x00, 0x3C, 0x18, 0x18, 0x00, 0x00, 0x00}; 
byte eye_look_left[8]   = {0x00, 0x00, 0x3C, 0x0C, 0x0C, 0x00, 0x00, 0x00}; 
byte eye_look_right[8]  = {0x00, 0x00, 0x3C, 0x30, 0x30, 0x00, 0x00, 0x00}; 

// 重いdigitalWriteをマクロ置換
#define R_ON()  digitalWrite(PIN_R, HIGH)
#define R_OFF() digitalWrite(PIN_R, LOW)
#define G_ON()  digitalWrite(PIN_G, HIGH)
#define G_OFF() digitalWrite(PIN_G, LOW)
#define B_ON()  digitalWrite(PIN_B, HIGH)
#define B_OFF() digitalWrite(PIN_B, LOW)

void slowShiftOut(uint8_t data) {
  for (int i = 0; i < 8; i++) {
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

void initMatrix() {
  pinMode(M_DIN, OUTPUT);
  pinMode(M_CS,  OUTPUT);
  pinMode(M_CLK, OUTPUT);
  digitalWrite(M_CS, HIGH);
  delay(500);
}

void wakeMatrix() {
  sendMax7219All(0x0F, 0x00); 
  sendMax7219All(0x09, 0x00); 
  sendMax7219All(0x0B, 0x07); 
  sendMax7219All(0x0A, 0x00); 
  sendMax7219All(0x0C, 0x01); 
}

void drawFace(byte data[]) {
  for (int i = 0; i < 8; i++) {
    sendMax7219Dual(i + 1, data[i], data[i]);
  }
}

void s(int red, int green, int blue) {
  target_R = red;
  target_G = green;
  target_B = blue;
}

void updateRGB() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastLedUpdate >= 500) {
    lastLedUpdate = currentMillis;
    ledStep = (ledStep + 1) % 5;
    switch (ledStep) {
      case 0: s(255, 0, 0); break;
      case 1: s(0, 255, 0); break;
      case 2: s(0, 0, 255); break;
      case 3: s(255, 255, 255); break;
      case 4: s(0, 0, 0); break;
    }
  }
}

void waitMs(int ms) {
  unsigned long start = millis();
  while (millis() - start < (unsigned long)ms) {
    updateRGB();
    
    int pulseLid = (targetLid * 11) + 500;
    int pulseArm = (targetArm * 11) + 500;
    
    if (target_R) R_ON();
    if (target_G) G_ON();
    if (target_B) B_ON();

    digitalWrite(PIN_LID, HIGH); delayMicroseconds(pulseLid); digitalWrite(PIN_LID, LOW);
    digitalWrite(PIN_ARM, HIGH); delayMicroseconds(pulseArm); digitalWrite(PIN_ARM, LOW);
    
    R_OFF(); G_OFF(); B_OFF();

    int remaining = 20000 - pulseLid - pulseArm;
    if (remaining > 0) delayMicroseconds(remaining);
  }
}

void servoWaitOnly(int ms) {
  unsigned long start = millis();
  while (millis() - start < (unsigned long)ms) {
    int pulseLid = (targetLid * 11) + 500;
    int pulseArm = (targetArm * 11) + 500;
    digitalWrite(PIN_LID, HIGH); delayMicroseconds(pulseLid); digitalWrite(PIN_LID, LOW);
    digitalWrite(PIN_ARM, HIGH); delayMicroseconds(pulseArm); digitalWrite(PIN_ARM, LOW);
    int remaining = 20000 - pulseLid - pulseArm;
    if (remaining > 0) delayMicroseconds(remaining);
  }
}

void lookAround() {
  drawFace(eye_open_center); servoWaitOnly(400);
  drawFace(eye_look_left);   servoWaitOnly(500);
  drawFace(eye_look_right);  servoWaitOnly(500);
  drawFace(eye_open_center); servoWaitOnly(300);
  drawFace(eye_normal);
}

void moveLid(int angle) { targetLid = angle; }
void moveArm(int angle) { targetArm = angle; }

void runReaction() {
  if (mode == 1) {
    moveLid(eh); waitMs(500); moveArm(es); waitMs(500); moveLid(sh); waitMs(500); moveArm(ss);
  } else if (mode == 2) {
    moveLid(eh); waitMs(250); moveArm(es); waitMs(150); moveArm(ss); waitMs(250); moveLid(sh);
  } else if (mode == 3) {
    moveLid(eh); waitMs(1000); moveLid(sh); waitMs(1000); moveLid(eh); waitMs(150); moveArm(es); waitMs(150); moveArm(ss); waitMs(150); moveLid(sh);
  } else if (mode == 4) {
    moveLid(eh); waitMs(350); moveArm(80); waitMs(500); moveArm(65); waitMs(300); moveArm(es); waitMs(200); moveArm(ss); waitMs(300); moveLid(sh);
  } else if (mode == 5) {
    waitMs(5000); moveLid(eh); waitMs(250); moveArm(es); waitMs(250); moveArm(ss); waitMs(250); moveLid(sh);
  } else if (mode == 6) {
    moveLid(eh); waitMs(2000); moveArm(es); waitMs(2000); moveArm(ss); waitMs(2000); moveLid(sh);
  } else if (mode == 7) {
    moveLid(eh); waitMs(300); moveArm(es); waitMs(250); moveArm(65); waitMs(500); moveArm(es); waitMs(1500); moveArm(ss); waitMs(250); moveLid(sh);
  } else if (mode == 8) {
    for(int i=0; i<3; i++) { moveLid(50); waitMs(150); moveLid(10); waitMs(150); }
    moveLid(eh); waitMs(200); moveArm(es); waitMs(250); moveArm(ss); waitMs(200); moveLid(sh);
  } else if (mode == 9) {
    moveLid(eh); waitMs(350); for(int i=0; i<3; i++) { moveArm(100); waitMs(150); moveArm(70); waitMs(150); }
    moveArm(es); waitMs(150); moveArm(ss); waitMs(200); moveLid(sh);
  } else if (mode == 10) {
    moveLid(eh); waitMs(250); moveArm(75); moveLid(80); waitMs(150); moveLid(eh); waitMs(100); moveArm(90); waitMs(150);
    moveLid(60); waitMs(100); moveArm(100); waitMs(150); moveArm(es); waitMs(150); moveArm(ss); waitMs(350); moveLid(sh);
  }
  mode = (mode >= 10) ? 1 : mode + 1;
}

void setup() {
  pinMode(PIN_LID, OUTPUT);
  pinMode(PIN_ARM, OUTPUT);
  pinMode(PIN_SW,  INPUT_PULLUP);
  pinMode(PIN_R,   OUTPUT);
  pinMode(PIN_G,   OUTPUT);
  pinMode(PIN_B,   OUTPUT);
  
  initMatrix();
  wakeMatrix(); 
  delay(10); 
  
  drawFace(eye_full);

  targetLid = sh;
  targetArm = ss;

  // 起動時の白点灯
  unsigned long start = millis();
  while (millis() - start < 1000) {
    int pulseLid = (targetLid * 11) + 500;
    int pulseArm = (targetArm * 11) + 500;
    R_ON(); G_ON(); B_ON();
    digitalWrite(PIN_LID, HIGH); delayMicroseconds(pulseLid); digitalWrite(PIN_LID, LOW);
    digitalWrite(PIN_ARM, HIGH); delayMicroseconds(pulseArm); digitalWrite(PIN_ARM, LOW);
    R_OFF(); G_OFF(); B_OFF();
    int remaining = 20000 - pulseLid - pulseArm;
    if (remaining > 0) delayMicroseconds(remaining);
  }

  s(0, 0, 0);
  wakeMatrix();
  delay(10);
  drawFace(eye_normal);
  
  lastLookAroundTime = millis(); // タイマーリセット
}

void loop() {
  if (digitalRead(PIN_SW) == LOW) { 
    s(0, 0, 0); 
    drawFace(eye_normal);
    
    moveLid(sh);
    moveArm(ss);
    
    int pulseLid = (targetLid * 11) + 500;
    int pulseArm = (targetArm * 11) + 500;
    
    digitalWrite(PIN_LID, HIGH); delayMicroseconds(pulseLid); digitalWrite(PIN_LID, LOW);
    digitalWrite(PIN_ARM, HIGH); delayMicroseconds(pulseArm); digitalWrite(PIN_ARM, LOW);
    delayMicroseconds(15000); 

    if (millis() - lastLookAroundTime >= 7500) {
      lookAround();
      lastLookAroundTime = millis(); // 発動後に時間をリセット
    }
  } else {
    wakeMatrix();  
    delay(10);     
    drawFace(eye_surprise);
    runReaction();
    // リアクション終了直後にキョロキョロがすぐ出ないよう、タイマーをリセットしておく
    lastLookAroundTime = millis(); 
  }
}