#include <WiFi.h>
#include <HTTPClient.h>
#include "esp_camera.h"
#include <ArduinoJson.h>
#include "esp_wifi.h"

const char* WIFI_SSID     = "Door-Net";
const char* WIFI_PASSWORD = "PasswordDoor";

const uint8_t MIKROTIK_BSSID[6] = {0xF6, 0x1E, 0x57, 0xE5, 0x59, 0xAB};
const int     MIKROTIK_CHANNEL  = 1;
const bool    USE_DIRECT_BSSID  = true;

const char* SERVER_HOST   = "192.168.10.10";
const int   SERVER_PORT   = 80;

String roomId             = "Perpus1";
bool   bypassSchedule     = false;
bool   useFlashOnCapture  = true;
bool   enableUltrasonic   = true;
bool   printLiveSensorLog = true;

const float MIN_DISTANCE_CM     = 25.0f;
const float MAX_DISTANCE_CM     = 40.0f;
const float CANCEL_MIN_CM       = 20.0f;
const float CANCEL_MAX_CM       = 45.0f;
const int   COUNTDOWN_SECONDS   = 2;
const int   UNLOCK_DURATION_MS  = 5000;

#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

#define TRIG_PIN          13
#define ECHO_PIN          15
#define LED_GREEN_PIN      2
#define LED_RED_PIN       12
#define BUZZER_PIN        14
#define FLASH_LED_PIN      4
#define ONBOARD_RED_LED   33

bool RELAY_ACTIVE_LOW = true;

bool useActiveBuzzer = true;
bool BUZZER_ACTIVE_LOW = false;

#define FLASH_PWM_CHANNEL  2
#define FLASH_PWM_FREQ     5000
#define FLASH_PWM_RES      8
int flashBrightness = 60;

void flashOn()  { ledcWrite(FLASH_LED_PIN, flashBrightness); }
void flashOff() { ledcWrite(FLASH_LED_PIN, 0); }

unsigned long lastSensorLogMs = 0;

void setDoorLedState(bool greenOn, bool redOn) {
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(ONBOARD_RED_LED, OUTPUT);

  digitalWrite(LED_RED_PIN,   redOn   ? HIGH : LOW);
  digitalWrite(ONBOARD_RED_LED, redOn ? LOW : HIGH);

  if (RELAY_ACTIVE_LOW) {

    if (greenOn) {
      pinMode(LED_GREEN_PIN, OUTPUT);
      digitalWrite(LED_GREEN_PIN, LOW);
    } else {
      pinMode(LED_GREEN_PIN, INPUT);
    }
  } else {

    pinMode(LED_GREEN_PIN, OUTPUT);
    digitalWrite(LED_GREEN_PIN, greenOn ? HIGH : LOW);
  }
}

inline void buzzerWrite(bool on) {
  bool level = BUZZER_ACTIVE_LOW ? !on : on;
  digitalWrite(BUZZER_PIN, level ? HIGH : LOW);
}

void beepBuzzer(int durationMs) {
  if (useActiveBuzzer) {
    buzzerWrite(true);
    delay(durationMs);
    buzzerWrite(false);
  } else {

    unsigned long start = millis();
    while (millis() - start < (unsigned long)durationMs) {
      buzzerWrite(true);
      delayMicroseconds(200);
      buzzerWrite(false);
      delayMicroseconds(200);
    }
    buzzerWrite(false);
  }
}

void buzzerCondition1_Success() {
  beepBuzzer(120);
  delay(90);
  beepBuzzer(300);
}

void buzzerCondition2_OutOfSchedule() {
  for (int i = 0; i < 2; i++) { beepBuzzer(250); delay(150); }
}

void buzzerCondition3_Unregistered() {
  for (int i = 0; i < 3; i++) { beepBuzzer(150); delay(100); }
}

void buzzerCondition4_Tailgating() {
  for (int i = 0; i < 5; i++) { beepBuzzer(90); delay(70); }
}

