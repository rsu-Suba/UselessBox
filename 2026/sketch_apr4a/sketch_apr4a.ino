  // 3-22-2026
  #include <Arduino.h>

  const int PIN_LID = 3;   // Servo lid
  const int PIN_ARM = 7;   // Servo arm
  const int PIN_SW  = 8;   // Toggle switch
  const int PIN_R = 5, PIN_G = 2, PIN_B = 9; // RGB

  // Matrix
  const int M_DIN = 10;
  const int M_CS  = A0;
  const int M_CLK = A3;

  int all = 0;
  int mode = 1;
  bool ok = true;
  int sh = 0, eh = 70;   // Angle lid
  int ss = 0, es = 110;  // Angle arm
  int targetLid = 0, targetArm = 0;

  // LED & Matrix status
  unsigned long lastLedUpdate = 0;
  int ledStep = 0;

  // Face
  byte eye_normal[8] = {0x00, 0x00, 0x3C, 0x00, 0x00, 0x3C, 0x00, 0x00};
  byte eye_surprise[8] = {0x00, 0x18, 0x24, 0x24, 0x18, 0x00, 0x00, 0x00};  

  void drawFace(byte data[]) {  
    for (int i = 0; i < 8; i++) {
      sendMax7219Dual(i + 1, data[i], data[i]);
    }
  }

void slowShiftOut(uint8_t data) {
  for (int i = 0; i < 8; i++) {
    // 1. データセット
    digitalWrite(M_DIN, (data & (0x80 >> i)) ? HIGH : LOW);
    delayMicroseconds(50); 

    // 2. クロックを上げる前に少し待つ（セットアップタイム確保）
    digitalWrite(M_CLK, HIGH);
    delayMicroseconds(50);
    
    // 3. クロックを下げる（ホールドタイム確保）
    digitalWrite(M_CLK, LOW);
    delayMicroseconds(50);
  }
}

void sendMax7219Dual(byte reg, byte data1, byte data2) {
  digitalWrite(M_CS, LOW);
  delayMicroseconds(100); // 余裕を持たせる

  // 2枚目
  slowShiftOut(reg);
  slowShiftOut(data2);
  
  // 1枚目
  slowShiftOut(reg);
  slowShiftOut(data1);

  delayMicroseconds(100);
  digitalWrite(M_CS, HIGH);
  delayMicroseconds(200);
}

void initMatrix() {
  pinMode(M_DIN, OUTPUT); digitalWrite(M_DIN, LOW);
  pinMode(M_CLK, OUTPUT); digitalWrite(M_CLK, LOW);
  pinMode(M_CS, OUTPUT);  digitalWrite(M_CS, HIGH);
  delay(1000); // MAX7219が落ち着くのを待つ

  // 2枚目の「全点灯/消灯」を止めるための強制リセット
  for(int i=0; i<5; i++) {
    sendMax7219Dual(0x0F, 0x00, 0x00); // Test OFF
    sendMax7219Dual(0x0C, 0x01, 0x01); // Normal Mode
    delay(10);
  }

  sendMax7219Dual(0x09, 0x00, 0x00); // No decode
  sendMax7219Dual(0x0B, 0x07, 0x07); // Scan Limit 8
  sendMax7219Dual(0x0A, 0x00, 0x00); // 輝度最小
  
  clearMatrix();
}

// --- アニメーション用データ ---
byte eye_open[8]   = {0x00, 0x00, 0x3C, 0x3C, 0x3C, 0x3C, 0x00, 0x00}; // ==
byte eye_half[8]   = {0x00, 0x00, 0x00, 0x3C, 0x3C, 0x00, 0x00, 0x00}; // -
byte eye_closed[8] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}; // 消灯

void blink() {
  // 1. 閉じ（全消去コマンドを1回だけ送る）
  clearMatrix(); 
  delay(100); // 閉じている時間をしっかり確保
  
  // 2. 開け（元の目を1回だけ送る）
  drawFace(eye_normal);
  // 勝手に消えるのを防ぐため、開けた直後に「起動コマンド」を念押しで送る
  sendMax7219Dual(0x0C, 0x01, 0x01);
}

void loop() {
  // 1枚目(d1)だけに「全点灯(0xFF)」を送り続ける
  // 2枚目(d2)には「消灯(0x00)」を送る
  for(int i=1; i<=8; i++) {
    sendMax7219Dual(i, 0xFF, 0x00); 
  }
  delay(500);
}

  void sendMax7219All(byte reg, byte data) {
    sendMax7219Dual(reg, data, data);
  }


  void clearMatrix() {
    for(int i=1; i<=8; i++) sendMax7219All(i, 0x00);
  }


  void setup() {
  //   pinMode(PIN_LID, OUTPUT);
  //   pinMode(PIN_ARM, OUTPUT);
  //   pinMode(PIN_SW,  INPUT_PULLUP);
  //   pinMode(PIN_R,   OUTPUT);
  //   pinMode(PIN_G,   OUTPUT);
  //   pinMode(PIN_B,   OUTPUT);
    
    initMatrix();
    // clearMatrix();

    // targetLid = sh;
    // targetArm = ss;
    // s(255, 255, 255);
    // waitMs(500);
    // s(0, 0, 0);

    // for(int i=1; i<=8; i++) {
    //   sendMax7219All(i, 0xFF);
    // }
    delay(500);

    drawFace(eye_normal);
  }