

#ifndef CONFIG_H
#define CONFIG_H

#define WIFI_SSID         "NamaWiFiMikroTik"

#define WIFI_PASSWORD     "PasswordWiFi"

#define PI_SERVER_IP      "192.168.10.10"

#define PI_SERVER_PORT    5000

#define RECOGNIZE_ENDPOINT "/recognize"

#define TRIG_PIN          14
#define ECHO_PIN          13

#define GREEN_LED_PIN     2
#define RED_LED_PIN       15

#define BUZZER_PIN        12

#define DETECT_THRESHOLD_CM   50

#define SENSOR_NO_ECHO_DISTANCE  400.0

const unsigned long ACCESS_RESULT_DURATION = 3000;

const unsigned long COOLDOWN_MS = 8000;

const unsigned long HTTP_TIMEOUT_MS = 10000;

const unsigned long SENSOR_READ_INTERVAL_MS = 300;

const unsigned long WIFI_TIMEOUT_MS = 30000;

#define CAPTURE_FRAMESIZE   FRAMESIZE_VGA

#define CAPTURE_JPEG_QUALITY  10

#endif