void buzzerCondition5_NoFace() {
  beepBuzzer(600);
}

float readSingleUltrasonicOnce() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(4);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 12000UL);
  if (duration == 0) return 999.0f;

  float cm = (duration * 0.0343f) / 2.0f;
  if (cm < 0.4f) return 999.0f;
  return cm;
}

float readUltrasonicDistanceCm() {
  for (int attempt = 0; attempt < 3; attempt++) {
    float d = readSingleUltrasonicOnce();
    if (d < 999.0f) return d;
    delay(10);
  }
  return 999.0f;
}

bool runCountdownBeforeCapture() {
  Serial.printf("\n[SENSOR] Objek di zona ideal (%.0f - %.0f cm)! Tahan %d detik...\n", 
                MIN_DISTANCE_CM, MAX_DISTANCE_CM, COUNTDOWN_SECONDS);

  for (int sec = COUNTDOWN_SECONDS; sec >= 1; sec--) {
    Serial.printf("  -> [%d] jarak: %.1f cm\n", sec, readUltrasonicDistanceCm());
    for (int step = 0; step < 2; step++) {
      delay(480);
      float d = readUltrasonicDistanceCm();
      if (d < CANCEL_MIN_CM || d > CANCEL_MAX_CM) {
        Serial.printf("  -> [BATAL] Posisi keluar dari rentang ideal (%.1f cm). Capture dibatalkan.\n\n", d);
        return false;
      }
    }
  }
  Serial.println("  -> [POSISI PAS] Capture dengan flash...");
  return true;
}

