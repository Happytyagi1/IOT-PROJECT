/*
 * SENG3030 Project Prototype - M5StickC Plus firmware
    Programmed by: Happy Tyagi (happy7470) 
 *
 * - Power button click : toggle sending sensor data (blue = off, green = on)
 * - Sensor data        : published once per second under SENG3030/<Day>/<user>/
 * - M5 (front) button  : send last audio clip on <base>mic/meta and <base>mic/bytes
 * - Control messages   : SENG3030/<Day>/<controller>/<user>/subscribe | unsubscribe
 *                        payload = topic filter to subscribe / unsubscribe
 * - Display            : locks onto the first topic received, shake to release + beep
 * - Audio              : bytes received on any /mic/bytes topic are played
 *
 * Audio format (send and receive): 8000 Hz, 16-bit signed, mono, little-endian.
 */


#include <M5Unified.h>
#include <M5UnitENV.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <vector>

// ---------------- SET THESE ----------------
const char* ssid = "Happy Tyagi";
const char* password = "rachana7015";
const String mqtt_username = "happy7470";  // e.g. jsmith1234
const String mqtt_password = "7470";       // last four digits
const String mqtt_day = "Friday";          // your section day
// Users allowed to control this device (both team members)
const std::vector<String> controllers = {"happy7470", "dattu1022"};
// -------------------------------------------

const char* mqtt_broker = "p07da41d.ala.us-east-1.emqxsl.com";
const int mqtt_port = 8883;
const String mqtt_base = "SENG3030/" + mqtt_day + "/" + mqtt_username + "/";

const char* ca_cert = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDrzCCApegAwIBAgIQCDvgVpBCRrGhdWrJWZHHSjANBgkqhkiG9w0BAQUFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBD
QTAeFw0wNjExMTAwMDAwMDBaFw0zMTExMTAwMDAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IENBMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEA4jvhEXLeqKTTo1eqUKKPC3eQyaKl7hLOllsB
CSDMAZOnTjC3U/dDxGkAV53ijSLdhwZAAIEJzs4bg7/fzTtxRuLWZscFs3YnFo97
nh6Vfe63SKMI2tavegw5BmV/Sl0fvBf4q77uKNd0f3p4mVmFaG5cIzJLv07A6Fpt
43C/dxC//AH2hdmoRBBYMql1GNXRor5H4idq9Joz+EkIYIvUX7Q6hL+hqkpMfT7P
T19sdl6gSzeRntwi5m3OFBqOasv+zbMUZBfHWymeMr/y7vrTC0LUq7dBMtoM1O/4
gdW7jVg/tRvoSSiicNoxBN33shbyTApOB6jtSj1etX+jkMOvJwIDAQABo2MwYTAO
BgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4EFgQUA95QNVbR
TLtm8KPiGxvDl7I90VUwHwYDVR0jBBgwFoAUA95QNVbRTLtm8KPiGxvDl7I90VUw
DQYJKoZIhvcNAQEFBQADggEBAMucN6pIExIK+t1EnE9SsPTfrgT1eXkIoyQY/Esr
hMAtudXH/vTBH1jLuG2cenTnmCmrEbXjcKChzUyImZOMkXDiqw8cvpOp/2PV5Adg
06O/nVsJ8dWO41P0jmP6P6fbtGbfYmbW0W5BjfIttep3Sp+dWOIrWcBAI+0tKIJF
PnlUkiaY4IBIqDfv8NZ5YBberOgOzW6sRBc4L0na4UU+Krk2U886UAb3LujEV0ls
YSEY1QSteDwsOoBrp+uvFRTp2InBuThs4pFsiv9kuXclVzDAGySj4dzp30d8tbQk
CAUw7C29C79Fv1C5qfPrmAESrciIxpg0X40KPMbp1ZWVbd4=
-----END CERTIFICATE-----
)EOF";

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ENV unit (external I2C port)
#define EXT_SDA 32
#define EXT_SCL 33
SHT3X sht3x;
QMP6988 qmp;
bool env_ok = false;
unsigned long last_publish = 0;
m5::imu_data_t imu;

// Audio: 8000 Hz, 16-bit signed, mono
static constexpr size_t record_length = 240;                         // samples per block
static constexpr size_t record_number = 50;                          // blocks in ring
static constexpr size_t record_size = record_length * record_number; // 12000 samples = 1.5 s
static constexpr uint32_t sample_rate = 8000;
static constexpr size_t chunk_bytes = 2000;      // bytes per MQTT audio message
static constexpr size_t mqtt_buffer_size = 8192;
static constexpr size_t play_max_bytes = 48000;
static int16_t* rec_data;
static size_t rec_idx = 0;
static uint8_t* play_data;
static size_t play_len = 0;
static size_t play_expected = 0;
static bool play_ready = false;

// State
bool sending = false;
bool locked = false;
String shown_topic = "";
String shown_value = "";
bool redraw = true;

