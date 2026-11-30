#include <WiFi.h>
#include <PubSubClient.h>
#include "esp_system.h"     // esp_reset_reason()
#include "esp_heap_caps.h"  // esp_get_minimum_free_heap_size()

// ================= 配置区 =================
const char* WIFI_SSID = "秀";
const char* WIFI_PASS = "123789zxh";
const char* MQTT_BROKER = "broker.emqx.io";
const int MQTT_PORT = 1883;

const char* TOPIC_DATA = "esp32s3/data";
const char* TOPIC_CMD  = "esp32s3/cmd";
// =========================================

WiFiClient espClient;
PubSubClient client(espClient);

// ---- LED 状态（用于上报 act.led 字段，Qt 控制页将来会读它）----
uint8_t ledR = 0, ledG = 0, ledB = 0;
uint8_t ledBrightness = 100;
const char* ledMode = "off";

// ---- 运行统计 ----
uint32_t wifiDropCount = 0;   // WiFi 断线次数
uint32_t pubOkCount = 0;      // 发送成功次数
uint32_t pubFailCount = 0;    // 发送失败次数

String getClientId() {
  return "esp32s3_" + String((uint32_t)ESP.getEfuseMac(), HEX);
}

void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("连接 WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf("\nWiFi 连接成功, IP: %s\n", WiFi.localIP().toString().c_str());
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (payload == nullptr || length == 0) return;  // 空消息防护

  String message;
  for (unsigned int i = 0; i < length; i++) message += (char)payload[i];
  message.trim();
  Serial.printf("[接收] %s\n", message.c_str());

  // 兼容 ON/OFF 和旧的 N/F 结尾协议
  if (message.equalsIgnoreCase("ON") || message.endsWith("N")) {
    neopixelWrite(48, 0, 255, 0);
    ledR = 0; ledG = 255; ledB = 0; ledMode = "on";
    Serial.println("[动作] 开灯");
  } else if (message.equalsIgnoreCase("OFF") || message.endsWith("F")) {
    neopixelWrite(48, 0, 0, 0);
    ledR = 0; ledG = 0; ledB = 0; ledMode = "off";
    Serial.println("[动作] 关灯");
  }
}

void connectToMQTT() {
  while (!client.connected()) {
    String clientId = getClientId();
    Serial.printf("尝试连接 MQTT (ID: %s)...\n", clientId.c_str());
    if (client.connect(clientId.c_str())) {
      Serial.println("MQTT 连接成功");
      client.subscribe(TOPIC_CMD);
      Serial.printf("[订阅] %s\n", TOPIC_CMD);
    } else {
      Serial.printf("MQTT 连接失败，状态码: %d，3秒后重试...\n", client.state());
      delay(3000);
    }
  }
}

// ============ 核心改动：发布富遥测（v2 协议）============
void publishTelemetry() {
  float temp = temperatureRead();

  char payload[512];   // 注意：缓冲区必须够大，v2 报文约 400 字节
  int n = snprintf(payload, sizeof(payload),
    "{\"v\":2,\"ts\":%lu,"
    "\"env\":{\"temp\":%.2f,\"humi\":null},"
    "\"net\":{\"rssi\":%d,\"ch\":%d,\"ip\":\"%s\",\"mac\":\"%s\",\"drops\":%lu},"
    "\"sys\":{\"heap\":%lu,\"minHeap\":%lu,\"flashMB\":%d,\"sketchKB\":%d,"
    "\"chip\":\"%s\",\"sdk\":\"%s\",\"reset\":%d,\"uptimeS\":%lu},"
    "\"act\":{\"led\":{\"r\":%d,\"g\":%d,\"b\":%d,\"brightness\":%d,\"mode\":\"%s\"}}}",
    (unsigned long)(millis() / 1000),                  // ts
    temp,                                              // env.temp
    WiFi.RSSI(), WiFi.channel(),                       // net.rssi / ch
    WiFi.localIP().toString().c_str(),                 // net.ip
    WiFi.macAddress().c_str(),                         // net.mac
    (unsigned long)wifiDropCount,                      // net.drops
    (unsigned long)ESP.getFreeHeap(),                  // sys.heap
    (unsigned long)esp_get_minimum_free_heap_size(),   // sys.minHeap
    (int)(ESP.getFlashChipSize() / (1024 * 1024)),     // sys.flashMB
    (int)(ESP.getSketchSize() / 1024),                 // sys.sketchKB
    ESP.getChipModel(),                                // sys.chip
    ESP.getSdkVersion(),                               // sys.sdk
    (int)esp_reset_reason(),                           // sys.reset
    (unsigned long)(millis() / 1000),                  // sys.uptimeS
    ledR, ledG, ledB, ledBrightness, ledMode);         // act.led

  if (n < 0 || n >= (int)sizeof(payload)) {
    Serial.println("[发送] JSON 组装失败（缓冲区不足）");
    return;
  }

  if (client.publish(TOPIC_DATA, payload)) {
    pubOkCount++;
  } else {
    pubFailCount++;
    Serial.printf("[发送] 失败 state=%d 累计成功=%lu 失败=%lu\n",
                  client.state(), pubOkCount, pubFailCount);
  }
  Serial.printf("[发送] %s\n", payload);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  neopixelWrite(48, 0, 0, 0);

  connectToWiFi();

  client.setServer(MQTT_BROKER, MQTT_PORT);
  client.setCallback(mqttCallback);
  client.setKeepAlive(60);
  client.setBufferSize(512);   // ★ 关键！默认 256 装不下 v2 报文，会静默发送失败

  connectToMQTT();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi 断开，重新连接...");
    wifiDropCount++;           // 统计断线次数
    connectToWiFi();
    connectToMQTT();           // WiFi 重连后 MQTT 也可能要重连
  }

  if (!client.connected()) {
    connectToMQTT();
  }

  client.loop();

  static unsigned long lastPub = 0;
  if (millis() - lastPub > 5000) {
    lastPub = millis();
    publishTelemetry();        // 原来拼 JSON 的那 3 行，换成调用这个函数
  }
}