void captureAndVerifyFace() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ERROR] Wi-Fi terputus! Mencoba menghubungkan kembali...");
    connectToWiFiNetwork();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[ERROR] Masih belum terhubung ke Wi-Fi. Ketik 'w' untuk konek ulang.");
      buzzerCondition5_NoFace();
      return;
    }
  }

  Serial.println("\n================================================================");
  Serial.printf("[ESP32-CAM %s] Mengambil foto...\n", roomId.c_str());

  if (useFlashOnCapture) { flashOn(); delay(150); }

  camera_fb_t* old_fb = esp_camera_fb_get();
  if (old_fb) esp_camera_fb_return(old_fb);
  if (useFlashOnCapture) delay(50);

  camera_fb_t* fb = esp_camera_fb_get();
  if (useFlashOnCapture) flashOff();

  if (!fb) {
    Serial.println("[ERROR] Gagal mengambil frame kamera!");
    buzzerCondition5_NoFace();
    return;
  }

  String url = String("http://") + SERVER_HOST + ":" + String(SERVER_PORT) +
               "/api/recognize?room=" + roomId +
               "&bypass_schedule=" + (bypassSchedule ? "true" : "false") +
               "&is_simulation=false";
  Serial.printf("[HTTP POST] %u bytes -> %s\n", fb->len, url.c_str());
  unsigned long startMs = millis();

  String boundary = "----FaceLockESP32CamBoundary";
  String head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"capture.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";

  uint32_t totalLen = head.length() + fb->len + tail.length();
  uint8_t* payloadBuf = (uint8_t*)malloc(totalLen);
  if (!payloadBuf) {
    Serial.println("[ERROR] Memori buffer HTTP tidak cukup!");
    esp_camera_fb_return(fb);
    return;
  }
  memcpy(payloadBuf, head.c_str(), head.length());
  memcpy(payloadBuf + head.length(), fb->buf, fb->len);
  memcpy(payloadBuf + head.length() + fb->len, tail.c_str(), tail.length());
  esp_camera_fb_return(fb);

  WiFiClient client;
  HTTPClient http;
  http.begin(client, url);
  http.setTimeout(15000);
  http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
  http.addHeader("Connection", "close");

  int httpCode = http.POST(payloadBuf, totalLen);
  free(payloadBuf);
  unsigned long elapsedMs = millis() - startMs;

  if (httpCode > 0) {
    String responseBody = http.getString();
    Serial.printf("[HTTP %d] Respons diterima dalam %lu ms\n", httpCode, elapsedMs);

    StaticJsonDocument<1536> doc;
    DeserializationError err = deserializeJson(doc, responseBody);

    if (!err) {
      String status     = doc["status"]     | "invalid";
      String decision   = doc["decision"]   | "DENY";
      String name       = doc["name"]       | "Tidak Terdaftar";
      String role       = doc["role"]       | "-";
      String nim        = doc["nim"]        | "-";
      String kelas      = doc["kelas"]      | "-";
      String room       = doc["room"]       | roomId;
      String subject    = doc["subject"]    | "-";
      String lecturer   = doc["lecturer"]   | "-";
      String startTime  = doc["start_time"] | "--:--";
      String endTime    = doc["end_time"]   | "--:--";
      String day        = doc["day"]        | "-";
      String wibTime    = doc["wib_time"]   | "--:--:--";
      String reason     = doc["reason"]     | "-";
      float distance    = doc["distance"]   | -1.0f;
      int facesDetected = doc["faces_detected"] | 0;
      int logId         = doc["log_id"]     | 0;

      Serial.println("\n---------------- HASIL VERIFIKASI ----------------");
      Serial.printf("  ID Log Web      : #%d\n", logId);
      Serial.printf("  Keputusan       : %s (Status: %s)\n", decision.c_str(), status.c_str());
      Serial.printf("  Ruangan         : %s\n", room.c_str());
      Serial.printf("  Jumlah Wajah    : %d\n", facesDetected);
      Serial.printf("  Nama            : %s (%s)\n", name.c_str(), role.c_str());
      Serial.printf("  NIM / NIP       : %s\n", nim.c_str());
      Serial.printf("  Kelas           : %s\n", kelas.c_str());
      Serial.printf("  Mata Kuliah     : %s\n", subject.c_str());
      Serial.printf("  Dosen           : %s\n", lecturer.c_str());
      Serial.printf("  Jadwal          : %s - %s WIB (%s)\n", startTime.c_str(), endTime.c_str(), day.c_str());
      Serial.printf("  Waktu Scan      : %s WIB | Jarak L2: %.4f\n", wibTime.c_str(), distance);
      Serial.printf("  Alasan          : %s\n", reason.c_str());

      if (decision == "ACCEPT" || status == "success") {
        Serial.println("  Hardware        : [KONDISI 1 - DIIZINKAN] LED HIJAU / Solenoid ON (5 dtk) & Buzzer Sukses");
        setDoorLedState(true, false);
        buzzerCondition1_Success();
        delay(UNLOCK_DURATION_MS);
        setDoorLedState(false, true);
        Serial.println("[STANDBY] Pintu terkunci kembali (LED Merah ON, Hijau OFF).");
      } else {

        if (status == "out_of_schedule") {
          Serial.println("  Hardware        : [KONDISI 2 - DI LUAR JADWAL] 2x Beep & LED Merah Kedip");
          for (int i = 0; i < 2; i++) {
            setDoorLedState(false, true);
            beepBuzzer(250);
            setDoorLedState(false, false);
            delay(150);
          }
        } else if (status == "invalid" || status == "unregistered") {
          Serial.println("  Hardware        : [KONDISI 3 - BELUM TERDAFTAR] 3x Beep & LED Merah Kedip");
          for (int i = 0; i < 3; i++) {
            setDoorLedState(false, true);
            beepBuzzer(150);
            setDoorLedState(false, false);
            delay(100);
          }
        } else if (status == "tailgating") {
          Serial.println("  Hardware        : [KONDISI 4 - >1 ORANG] 5x Alarm & LED Merah Kedip Cepat");
          for (int i = 0; i < 5; i++) {
            setDoorLedState(false, true);
            beepBuzzer(90);
            setDoorLedState(false, false);
            delay(70);
          }
        } else {
          Serial.println("  Hardware        : [KONDISI 5 - TANPA WAJAH] 1x Beep Panjang & LED Merah");
          setDoorLedState(false, true);
          buzzerCondition5_NoFace();
        }
        setDoorLedState(false, true);
      }
      Serial.println("--------------------------------------------------");
    } else {
      Serial.printf("[ERROR] JSON tidak valid: %s\n", err.c_str());
      buzzerCondition5_NoFace();
    }
  } else {
    Serial.printf("[HTTP ERROR] (%d): %s\n", httpCode, http.errorToString(httpCode).c_str());
    Serial.println("  -> Cek: backend jalan? IP benar? firewall MikroTik izinkan port 80?");
    buzzerCondition5_NoFace();
  }

  http.end();
  Serial.printf("\n[SIAP] Posisikan wajah pada jarak %.0f - %.0f cm atau ketik 'c'...\n", MIN_DISTANCE_CM, MAX_DISTANCE_CM);
}

