#include <Arduino.h>       
#include <Wire.h>
#include <WiFi.h>
#include <MAX30105.h>      
#include "heartRate.h"

// ================= 1. Wi-Fi 設定 =================
const char* ssid     = "Caphone";      // 請確認這是你的熱點
const char* password = "hihellohi";    // 請確認密碼
const int serverPort = 54321;          // 必須跟 Python 端一致

WiFiServer server(serverPort);
WiFiClient client;

// ================= 2. 心率計算變數 (來自學長的 Code) =================
const byte RATE_SIZE = 4; // 平均次數 (4次)
byte rates[RATE_SIZE];    // 儲存最近幾次的 BPM
byte rateSpot = 0;
long lastBeat = 0;        // 上次心跳時間

float beatsPerMinute = 0;
int beatAvg = 0;

void handleAlcoholMode(int adcVal);
void handleHeartMode(long irValue);
// ================= 3. Setup =================
void setup() {
  // 這裡設 9600 是為了配合 PIC 的預設鮑率 (請確認 PIC 端也是 9600)
  Serial.begin(9600); 
  Serial.println("\nInitializing System...");

  // 連接 Wi-Fi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Connected!");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  // 啟動 TCP Server (給 Python 連線用)
  server.begin();
  Serial.println("TCP Server started at port " + String(serverPort));
}

// ================= 4. Loop =================
void loop() {
  // 檢查有沒有 Python 連上來
  if (!client || !client.connected()) {
    client = server.available(); // 嘗試接受連線
    if (client) Serial.println("New Python Client Connected!");
  }

  // 讀取 PIC 傳來的數據 (格式: "IR,ADC\n")
  if (Serial.available() > 0) {
    String data = Serial.readStringUntil('\n'); // 讀一行
    data.trim(); // 去除空白

    // 解析字串 (Parsing)
    int commaIndex = data.indexOf(',');
    if (commaIndex > 0) {
      String irStr = data.substring(0, commaIndex);
      String adcStr = data.substring(commaIndex + 1);

      long irValue = irStr.toInt();
      int adcValue = adcStr.toInt();

      // ============ 核心邏輯：模式判斷 ============
      
      // 【模式 A：酒精偵測】 (當按鈕按下，PIC 傳來 ADC > 0)
      if (adcValue > 0) {
        handleAlcoholMode(adcValue);
      } 
      // 【模式 B：心率偵測】 (當 ADC == 0)
      else {
        handleHeartMode(irValue);
      }
    }
  }
}

// ================= 5. 酒精模式處理 =================
void handleAlcoholMode(int adcVal) {
  // 重置心率算法變數 (避免切換回來時數值亂跳)
  beatsPerMinute = 0;
  beatAvg = 0;
  
  // 傳送給 Python: "A,數值"
  if (client && client.connected()) {
    client.print("A,");
    client.println(adcVal);
  }
  
  // Debug 用 (可以在 Arduino 監控視窗看)
  // Serial.print("Alcohol Mode: "); Serial.println(adcVal);
}

// ================= 6. 心率模式處理 (移植學長的演算法) =================
void handleHeartMode(long irValue) {
  
  // 1. 如果手指沒放好 (數值過低)，歸零
  if (irValue < 50000) { // 原本學長的 code 是 < 50000，視你的感測器實際值調整
      beatsPerMinute = 0;
      beatAvg = 0;
  }

  // 2. 使用 heartRate.h 裡的 checkForBeat 函數
  // 這個函數會自動分析波形是否來到波谷 (心跳點)
  if (checkForBeat(irValue) == true) {
    
    // 偵測到心跳！計算時間差
    long delta = millis() - lastBeat;
    lastBeat = millis();

    beatsPerMinute = 60 / (delta / 1000.0);

    // 3. 過濾異常值 (BPM 必須在 20~255 之間)
    if (beatsPerMinute < 255 && beatsPerMinute > 20) {
      
      // 存入陣列做平均
      rates[rateSpot++] = (byte)beatsPerMinute; 
      rateSpot %= RATE_SIZE; 

      // 計算平均值
      beatAvg = 0;
      for (byte x = 0 ; x < RATE_SIZE ; x++)
        beatAvg += rates[x];
      beatAvg /= RATE_SIZE;
    }
  }

  // 4. 傳送給 Python: "H,IR數值,BPM平均值"
  if (client && client.connected()) {
    client.print("H,");
    client.print(irValue);
    client.print(",");
    client.println(beatAvg); // 這裡傳平均後的 BPM
  }
}
