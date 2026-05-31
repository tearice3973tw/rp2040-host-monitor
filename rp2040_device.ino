// ======================================================
// RP2040 Host Metrics Receiver + Wi-Fi TCP Client (HARDWARE ALIGNED VERSION)
// Aligned with TK013F0320-PICO Hardware Specification
// Protocol: Key1:Value1|Key2:Value2|... \n 
// Display: Adafruit ST7789 240x240 (SPI1)
// ======================================================

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include <WiFi.h>        
#include <WiFiClient.h>  

// =================== 全域配置 (Global Configuration) ===================
const char* WIFI_SSID = "homewifi";     
const char* WIFI_PASS = "david0932"; 

const char* HOST_IP = "192.168.0.101"; 
const int HOST_PORT = 8080;             

const long RECONNECT_DELAY_MS = 5000;   
const unsigned long WIFI_WAIT_TIMEOUT = 20000;    

// =================== LCD Pin Definitions (TK013F0320 Spec) ===================
#define TFT_CS   9
#define TFT_DC   8
#define TFT_RST  12 
#define TFT_BL   13 
#define TFT_MOSI 11
#define TFT_SCLK 10

#define SCREEN_W 240
#define SCREEN_H 240

// =================== 全域狀態變數 ===================
struct SystemMetrics {
    float cpu_usage = 0.0f;
    float ram_usage = 0.0f;
    float disk_usage = 0.0f;
    float temp = -99.0f; 
};

SystemMetrics currentMetrics;
WiFiClient client;

// 【關鍵修正】對齊 TK013F0320 規範：使用 &SPI1 構造函數
Adafruit_ST7789 tft = Adafruit_ST7789(&SPI1, TFT_CS, TFT_DC, TFT_RST);

bool isConnectedToHost = false;
long lastReconnectAttemptTime = 0; 
bool lcdInitialized = false;

// --- Function Prototypes ---
void drawMetricBox(int x, int y, int w, int h, const char* label, float value, uint16_t labelColor, uint16_t bgColor);
void drawHeader(uint16_t statusColor);
void initDisplay();
void updateDisplay();
void parseMetricString(const String& dataString, SystemMetrics* metrics);
void connectToHost();
void attemptTcpConnection();
void receiveData();

// =================== 核心功能函式 ===================

void parseMetricString(const String& dataString, SystemMetrics* metrics) {
    int index = 0;
    while (index < dataString.length()) {
        int pipeIndex = dataString.indexOf('|', index);
        if (pipeIndex == -1) pipeIndex = dataString.length();
        String pair = dataString.substring(index, pipeIndex);
        int colonIndex = pair.indexOf(':');
        if (colonIndex != -1) {
            String key = pair.substring(0, colonIndex);
            float value = pair.substring(colonIndex + 1).toFloat();
            key.trim();
            if (key == "CPU") metrics->cpu_usage = value;
            else if (key == "RAM") metrics->ram_usage = value;
            else if (key == "DISK") metrics->disk_usage = value;
            else if (key == "TEMP") metrics->temp = value;
        }
        index = pipeIndex + 1;
    }
}

void drawMetricBox(int x, int y, int w, int h, const char* label, float value, uint16_t labelColor, uint16_t bgColor) {
    tft.fillRoundRect(x, y, w, h, 8, bgColor);
    // 襯底白色大字標籤（確保可見）
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(2);
    tft.setCursor(x + 4, y + 5);
    tft.print(label);
    // 數值居中
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(3);
    String valStr = (value < -90.0f) ? "N/A" : String(value, 1) + (strcmp(label, "TEMP") == 0 ? "C" : "%");
    int16_t x1, y1; uint16_t w1, h1;
    tft.getTextBounds(valStr, 0, 0, &x1, &y1, &w1, &h1);
    tft.setCursor(x + (w - w1) / 2, y + (h - h1) / 2 + 6);
    tft.print(valStr);
}
// 繪製螢幕頂部的標題和狀態欄
void drawHeader(uint16_t statusColor) {
    tft.fillRect(0, 0, SCREEN_W, 30, 0x1A2B); 
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.setCursor(50, 10);
    tft.print("SYSTEM MONITOR");
    tft.setTextColor(statusColor);
    tft.setCursor(SCREEN_W - 80, 10);
    tft.print("STATUS:");
    tft.setCursor(SCREEN_W - 50, 10);
    tft.print(isConnectedToHost ? "ONLINE" : "OFFLINE");
}