void connectToWiFiNetwork() {
  Serial.printf("\n[WI-FI] Menghubungkan ke SSID '%s' (Mendukung Hidden SSID MikroTik)...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(100);

  WiFi.setSleep(false);

  if (USE_DIRECT_BSSID) {
    Serial.printf("  -> Mengunci koneksi langsung ke BSSID MikroTik [%02X:%02X:%02X:%02X:%02X:%02X, Kanal %d] (Hidden SSID Aktif)...\n",
                  MIKROTIK_BSSID[0], MIKROTIK_BSSID[1], MIKROTIK_BSSID[2],
                  MIKROTIK_BSSID[3], MIKROTIK_BSSID[4], MIKROTIK_BSSID[5], MIKROTIK_CHANNEL);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, MIKROTIK_CHANNEL, MIKROTIK_BSSID);
  } else {

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 0, NULL, false);
    wifi_config_t conf;
    if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) {
      conf.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
      conf.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
      conf.sta.bssid_set   = 0;
      esp_wifi_set_config(WIFI_IF_STA, &conf);
    }
    esp_wifi_connect();
  }

  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 40) {
    delay(500);
    Serial.print(".");
    retry++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WI-FI TERHUBUNG KE MIKROTIK]");
    Serial.printf("  IP ESP32-CAM : %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("  Gateway      : %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("  Subnet Mask  : %s\n", WiFi.subnetMask().toString().c_str());
    Serial.printf("  BSSID AP     : %s\n", WiFi.BSSIDstr().c_str());
    Serial.printf("  Kanal Wi-Fi  : %d\n", WiFi.channel());
    Serial.printf("  RSSI Sinyal  : %d dBm\n", WiFi.RSSI());
  } else {
    Serial.println("\n[WI-FI GAGAL] Tidak dapat terhubung ke MikroTik!");
    Serial.printf("  Status Eror Kode: %d\n", WiFi.status());
    Serial.println("  Panduan Cek MikroTik:");
    Serial.println("   1. Security Profile: WPA2-PSK saja (Centang AES-CCM, UNCHECK TKIP/WPA1/WPA3).");
    Serial.println("   2. Virtual AP: Pastikan 'Default Authentication' tercentang (YES).");
    Serial.println("   3. Master wlan1: Pastikan Channel Width = 20MHz (bukan 40MHz).");
    Serial.println("   4. Virtual AP: Pastikan DHCP Server aktif pada interface V-AP.");
    Serial.println("   5. Buka menu Log di Winbox untuk melihat alasan disconnect.");
  }
}