struct Command {
  bool subscribe;
  String filter;
};
std::vector<Command> commands;  // received in callback, handled in loop()
std::vector<String> subs;       // current data subscriptions

// ---------------- Speaker / mic (cannot run at the same time) ----------------
unsigned long last_shake = 0;

void use_speaker(bool on) {
  if (on) {
    while (M5.Mic.isRecording()) delay(1);
    M5.Mic.end();
    M5.Speaker.begin();
    M5.Speaker.setVolume(255);
  } else {
    while (M5.Speaker.isPlaying()) delay(1);
    M5.Speaker.end();
    M5.Mic.begin();
  }
}

void beep() {
  use_speaker(true);
  M5.Speaker.tone(4000, 150);
  delay(160);
  use_speaker(false);
}

void play_audio() {
  use_speaker(true);
  M5.Speaker.playRaw((const int16_t*)play_data, play_len / 2, sample_rate, false, 1, 0);
  use_speaker(false);  // waits for playback to finish
  play_len = 0;
  play_expected = 0;
  play_ready = false;
}

// Keep recording into the ring buffer
void record_audio() {
  if (M5.Mic.isEnabled()) {
    if (M5.Mic.record(&rec_data[rec_idx * record_length], record_length, sample_rate)) {
      if (++rec_idx >= record_number) rec_idx = 0;
    }
  }
}

void send_bytes(const String& topic, uint8_t* data, size_t len) {
  for (size_t off = 0; off < len; off += chunk_bytes) {
    size_t n = min(chunk_bytes, len - off);
    client.publish(topic.c_str(), data + off, n, false);
    client.loop();
  }
}

// Send the last 1.5 s of audio, oldest block first
void send_audio() {
  while (M5.Mic.isRecording()) delay(1);
  size_t total = record_size * sizeof(int16_t);
  String meta = "numbytes: " + String(total);
  client.publish((mqtt_base + "mic/meta").c_str(), meta.c_str());

  uint8_t* bytes = (uint8_t*)rec_data;
  size_t start = rec_idx * record_length * sizeof(int16_t);
  String topic = mqtt_base + "mic/bytes";
  send_bytes(topic, bytes + start, total - start);
  send_bytes(topic, bytes, start);
  Serial.printf("Sent %u audio bytes\n", (unsigned)total);
}

// ---------------- Sensors ----------------
void setup_unit_env() {
  if (!qmp.begin(&Wire, QMP6988_SLAVE_ADDRESS_L, EXT_SDA, EXT_SCL, 400000U)) {
    Serial.println("Couldn't find QMP6988");
    return;
  }
  if (!sht3x.begin(&Wire, SHT3X_I2C_ADDR, EXT_SDA, EXT_SCL, 400000U)) {
    Serial.println("Couldn't find SHT3X");
    return;
  }
  env_ok = true;
}

void pub(const char* sub, float value) {
  char buf[20];
  snprintf(buf, sizeof(buf), "%0.2f", value);
  client.publish((mqtt_base + sub).c_str(), buf);
}

void publish_sensors() {
  pub("battery", M5.Power.getBatteryVoltage());
  pub("imu/accel/x", imu.accel.x);
  pub("imu/accel/y", imu.accel.y);
  pub("imu/accel/z", imu.accel.z);
  pub("imu/gyro/x", imu.gyro.x);
  pub("imu/gyro/y", imu.gyro.y);
  pub("imu/gyro/z", imu.gyro.z);
  if (env_ok) {
    if (sht3x.update()) {
      pub("sht30/temperature", sht3x.cTemp);
      pub("sht30/humidity", sht3x.humidity);
    }
    if (qmp.update()) {
      pub("qmp/temperature", qmp.cTemp);
      pub("qmp/pressure", qmp.pressure);
    }
  }
}

// Read IMU; a strong shake releases the display and beeps
void check_shake() {
  if (!M5.Imu.update()) return;
  imu = M5.Imu.getImuData();
  float g = sqrtf(imu.accel.x * imu.accel.x + imu.accel.y * imu.accel.y + imu.accel.z * imu.accel.z);
  if (g > 2.5f && millis() - last_shake > 1000) {
    last_shake = millis();
    locked = false;
    shown_topic = "";
    shown_value = "";
    redraw = true;
    beep();
  }
}

// ---------------- Display ----------------
void draw_screen() {
  redraw = false;
  M5.Display.fillScreen(sending ? TFT_DARKGREEN : TFT_BLUE);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.setCursor(0, 4);
  M5.Display.setTextSize(2);
  M5.Display.printf("%s  subs:%d\n", sending ? "SENDING" : "NOT SENDING", (int)subs.size());
  M5.Display.drawFastHLine(0, 24, M5.Display.width(), TFT_WHITE);
  M5.Display.setCursor(0, 32);
  if (!locked) {
    M5.Display.println("Waiting for");
    M5.Display.println("message...");
    return;
  }
  // Drop "SENG3030/<Day>/" so the topic fits
  int i = shown_topic.indexOf('/', shown_topic.indexOf('/') + 1);
  M5.Display.println(shown_topic.substring(i + 1));
  M5.Display.setTextSize(3);
  M5.Display.println(shown_value);
}