// 在 LCD 上顯示初始化訊息（覆蓋整個畫面）
void drawInitMessage(const char* line1, const char* line2, uint16_t color) {
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextColor(color);
    tft.setTextSize(1);
    tft.setCursor(10, 80);
    tft.print(line1);
    if (line2 != NULL) {
        tft.setCursor(10, 100);
        tft.print(line2);
    }
}

// 在 LCD 上顯示 Wi-Fi 連線進度
void drawWifiProgress(int attemptCount) {
    tft.fillRect(0, SCREEN_H - 40, SCREEN_W, 40, 0x000A);
    tft.setTextColor(ST77XX_YELLOW);
    tft.setTextSize(1);
    tft.setCursor(10, SCREEN_H - 30);
    tft.print("WiFi: Connecting...");
    tft.setCursor(10, SCREEN_H - 15);
    tft.print("Attempt: ");
    tft.print(attemptCount);
}

// 清除並更新數值區域（不觸碰方框和標籤）
void updateMetricValue(int x, int y, int w, int h, float value, const char* label) {
    tft.setTextColor(ST77XX_BLACK);
    tft.setTextSize(2);
    // 清除標籤區域邊界以下到方框底部（避免殘影）
    tft.fillRect(x + 2, y + 22, w - 4, h - 26, ST77XX_BLACK);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(3);
    String valStr = (value < -90.0f) ? "N/A" : String(value, 1) + (strcmp(label, "TEMP") == 0 ? "C" : "%");
    int16_t x1, y1; uint16_t w1, h1;
    tft.getTextBounds(valStr, 0, 0, &x1, &y1, &w1, &h1);
    tft.setCursor(x + (w - w1) / 2, y + (h - h1) / 2 + 6);
    tft.print(valStr);
}

// 初始化顯示（完整繪製一次，之後不再重繪背景）
void initDisplay() {
    tft.fillScreen(ST77XX_BLACK);
    drawHeader(ST77XX_GREEN);
    int rowH = 100; int colW = 115; int gap = 10; int startY = 38;
    drawMetricBox(gap, startY, colW, rowH, "CPU", currentMetrics.cpu_usage, ST77XX_RED, 0x1A2B);
    drawMetricBox(colW + gap + gap, startY, colW, rowH, "RAM", currentMetrics.ram_usage, ST77XX_GREEN, 0x001A);
    drawMetricBox(gap, startY + rowH + 8, colW, rowH, "DISK", currentMetrics.disk_usage, ST77XX_CYAN, 0x001A);
    drawMetricBox(colW + gap + gap, startY + rowH + 8, colW, rowH, "TEMP", currentMetrics.temp, ST77XX_ORANGE, 0x1A2B);
}

// 更新顯示（只更新數值，不重繪方框和標籤）
void updateDisplay() {
    int rowH = 100; int colW = 115; int gap = 10; int startY = 38;
    updateMetricValue(gap, startY, colW, rowH, currentMetrics.cpu_usage, "CPU");
    updateMetricValue(colW + gap + gap, startY, colW, rowH, currentMetrics.ram_usage, "RAM");
    updateMetricValue(gap, startY + rowH + 8, colW, rowH, currentMetrics.disk_usage, "DISK");
    updateMetricValue(colW + gap + gap, startY + rowH + 8, colW, rowH, currentMetrics.temp, "TEMP");
}

void attemptTcpConnection() {
    if (client.connected()) return; 
    
    // 在 LCD 上顯示 TCP 連線狀態
    drawInitMessage("Connecting to", "Host Server...", ST77XX_YELLOW);
    
    Serial.printf("[NETWORK] [ATTEMPT] Trying TCP connection to %s:%d...\n", HOST_IP, HOST_PORT);

    if (client.connect(HOST_IP, HOST_PORT)) {
        isConnectedToHost = true;
        lastReconnectAttemptTime = millis();
        Serial.println("✅ [NETWORK] SUCCESS: Connected to Host Server!");
        // LCD 顯示成功，之後重新繪製 2x2 畫面（保留標籤和方框）
        delay(500);
        initDisplay(); // 恢復完整 2x2 畫面
    } else {
        isConnectedToHost = false;
        Serial.printf("❌ [NETWORK] [FAILED] TCP Connection attempt failed.\n");
        // LCD 顯示失敗
        drawInitMessage("Host Failed!", "Retrying...", ST77XX_RED);
    }
}