void testAllHardware() {
  Serial.println("\n[TES HARDWARE] Perhatikan tiap komponen:");

  Serial.printf("  1. LED HIJAU / SOLENOID (IO%d) ON 1.5 detik\n", LED_GREEN_PIN);
  setDoorLedState(true, false); delay(1500);
  setDoorLedState(false, true); delay(500);

  Serial.printf("  2. LED MERAH (IO%d) ON 1 detik\n", LED_RED_PIN);
  setDoorLedState(false, true); delay(1000);

  Serial.printf("  3. BUZZER (IO%d) bunyi 1 detik [mode %s, %s]\n", BUZZER_PIN,
                useActiveBuzzer ? "AKTIF" : "PASIF", BUZZER_ACTIVE_LOW ? "active-LOW" : "active-HIGH");
  beepBuzzer(1000); delay(300);

  Serial.printf("  4. FLASH (IO%d) ON 0.3 detik (kecerahan %d/255)\n", FLASH_LED_PIN, flashBrightness);
  flashOn(); delay(300); flashOff();

  float d = readUltrasonicDistanceCm();
  Serial.printf("  5. SENSOR (TRIG IO%d, ECHO IO%d): ", TRIG_PIN, ECHO_PIN);
  if (d >= 999.0f) Serial.println("TIDAK ADA PANTULAN -> cek kabel/pembagi tegangan ECHO");
  else             Serial.printf("%.1f cm -> OK\n", d);

  setDoorLedState(false, true);
  Serial.println("[TES HARDWARE SELESAI]\n");
}

void printHelpMenu() {
  String ip = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : String("BELUM TERHUBUNG");

  Serial.println("\n================ MENU SMART DOOR LOCK ESP32-CAM (LED / SOLENOID) ================");
  Serial.printf("  IP ESP32-CAM   : %s\n", ip.c_str());
  Serial.printf("  Target Server  : http://%s:%d/api/recognize\n", SERVER_HOST, SERVER_PORT);
  Serial.printf("  Ruang          : %s\n", roomId.c_str());
  Serial.printf("  Bypass Jadwal  : %s\n", bypassSchedule ? "ON" : "OFF");
  Serial.printf("  Sensor         : %s | TRIG=IO%d ECHO=IO%d | rentang %.0f - %.0f cm, tahan %d dtk\n",
                enableUltrasonic ? "ON" : "OFF", TRIG_PIN, ECHO_PIN, MIN_DISTANCE_CM, MAX_DISTANCE_CM, COUNTDOWN_SECONDS);
  Serial.printf("  LED Hijau/Relay: IO%d | Mode: %s\n", LED_GREEN_PIN,
                RELAY_ACTIVE_LOW ? "Active-LOW (Relay Optocoupler)" : "Active-HIGH (LED Biasa)");
  Serial.printf("  LED Merah      : IO%d\n", LED_RED_PIN);
  Serial.printf("  Buzzer         : IO%d | %s | %s\n", BUZZER_PIN,
                useActiveBuzzer ? "AKTIF (DC)" : "PASIF (nada)", BUZZER_ACTIVE_LOW ? "active-LOW" : "active-HIGH");
  Serial.printf("  Flash          : IO%d | %s\n", FLASH_LED_PIN, useFlashOnCapture ? "ON" : "OFF");
  Serial.println("----------------------------------------------------------------------------");
  Serial.println("  c -> Capture manual & kirim ke backend");
  Serial.println("  h -> Tes semua hardware satu per satu (LED Hijau/Solenoid, LED Merah, buzzer, flash, sensor)");
  Serial.println("  t -> Tes buzzer 1 detik");
  Serial.println("  z -> Tes pola buzzer kondisi 1-5");
  Serial.println("  m -> Ganti tipe buzzer (AKTIF <-> PASIF)");
  Serial.println("  i -> Balik logika buzzer (active-HIGH <-> active-LOW)");
  Serial.println("  k -> Balik logika LED Hijau/Relay (Active-HIGH <-> Active-LOW)");
  Serial.println("  g -> Tes LED Hijau / Solenoid (ACCEPT) 2 detik");
  Serial.println("  r -> Tes LED merah 2 detik");
  Serial.println("  d -> Log jarak live ON/OFF");
  Serial.println("  s -> Deteksi otomatis sensor ON/OFF");
  Serial.println("  b -> Bypass jadwal ON/OFF");
  Serial.println("  f -> Flash saat capture ON/OFF");
  Serial.println("  w -> Konek ulang Wi-Fi");
  Serial.println("  1 / 2 -> Pilih ruang GSG210 / GSG211");
  Serial.println("  ? -> Tampilkan menu ini");
  Serial.println("============================================================================\n");
}

