#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <SparkFunLSM6DSO.h>

// ==========================
//  WiFi Credentials
// ==========================
const char* WIFI_SSID = "XXXXXXX";
const char* WIFI_PASS = "XXXXXXX";

// ==========================
//  EC2 Server Info
// ==========================
const char* EC2_SERVER = "http://98.92.40.237:5000/data";


// ----------- Pins --------------
#define LDR_PIN       34
#define TRIG_PIN      18
#define ECHO_PIN      19
#define BUZZER_PIN    27

// ----------- IMU --------------
LSM6DSO imu;

// ----------- Baseline (calibrated at startup) --------------
float baselinePitch = 0;

// ----------- Ergonomic Thresholds --------------
const int LIGHT_TOO_DARK = 600;  // ADC value > 600 = dim room
const int DIST_MIN = 50;         // cm
const int DIST_MAX = 80;         // cm
const int PITCH_TOLERANCE = 15;  // degrees

// ----------------- Ultrasonic Distance -----------------
long getDistanceCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  return duration * 0.034 / 2;  // convert to cm
}

// ==========================
//  WiFi Connect
// ==========================
void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(400);
  }
  
  Serial.println("\n✔ WiFi connected!");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}


// ==========================
//  Send data to EC2 via HTTP POST
// ==========================
void sendToEC2(float pitch, long dist, int light, bool alert) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost! Reconnecting...");
    connectWiFi();
    return;
  }

  HTTPClient http;
  http.begin(EC2_SERVER);
  http.addHeader("Content-Type", "application/json");

  char payload[256];
  sprintf(payload,
    "{\"pitch\": %.2f, \"dist\": %ld, \"light\": %d, \"alert\": %d}",
    pitch, dist, light, alert
  );

  Serial.print("POST → EC2: ");
  Serial.println(payload);

  int httpCode = http.POST(payload);

  Serial.print("EC2 Response Code: ");
  Serial.println(httpCode);

  if (httpCode > 0) {
    Serial.println("Response:");
    Serial.println(http.getString());
  } else {
    Serial.print("POST Failed: ");
    Serial.println(httpCode);
  }

  http.end();
}


void setup() {
  Serial.begin(115200);
  delay(500);

  // IMU setup
  Wire.begin(21, 22);
  if (!imu.begin()) {
    Serial.println("IMU not found!");
    while (1);
  }
  imu.initialize(BASIC_SETTINGS);

  // Ultrasonic
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // LDR
  pinMode(LDR_PIN, INPUT);

  // Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Serial.println("\n=== Calibrating Pitch ===");
  Serial.println("Sit upright for 2 seconds...");

  // ---- Calibrate Pitch ----
  float sumPitch = 0;
  for (int i = 0; i < 100; i++) {
    float ax = imu.readFloatAccelX();
    float ay = imu.readFloatAccelY();
    float az = imu.readFloatAccelZ();

    float pitch = atan2(az, sqrt(ax*ax + ay*ay)) * 180.0/PI;

    sumPitch += pitch;
    delay(10);
  }

  baselinePitch = sumPitch / 100.0;

  Serial.print("Baseline Pitch: ");
  Serial.println(baselinePitch);
}

unsigned long lastBeep = 0;

void loop() {
  // ---- IMU ----
  float ax = imu.readFloatAccelX();
  float ay = imu.readFloatAccelY();
  float az = imu.readFloatAccelZ();
  float pitch = atan2(az, sqrt(ax*ax + ay*ay)) * 180.0/PI;

  // ---- Distance ----
  long dist = getDistanceCM();

  // ---- Light ----
  int light = analogRead(LDR_PIN);

  // ---- Alert conditions ----
  bool badDistance = (dist < DIST_MIN || dist > DIST_MAX);
  bool badPitch = (abs(pitch - baselinePitch) > PITCH_TOLERANCE);
  bool badLight = (light > LIGHT_TOO_DARK);

  bool alert = badDistance || badPitch || badLight;

  // ---- Buzzer every 1 second ----
  if (alert) {
    if (millis() - lastBeep >= 1000) {
      digitalWrite(BUZZER_PIN, HIGH);
      delay(200);
      digitalWrite(BUZZER_PIN, LOW);
      lastBeep = millis();
    }
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }

  // ---- Debug Output ----
  Serial.printf("Pitch: %.2f | Dist: %ld cm | Light: %d | ",
                 pitch, dist, light);

  if (badPitch)    Serial.print("[Bad Pitch] ");
  if (badDistance) Serial.print("[Bad Dist] ");
  if (badLight)    Serial.print("[Bad Light] ");
  if (!alert)      Serial.print("[OK]");

  sendToEC2(pitch, dist, light, alert);
  Serial.println();

  delay(100);
}