void connectToHost() {
    Serial.println("\n===============================================");
    Serial.print("[NETWORK] [INIT] Starting Wi-Fi connection to SSID: ");
    Serial.println(WIFI_SSID);
    
    // 在 LCD 上顯示初始化狀態
    drawInitMessage("Initializing...", "WiFi Setup...", ST77XX_YELLOW);
    
    uint32_t startTime = millis();
    bool wifiSuccess = false;
    int attemptCount = 0;
    
    int status = WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.printf("[NETWORK] WiFi.begin() returned: %d\n", status);
    
    while (millis() - startTime < WIFI_WAIT_TIMEOUT) {
        int currentStatus = WiFi.status();
        attemptCount++;
        Serial.printf("[NETWORK] WiFi.status() = %d (attempted for %lu ms)\n", 
                      currentStatus, millis() - startTime);
        
        // 更新 LCD 連線進度
        drawWifiProgress(attemptCount);
        
        if (currentStatus == WL_CONNECTED) { 
            wifiSuccess = true; 
            Serial.printf("[NETWORK] WiFi connected! IP: %s\n", WiFi.localIP().toString().c_str());
            break; 
        }
        delay(500);
    } 
    
    if (!wifiSuccess) { 
        Serial.println("\n❌ [NETWORK] FAILED: WiFi Connection Timeout.");
        Serial.printf("[NETWORK] Final WiFi.status() = %d\n", WiFi.status());
        // 在 LCD 上顯示失敗
        drawInitMessage("WiFi Failed!", "Check SSID/Password", ST77XX_RED);
        delay(2000);
        return; 
    }
    
    // Wi-Fi 成功，顯示連線資訊
    drawInitMessage("WiFi Connected!", WiFi.localIP().toString().c_str(), ST77XX_GREEN);
    delay(1000);
    
    attemptTcpConnection();
}

void receiveData() {
    while (client.available()) {
        String dataStream = "";
        byte incomingByte;
        do {
            incomingByte = client.read();
            dataStream += (char)incomingByte;
        } while (incomingByte != '\n' && client.available() > 0);
        if (incomingByte == '\n') {
            dataStream.trim();
            parseMetricString(dataStream, &currentMetrics);
            updateDisplay();
            Serial.print("✅ [DATA] Received: "); Serial.println(dataStream);
        }
    }
}

void setup() {
    Serial.begin(115200);
    uint32_t serialStart = millis();
    while (!Serial && (millis() - serialStart < 3000)) {
        delay(10);
    }
    Serial.println("\n===============================================");
    Serial.println("[SYSTEM] RP2040 Monitor + TCP Client Initializing...");

    // 【關鍵修正】對齊 TK013F0320 規範：配置 SPI1
    SPI1.setTX(TFT_MOSI);
    SPI1.setSCK(TFT_SCLK);

    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);

    tft.init(SCREEN_W, SCREEN_H); 
    lcdInitialized = true;
    Serial.println("[LCD] [SUCCESS] Display Initialized OK.");
    tft.setRotation(3); 
    initDisplay(); // 初始化完整畫面（方框+標籤+初始數值）

    connectToHost();
}

void loop() {
    if (!lcdInitialized) return;
    if (!isConnectedToHost) {
        if (millis() - lastReconnectAttemptTime >= RECONNECT_DELAY_MS && WiFi.status() == WL_CONNECTED) {
            attemptTcpConnection(); 
        }
    } else if (client.connected()) {
        receiveData();
    }
    static unsigned long lastBlink = 0;
    if (millis() - lastBlink > 2000) {
        lastBlink = millis();
        static bool dotOn = false; dotOn = !dotOn;
        uint16_t indicatorColor = isConnectedToHost ? ST77XX_GREEN : ST77XX_RED;
        tft.fillRect(SCREEN_W - 20, 10, 15, 12, dotOn ? indicatorColor : 0x1A2B); 
    }
    delay(10);
}