void setup() {

  pinMode(BUZZER_PIN, OUTPUT);
  buzzerWrite(false);
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(ONBOARD_RED_LED, OUTPUT);
  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);
  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  pinMode(ECHO_PIN, INPUT);
  setDoorLedState(false, true);

  Serial.begin(115200);
  delay(300);
  Serial.println("\n[SISTEM] Smart Door Lock ESP32-CAM (LED Hijau / Solenoid Relay + Sensor + Buzzer + LED Merah)");

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0       = Y2_GPIO_NUM;
  config.pin_d1       = Y3_GPIO_NUM;
  config.pin_d2       = Y4_GPIO_NUM;
  config.pin_d3       = Y5_GPIO_NUM;
  config.pin_d4       = Y6_GPIO_NUM;
  config.pin_d5       = Y7_GPIO_NUM;
  config.pin_d6       = Y8_GPIO_NUM;
  config.pin_d7       = Y9_GPIO_NUM;
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  if (psramFound()) {

    config.frame_size   = FRAMESIZE_VGA;
    config.jpeg_quality = 10;
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST;
  } else {
    config.frame_size   = FRAMESIZE_QVGA;
    config.jpeg_quality = 12;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  if (esp_camera_init(&config) != ESP_OK) {
    Serial.println("[FATAL] Kamera gagal init! Cek kabel pita kamera.");
    while (true) { buzzerCondition5_NoFace(); delay(3000); }
  }
  Serial.printf("[OK] Kamera siap. PSRAM: %s, resolusi: %s\n",
                psramFound() ? "ADA" : "TIDAK ADA", psramFound() ? "VGA 640x480" : "QVGA 320x240");

  if (!ledcAttachChannel(FLASH_LED_PIN, FLASH_PWM_FREQ, FLASH_PWM_RES, FLASH_PWM_CHANNEL)) {
    Serial.println("[WARN] PWM flash gagal, flash tidak akan menyala.");
  }
  flashOff();

  beepBuzzer(100); delay(120); beepBuzzer(100);

  connectToWiFiNetwork();
  printHelpMenu();
  Serial.printf("[SIAP] Posisikan wajah pada jarak %.0f - %.0f cm atau ketik 'c'...\n", MIN_DISTANCE_CM, MAX_DISTANCE_CM);
}

