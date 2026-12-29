#include <SPI.h>
#include <TFT_eSPI.h>

TFT_eSPI tft = TFT_eSPI();

// ========== 串口通信全局变量 ==========
int receivedX = 512;
int receivedY = 512;
bool newDataReceived = false;
unsigned long lastDataTime = 0;
bool dataTimeout = false;
unsigned long lastPrintTime = 0;

// 串口缓冲区
#define SERIAL_BUFFER_SIZE 32
char serialBuffer[SERIAL_BUFFER_SIZE];
uint8_t bufferIndex = 0;

// LED引脚
#define LED_PIN 2

// 眼球控制
int16_t targetEyeX = 512;
int16_t targetEyeY = 512;
int16_t currentEyeX = 512;
int16_t currentEyeY = 512;
bool enableSmoothMove = true;
float smoothFactor = 0.3;
// =====================================

void setup(void) {
  Serial.begin(115200);
  Serial.println("?? 启动ESP32眼球追踪系统");
  
  // 初始化串口2
  Serial2.begin(115200, SERIAL_8N1, 16, -1);
  Serial.println("? 串口2初始化完成 (RX:16)");

  // 初始化LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // 初始化TFT显示屏
  Serial.println("初始化显示屏...");
  tft.init();
  tft.setRotation(3);
  tft.fillScreen(TFT_BLACK);
  Serial.println("? 显示屏初始化完成");

  lastDataTime = millis();
  Serial.println("?? 系统就绪，等待坐标数据...");
}

void loop() {
  // 处理串口数据
  processSerialData();
  
  // 更新眼球位置
  updateEyePosition();
  
  // 处理新接收到的坐标数据
  if (newDataReceived) {
    // 直接使用接收到的坐标
    setEyePosition(receivedX, receivedY);
    
    // 限制输出频率
    if (millis() - lastPrintTime > 500) {
      Serial.print("?? 坐标: ");
      Serial.print(receivedX);
      Serial.print(",");
      Serial.println(receivedY);
      lastPrintTime = millis();
    }
    
    newDataReceived = false;
    digitalWrite(LED_PIN, LOW);
    lastDataTime = millis();
    dataTimeout = false;
  }
  
  // 数据超时检测（3秒无数据返回中心）
  if (!dataTimeout && (millis() - lastDataTime) > 3000) {
    Serial.println("? 数据超时，返回中心");
    resetEyeCenter();
    dataTimeout = true;
  }
  
  // 更新显示
  updateDisplay();
  
  delay(10);
}

// ========== 串口通信函数 ==========
void processSerialData() {
  while (Serial2.available()) {
    char c = Serial2.read();
    
    if (c == '\n') {
      // 行结束，处理数据
      serialBuffer[bufferIndex] = '\0';
      
      // 快速解析 "x,y" 格式
      char* comma = strchr(serialBuffer, ',');
      if (comma != NULL) {
        *comma = '\0'; // 临时分割字符串
        
        // 直接转换
        receivedX = atoi(serialBuffer);
        receivedY = atoi(comma + 1);
        
        *comma = ','; // 恢复逗号
        
        newDataReceived = true;
        digitalWrite(LED_PIN, HIGH);
        
        // 立即显示接收到的数据
        Serial.print("?? 收到坐标: ");
        Serial.print(receivedX);
        Serial.print(",");
        Serial.println(receivedY);
      }
      
      bufferIndex = 0;
    } 
    else if (c == '\r') {
      // 忽略回车符
      continue;
    }
    else if (bufferIndex < SERIAL_BUFFER_SIZE - 1) {
      // 存储有效字符
      serialBuffer[bufferIndex++] = c;
    }
    else {
      // 缓冲区满，重置
      bufferIndex = 0;
    }
  }
}

// ========== 眼球控制函数 ==========
void setEyePosition(int16_t x, int16_t y) {
  targetEyeX = constrain(x, 0, 1023);
  targetEyeY = constrain(y, 0, 1023);
}

void setEyePositionImmediate(int16_t x, int16_t y) {
  targetEyeX = constrain(x, 0, 1023);
  targetEyeY = constrain(y, 0, 1023);
  currentEyeX = targetEyeX;
  currentEyeY = targetEyeY;
}

void resetEyeCenter() {
  setEyePosition(512, 512);
}

void updateEyePosition() {
  if (!enableSmoothMove) {
    currentEyeX = targetEyeX;
    currentEyeY = targetEyeY;
    return;
  }
  
  int16_t diffX = targetEyeX - currentEyeX;
  int16_t diffY = targetEyeY - currentEyeY;
  
  if (abs(diffX) > 1) {
    currentEyeX += diffX * smoothFactor;
  } else {
    currentEyeX = targetEyeX;
  }
  
  if (abs(diffY) > 1) {
    currentEyeY += diffY * smoothFactor;
  } else {
    currentEyeY = targetEyeY;
  }
  
  currentEyeX = constrain(currentEyeX, 0, 1023);
  currentEyeY = constrain(currentEyeY, 0, 1023);
}

// ========== 显示函数 ==========
void updateDisplay() {
  // 清屏
  tft.fillScreen(TFT_BLACK);
  
  // 计算屏幕坐标
  int screenX = map(currentEyeX, 0, 1023, 20, tft.width() - 20);
  int screenY = map(currentEyeY, 0, 1023, 20, tft.height() - 20);
  
  // 绘制眼球背景 (白色)
  int eyeRadius = min(tft.width(), tft.height()) / 3;
  tft.fillCircle(tft.width()/2, tft.height()/2, eyeRadius, TFT_WHITE);
  
  // 绘制瞳孔 (黑色)
  int pupilRadius = eyeRadius / 3;
  tft.fillCircle(screenX, screenY, pupilRadius, TFT_BLACK);
  
  // 显示坐标信息
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(5, 5);
  tft.printf("X:%d Y:%d", receivedX, receivedY);
  
  // 显示连接状态
  tft.setCursor(5, tft.height() - 15);
  if (dataTimeout) {
    tft.print("状态: 超时");
    tft.setTextColor(TFT_RED, TFT_BLACK);
  } else {
    tft.print("状态: 已连接");
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
  }
  
  // 在眼球下方显示当前坐标
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setCursor(tft.width()/2 - 30, tft.height()/2 + eyeRadius + 10);
  tft.printf("(%d,%d)", currentEyeX, currentEyeY);
}
