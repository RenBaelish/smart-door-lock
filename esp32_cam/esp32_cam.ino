

#include "config.h"
#include "esp_camera.h"
#include <WiFi.h>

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

unsigned long lastCaptureTime = 0;

bool isCooldown = false;

bool initCamera();
float readUltrasonicDistance();
bool sendImageToRaspberryPi(camera_fb_t* fb);
void handleAccept();
void handleDeny();
void handleError();
void ledBlink(int pin, int times, int onMs, int offMs);
void allLedsOff();
void reconnectWiFi();

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n");
  Serial.println("==============================================");
  Serial.println("  Smart Door Lock — ESP32-CAM");
  Serial.println("==============================================");

  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(RED_LED_PIN,   OUTPUT);
  pinMode(BUZZER_PIN,    OUTPUT);
  allLedsOff();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  Serial.println("[INFO] Inisialisasi kamera...");
  if (!initCamera()) {
    Serial.println("[ERROR] Gagal inisialisasi kamera! Restart...");

    ledBlink(RED_LED_PIN, 5, 200, 200);
    ESP.restart();
  }
  Serial.println("[INFO] Kamera OK");

  Serial.print("[INFO] Menghubungkan ke WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - wifiStart > WIFI_TIMEOUT_MS) {
      Serial.println("\n[ERROR] WiFi timeout! Restart...");
      ledBlink(RED_LED_PIN, 10, 100, 100);
      ESP.restart();
    }
    delay(500);
    Serial.print(".");
  }

  Serial.println("\n[INFO] WiFi berhasil terhubung!");
  Serial.print("[INFO] IP ESP32-CAM: ");
  Serial.println(WiFi.localIP());
  Serial.print("[INFO] Target server: http://");
  Serial.print(PI_SERVER_IP);
  Serial.print(":");
  Serial.println(PI_SERVER_PORT);

  ledBlink(GREEN_LED_PIN, 2, 200, 200);

  Serial.println("[INFO] Sistem siap. Menunggu objek...");
  Serial.println("==============================================");
}

void loop() {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WARN] WiFi terputus. Mencoba reconnect...");
    reconnectWiFi();
  }

  if (isCooldown && (millis() - lastCaptureTime >= COOLDOWN_MS)) {
    isCooldown = false;
    Serial.println("[INFO] Cooldown selesai. Siap mendeteksi.");
  }

  float distance = readUltrasonicDistance();

  if (distance > 0 && distance < DETECT_THRESHOLD_CM) {

    Serial.print("[INFO] Objek terdeteksi! Jarak: ");
    Serial.print(distance);
    Serial.println(" cm");

    if (!isCooldown) {

      Serial.println("[INFO] Mengambil foto...");

      camera_fb_t* fb = esp_camera_fb_get();
      if (!fb) {
        Serial.println("[ERROR] Gagal capture frame!");
        handleError();
        delay(2000);
        return;
      }

      Serial.print("[INFO] Foto berhasil. Ukuran: ");
      Serial.print(fb->len);
      Serial.println(" bytes");

      Serial.println("[INFO] Mengirim ke Raspberry Pi...");
      bool success = sendImageToRaspberryPi(fb);

      esp_camera_fb_return(fb);

      if (!success) {
        Serial.println("[ERROR] Gagal kirim ke Raspberry Pi");
        handleError();
      }

      lastCaptureTime = millis();
      isCooldown      = true;
      Serial.print("[INFO] Cooldown aktif (");
      Serial.print(COOLDOWN_MS / 1000);
      Serial.println(" detik)");

    } else {

      Serial.println("[INFO] Objek terdeteksi tapi masih cooldown...");
    }
  } else {

  }

  delay(SENSOR_READ_INTERVAL_MS);
}

bool initCamera() {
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

  config.frame_size   = CAPTURE_FRAMESIZE;
  config.jpeg_quality = CAPTURE_JPEG_QUALITY;

  if (psramFound()) {
    config.fb_count = 2;
    config.grab_mode = CAMERA_GRAB_LATEST;
  } else {
    config.fb_count = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[ERROR] esp_camera_init gagal: 0x%x\n", err);
    return false;
  }

  sensor_t* s = esp_camera_sensor_get();
  if (s != NULL) {
    s->set_brightness(s, 0);
    s->set_contrast(s, 0);
    s->set_saturation(s, 0);
    s->set_whitebal(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_gain_ctrl(s, 1);
    s->set_hmirror(s, 0);
    s->set_vflip(s, 0);
  }

  return true;
}

float readUltrasonicDistance() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0) {

    return SENSOR_NO_ECHO_DISTANCE;
  }

  float distance = duration * 0.017f;
  return distance;
}