// ---------------- MQTT ----------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String t = topic;

  // Control messages from allowed users
  for (auto& c : controllers) {
    String pre = "SENG3030/" + mqtt_day + "/" + c + "/" + mqtt_username + "/";
    if (t == pre + "subscribe" || t == pre + "unsubscribe") {
      String filter;
      for (unsigned int i = 0; i < length; i++) filter += (char)payload[i];
      filter.trim();
      commands.push_back({t.endsWith("/subscribe"), filter});
      return;
    }
  }

  String value;
  if (t.endsWith("/mic/bytes")) {
    size_t n = min((size_t)length, play_max_bytes - play_len);
    memcpy(play_data + play_len, payload, n);
    play_len += n;
    // Play once the full clip from mic/meta has arrived, or each piece if no meta seen
    if (play_expected == 0 || play_len >= play_expected || play_len >= play_max_bytes) {
      play_ready = true;
    }
    value = "[audio " + String(length) + " B]";
  } else {
    for (unsigned int i = 0; i < length && i < 60; i++) value += (char)payload[i];
    if (t.endsWith("/mic/meta")) {
      int p = value.indexOf(':');
      play_expected = value.substring(p + 1).toInt();
      play_len = 0;
    }
  }

  if (!locked) {
    locked = true;
    shown_topic = t;
  }
  if (t == shown_topic) {
    shown_value = value;
    redraw = true;
  }
}

void process_commands() {
  for (auto& c : commands) {
    if (c.subscribe) {
      if (client.subscribe(c.filter.c_str())) {
        bool found = false;
        for (auto& s : subs) found |= (s == c.filter);
        if (!found) subs.push_back(c.filter);
        Serial.println("Subscribed: " + c.filter);
      }
    } else {
      client.unsubscribe(c.filter.c_str());
      for (size_t i = 0; i < subs.size(); i++) {
        if (subs[i] == c.filter) { subs.erase(subs.begin() + i); break; }
      }
      Serial.println("Unsubscribed: " + c.filter);
    }
    redraw = true;
  }
  commands.clear();
}

void setup_wifi() {
  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
}

void connectToMQTTBroker() {
  while (!client.connected()) {
    String client_id = "esp32-client-" + String(WiFi.macAddress());
    if (client.connect(client_id.c_str(), mqtt_username.c_str(), mqtt_password.c_str())) {
      Serial.println("Connected to MQTT broker");
      // Only control topics at start-up, no data subscriptions
      for (auto& c : controllers) {
        String pre = "SENG3030/" + mqtt_day + "/" + c + "/" + mqtt_username + "/";
        client.subscribe((pre + "subscribe").c_str());
        client.subscribe((pre + "unsubscribe").c_str());
      }
      // Restore data subscriptions after a reconnect
      for (auto& s : subs) client.subscribe(s.c_str());
    } else {
      Serial.printf("MQTT connect failed, rc=%d, retry in 5 s\n", client.state());
      delay(5000);
    }
  }
}

// ---------------- Main ----------------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);

  M5.Display.setRotation(1);
  M5.Display.setTextSize(2);
  M5.Display.fillScreen(TFT_BLUE);
  M5.Display.setCursor(0, 4);
  M5.Display.println("Connecting...");

  setup_unit_env();

  rec_data = (int16_t*)heap_caps_malloc(record_size * sizeof(int16_t), MALLOC_CAP_8BIT);
  play_data = (uint8_t*)heap_caps_malloc(play_max_bytes, MALLOC_CAP_8BIT);
  memset(rec_data, 0, record_size * sizeof(int16_t));

  M5.Speaker.end();
  M5.Mic.begin();

  setup_wifi();
  espClient.setCACert(ca_cert);
  client.setServer(mqtt_broker, mqtt_port);
  client.setKeepAlive(60);
  client.setBufferSize(mqtt_buffer_size);
  client.setCallback(mqttCallback);
  connectToMQTTBroker();
  redraw = true;
}

void loop() {
  M5.update();
  if (!client.connected()) connectToMQTTBroker();
  client.loop();

  process_commands();
  record_audio();
  check_shake();

  if (M5.BtnPWR.wasClicked()) {
    sending = !sending;
    redraw = true;
  }
  if (M5.BtnA.wasPressed()) send_audio();

  if (sending && millis() - last_publish >= 1000) {
    last_publish = millis();
    publish_sensors();
  }

  if (play_ready) play_audio();
  if (redraw) draw_screen();
}