void loop() {
  while (Serial.available() > 0) {
    char ch = Serial.read();
    if (ch == '\r' || ch == '\n' || ch == ' ') continue;

    switch (ch) {
      case 'c': case 'C':
        Serial.println("\n[MANUAL] Capture...");
        captureAndVerifyFace();
        break;
      case 'h': case 'H':
        testAllHardware();
        break;
      case 't': case 'T':
        Serial.printf("\n[TES BUZZER] IO%d 1 detik...\n", BUZZER_PIN);
        beepBuzzer(1000);
        Serial.println("  Tidak bunyi? coba 'm' (ganti aktif/pasif) atau 'i' (balik logika).");
        break;
      case 'z': case 'Z':
        Serial.println("\n[TES POLA BUZZER]");
        Serial.println("  Kondisi 1 (ACCEPT)");          buzzerCondition1_Success();        delay(800);
        Serial.println("  Kondisi 2 (Di luar jadwal)");  buzzerCondition2_OutOfSchedule();  delay(800);
        Serial.println("  Kondisi 3 (Belum terdaftar)"); buzzerCondition3_Unregistered();   delay(800);
        Serial.println("  Kondisi 4 (>1 orang)");        buzzerCondition4_Tailgating();     delay(800);
        Serial.println("  Kondisi 5 (Tanpa wajah)");     buzzerCondition5_NoFace();
        Serial.println("[SELESAI]");
        break;
      case 'm': case 'M':
        useActiveBuzzer = !useActiveBuzzer;
        buzzerWrite(false);
        Serial.printf("\n[INFO] Tipe buzzer: %s\n", useActiveBuzzer ? "AKTIF (DC)" : "PASIF (nada)");
        break;
      case 'i': case 'I':
        BUZZER_ACTIVE_LOW = !BUZZER_ACTIVE_LOW;
        buzzerWrite(false);
        Serial.printf("\n[INFO] Logika buzzer: %s\n", BUZZER_ACTIVE_LOW ? "active-LOW" : "active-HIGH");
        break;
      case 'k': case 'K':
        RELAY_ACTIVE_LOW = !RELAY_ACTIVE_LOW;
        setDoorLedState(false, true);
        Serial.printf("\n[INFO] Logika LED Hijau / Relay: %s\n",
                      RELAY_ACTIVE_LOW ? "LOW-level (Active LOW / Relay Optocoupler)" : "HIGH-level (Active HIGH / LED Biasa)");
        break;
      case 'g': case 'G':
        Serial.println("\n[TES] LED Hijau / Solenoid (ACCEPT) 2 detik...");
        setDoorLedState(true, false); delay(2000); setDoorLedState(false, true);
        Serial.println("[TES] Kembali ke Standby (LED Merah ON, Hijau OFF)");
        break;
      case 'r': case 'R':
        Serial.println("\n[TES] LED MERAH berkedip 2 detik");
        for (int k = 0; k < 4; k++) {
          setDoorLedState(false, false); delay(250);
          setDoorLedState(false, true);  delay(250);
        }
        break;
      case 'd': case 'D':
        printLiveSensorLog = !printLiveSensorLog;
        Serial.printf("\n[INFO] Log jarak live: %s\n", printLiveSensorLog ? "ON" : "OFF");
        break;
      case 's': case 'S':
        enableUltrasonic = !enableUltrasonic;
        Serial.printf("\n[INFO] Deteksi sensor: %s\n", enableUltrasonic ? "ON" : "OFF");
        break;
      case 'b': case 'B':
        bypassSchedule = !bypassSchedule;
        Serial.printf("\n[INFO] Bypass jadwal: %s\n", bypassSchedule ? "ON" : "OFF");
        break;
      case 'f': case 'F':
        useFlashOnCapture = !useFlashOnCapture;
        Serial.printf("\n[INFO] Flash capture: %s\n", useFlashOnCapture ? "ON" : "OFF");
        break;
      case 'w': case 'W':
        connectToWiFiNetwork();
        break;
      case '1':
        roomId = "GSG210";
        Serial.println("\n[INFO] Ruang: GSG210");
        break;
      case '2':
        roomId = "GSG211";
        Serial.println("\n[INFO] Ruang: GSG211");
        break;
      default:
        printHelpMenu();
        break;
    }
  }

  if (enableUltrasonic) {
    float distCm = readUltrasonicDistanceCm();

    if (printLiveSensorLog && (millis() - lastSensorLogMs >= 1000)) {
      lastSensorLogMs = millis();
      if (distCm >= 999.0f) {
        Serial.println("[SENSOR] Tidak ada pantulan");
      } else if (distCm >= MIN_DISTANCE_CM && distCm <= MAX_DISTANCE_CM) {
        Serial.printf("[SENSOR] %.1f cm -> [ZONA PAS %.0f-%.0f cm]\n", distCm, MIN_DISTANCE_CM, MAX_DISTANCE_CM);
      } else {
        Serial.printf("[SENSOR] %.1f cm (target: %.0f - %.0f cm)\n", distCm, MIN_DISTANCE_CM, MAX_DISTANCE_CM);
      }
    }

    if (distCm >= MIN_DISTANCE_CM && distCm <= MAX_DISTANCE_CM) {
      if (runCountdownBeforeCapture()) {
        captureAndVerifyFace();
        delay(2000);
      }
    }
  }

  delay(60);
}