bool sendImageToRaspberryPi(camera_fb_t* fb) {
  WiFiClient client;

  Serial.print("[INFO] Menghubungkan ke ");
  Serial.print(PI_SERVER_IP);
  Serial.print(":");
  Serial.println(PI_SERVER_PORT);

  if (!client.connect(PI_SERVER_IP, PI_SERVER_PORT)) {
    Serial.println("[ERROR] Gagal connect ke Raspberry Pi!");
    Serial.println("[ERROR] Pastikan RPi menyala dan server berjalan (python app/server.py)");
    client.stop();
    return false;
  }

  String boundary = "ESP32SmartDoor";
  String head = "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"image\"; filename=\"capture.jpg\"\r\n"
                "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";

  int totalContentLen = head.length() + fb->len + tail.length();

  client.println("POST " + String(RECOGNIZE_ENDPOINT) + " HTTP/1.1");
  client.println("Host: " + String(PI_SERVER_IP));
  client.println("Content-Type: multipart/form-data; boundary=" + boundary);
  client.println("Content-Length: " + String(totalContentLen));
  client.println("Connection: close");
  client.println();

  client.print(head);
  client.write(fb->buf, fb->len);
  client.print(tail);

  Serial.println("[INFO] Image terkirim, menunggu response...");

  unsigned long waitStart = millis();
  while (client.available() == 0) {
    if (millis() - waitStart > HTTP_TIMEOUT_MS) {
      Serial.println("[ERROR] HTTP timeout! Raspberry Pi tidak respond.");
      client.stop();
      return false;
    }
    delay(10);
  }

  String responseBody = "";
  bool headersDone   = false;
  String headerBuf   = "";

  while (client.available()) {
    String line = client.readStringUntil('\n');

    if (!headersDone) {
      headerBuf += line;

      if (line == "\r" || line.length() <= 1) {
        headersDone = true;
      }
    } else {

      responseBody += line;
    }
  }
  client.stop();

  responseBody.trim();
  Serial.print("[INFO] Response Raspberry Pi: ");
  Serial.println(responseBody);

  if (responseBody.indexOf("\"ACCEPT\"") >= 0) {

    String name = "";
    int nameStart = responseBody.indexOf("\"name\": \"");
    if (nameStart >= 0) {
      nameStart += 9;
      int nameEnd = responseBody.indexOf("\"", nameStart);
      if (nameEnd > nameStart) {
        name = responseBody.substring(nameStart, nameEnd);
      }
    }
    Serial.print("[INFO] ACCEPT — Selamat datang, ");
    Serial.println(name.length() > 0 ? name : "pengguna terdaftar");
    handleAccept();

  } else if (responseBody.indexOf("\"DENY\"") >= 0) {

    Serial.println("[INFO] DENY — Wajah tidak dikenali. Akses ditolak.");
    handleDeny();

  } else if (responseBody.indexOf("\"ERROR\"") >= 0) {

    Serial.println("[WARN] ERROR — Raspberry Pi melaporkan error.");
    handleError();

  } else {

    Serial.println("[WARN] Response tidak dikenali atau format tidak sesuai");
    Serial.println("[DEBUG] Raw response: " + responseBody);
    handleError();
  }

  return true;
}

void handleAccept() {
  allLedsOff();

  digitalWrite(GREEN_LED_PIN, HIGH);
  Serial.println("[AKSI] LED Hijau ON — Pintu terbuka (simulasi)");

  delay(ACCESS_RESULT_DURATION);

  digitalWrite(GREEN_LED_PIN, LOW);
  Serial.println("[AKSI] LED Hijau OFF");
}

void handleDeny() {
  allLedsOff();

  digitalWrite(RED_LED_PIN, HIGH);
  digitalWrite(BUZZER_PIN,  HIGH);
  Serial.println("[AKSI] LED Merah + Buzzer ON — Akses ditolak");

  delay(ACCESS_RESULT_DURATION);

  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(BUZZER_PIN,  LOW);
  Serial.println("[AKSI] LED Merah + Buzzer OFF");
}

void handleError() {
  allLedsOff();
  Serial.println("[AKSI] Error — LED Merah blink 3x");

  ledBlink(RED_LED_PIN, 3, 150, 150);
}

void allLedsOff() {
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(RED_LED_PIN,   LOW);
  digitalWrite(BUZZER_PIN,    LOW);
}

void ledBlink(int pin, int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(pin, HIGH);
    delay(onMs);
    digitalWrite(pin, LOW);
    if (i < times - 1) delay(offMs);
  }
}

void reconnectWiFi() {
  allLedsOff();
  WiFi.disconnect();
  delay(1000);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  int attempt = 0;
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_TIMEOUT_MS) {
      Serial.println("[ERROR] Reconnect WiFi gagal! Restart...");
      ESP.restart();
    }

    digitalWrite(RED_LED_PIN, HIGH);
    delay(300);
    digitalWrite(RED_LED_PIN, LOW);
    delay(300);
    attempt++;
    if (attempt % 10 == 0) {
      Serial.println("[INFO] Mencoba reconnect WiFi...");
    }
  }

  Serial.println("[INFO] WiFi reconnect berhasil!");
  Serial.print("[INFO] IP: ");
  Serial.println(WiFi.localIP());
  allLedsOff();
}
