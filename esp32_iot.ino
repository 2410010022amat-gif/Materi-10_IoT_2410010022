/*
  Proyek Mini: Dashboard Node-RED untuk Kontrol Relay dan Monitoring Suhu
  - Kirim suhu DHT22 tiap 3 detik  -> iot/2410010022/sensor/suhu
  - Terima "ON"/"OFF" untuk relay   <- iot/2410010022/aktuator/relay (GPIO 26)
  - Terima PWM 0-255 untuk LED      <- iot/2410010022/aktuator/pwm   (GPIO 2)

  Library (Library Manager): PubSubClient (Nick O'Leary), DHT sensor library (Adafruit)
*/
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ====== GANTI BAGIAN INI ======
const char* NIM       = "2410010022";          // samakan dengan di flow Node-RED
const char* WIFI_SSID = "Wokwi-GUEST";       // ganti dengan WiFi asli jika pakai board fisik
const char* WIFI_PASS = "";
// ==============================

const char* MQTT_SERVER = "broker.hivemq.com";  // harus sama dengan broker di Node-RED
const int   MQTT_PORT   = 1883;

#define DHT_PIN    4
#define DHT_TYPE   DHT22
#define RELAY_PIN  26
#define LED_PIN    2
#define RELAY_ACTIVE_LOW false   // ubah ke true jika relay kamu aktif LOW

#define PWM_FREQ 5000
#define PWM_RES  8               // 8 bit = 0-255

DHT dht(DHT_PIN, DHT_TYPE);
WiFiClient espClient;
PubSubClient client(espClient);

String topicSuhu, topicRelay, topicPwm;
unsigned long lastSend = 0;
const unsigned long SEND_INTERVAL = 3000;  // 3 detik

void setRelay(bool on) {
  bool level = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(RELAY_PIN, level ? HIGH : LOW);
  Serial.println(on ? "Relay: ON" : "Relay: OFF");
}

void setPwm(int value) {
  value = constrain(value, 0, 255);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, value);
#else
  ledcWrite(0, value);
#endif
  Serial.print("PWM LED: ");
  Serial.println(value);
}

void callback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  Serial.print("Pesan masuk [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(msg);

  String t = String(topic);
  if (t == topicRelay) {
    msg.toUpperCase();
    if (msg == "ON")       setRelay(true);
    else if (msg == "OFF") setRelay(false);
  } else if (t == topicPwm) {
    setPwm(msg.toInt());
  }
}

void connectWiFi() {
  Serial.print("Menghubungkan WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" terhubung!");
}

void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Menghubungkan MQTT...");
    String clientId = "esp32-" + String(NIM) + "-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println(" berhasil");
      client.subscribe(topicRelay.c_str());
      client.subscribe(topicPwm.c_str());
    } else {
      Serial.print(" gagal, rc=");
      Serial.println(client.state());
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  topicSuhu  = "iot/" + String(NIM) + "/sensor/suhu";
  topicRelay = "iot/" + String(NIM) + "/aktuator/relay";
  topicPwm   = "iot/" + String(NIM) + "/aktuator/pwm";

  pinMode(RELAY_PIN, OUTPUT);
  setRelay(false);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(LED_PIN, 0);
#endif
  setPwm(0);

  dht.begin();
  connectWiFi();
  client.setServer(MQTT_SERVER, MQTT_PORT);
  client.setCallback(callback);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!client.connected()) connectMQTT();
  client.loop();

  unsigned long now = millis();
  if (now - lastSend >= SEND_INTERVAL) {
    lastSend = now;
    float suhu = dht.readTemperature();
    if (isnan(suhu)) {
      Serial.println("Gagal membaca DHT22");
      return;
    }
    char buf[16];
    dtostrf(suhu, 4, 1, buf);
    client.publish(topicSuhu.c_str(), buf);
    Serial.print("Kirim suhu: ");
    Serial.println(buf);
  }
}
