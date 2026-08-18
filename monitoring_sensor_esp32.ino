/*
  ============================================================
  MONITORING SENSOR AIR (pH, Turbidity, TDS, Suhu) - ESP32
  ============================================================
  Sketch ini membaca 4 sensor:
    - pH meter        (analog)
    - Turbidity       (analog, kekeruhan)
    - TDS meter       (analog)
    - Suhu DS18B20    (digital, OneWire)

  Data dikirim berkala ke REST API dalam format JSON.

  PENTING: Sketch ini membaca nilai kalibrasi dari NVS (Preferences)
  hasil sketch kalibrasi masing-masing sensor:
    - kalibrasi_pH.ino
    - kalibrasi_TDS.ino
    - kalibrasi_turbidity.ino
    - kalibrasi_suhu.ino
  Jalankan sketch kalibrasi tersebut MINIMAL SEKALI sebelum
  menjalankan sketch ini (nilai kalibrasi tersimpan permanen
  di flash ESP32, tidak hilang walau ganti sketch).

  Library yang dibutuhkan (install via Library Manager Arduino IDE):
    - ArduinoJson       (by Benoit Blanchon)
    - OneWire           (by Paul Stoffregen)
    - DallasTemperature (by Miles Burton)
  (WiFi.h, HTTPClient.h, Preferences.h sudah bawaan ESP32 core)
  ============================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <time.h>

// ------------------- KONFIGURASI WIFI -------------------
const char* WIFI_SSID     = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";

// ------------------- KONFIGURASI API -------------------
const char* API_URL   = "https://api.contohserver.com/v1/sensor-data"; // ganti dengan endpoint API Anda
const char* API_KEY    = "";  // isi jika API butuh Bearer token, kosongkan "" jika tidak perlu
const char* DEVICE_ID  = "esp32-water-monitor-01";

const unsigned long SEND_INTERVAL = 10000; // interval kirim data (ms) -> 10 detik

// ------------------- KONFIGURASI PIN -------------------
#define PIN_PH           34  // ADC1, analog pH sensor
#define PIN_TURBIDITY    35  // ADC1, analog turbidity sensor
#define PIN_TDS          32  // ADC1, analog TDS sensor
#define PIN_ONEWIRE_TEMP 4   // digital, DS18B20 (pasang resistor pull-up 4.7k ke 3.3V)

OneWire oneWire(PIN_ONEWIRE_TEMP);
DallasTemperature tempSensor(&oneWire);
Preferences prefs;

// ------------------- NILAI KALIBRASI (default/fallback) -------------------
// Akan ditimpa otomatis oleh hasil kalibrasi tersimpan di NVS saat setup().
float ph_v4   = 3.00;   // tegangan (V) saat probe di buffer pH 4.01
float ph_v7   = 2.50;   // tegangan (V) saat probe di buffer pH 6.86
const float PH_REF_1 = 4.01;
const float PH_REF_2 = 6.86;

float tds_k = 1.00;     // faktor koreksi kalibrasi TDS

float turb_v_clear = 3.30;  // tegangan (V) di air jernih / 0 NTU
float turb_v_ref   = 2.50;  // tegangan (V) di larutan standar NTU
float turb_ntu_ref = 100.0; // nilai NTU larutan standar tsb

float temp_offset = 0.0;    // offset kalibrasi suhu (°C)

unsigned long lastSend = 0;

// ================= BACA TEGANGAN RERATA =================
float readVoltage(int pin, int samples = 30) {
  uint32_t sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogReadMilliVolts(pin); // sudah dikalibrasi pabrik ESP32
    delay(2);
  }
  return (sum / (float)samples) / 1000.0; // volt
}

// ================= BACA SUHU (DS18B20) =================
float readSuhu() {
  tempSensor.requestTemperatures();
  float t = tempSensor.getTempCByIndex(0);
  if (t == DEVICE_DISCONNECTED_C) {
    Serial.println("Peringatan: sensor suhu DS18B20 tidak terbaca!");
    return NAN;
  }
  return t + temp_offset;
}

// ================= BACA pH =================
float readPH() {
  float v = readVoltage(PIN_PH);
  float slope = (PH_REF_2 - PH_REF_1) / (ph_v7 - ph_v4);
  return PH_REF_1 + slope * (v - ph_v4);
}

// ================= BACA TDS =================
float readTDS(float suhuAir) {
  float v = readVoltage(PIN_TDS);
  if (isnan(suhuAir)) suhuAir = 25.0; // fallback jika sensor suhu error

  float compensationCoefficient = 1.0 + 0.02 * (suhuAir - 25.0);
  float compensationVoltage = v / compensationCoefficient;

  float tds = (133.42 * pow(compensationVoltage, 3)
             - 255.86 * pow(compensationVoltage, 2)
             + 857.39 * compensationVoltage) * 0.5;

  return tds * tds_k; // ppm
}

// ================= BACA TURBIDITY =================
float readTurbidity() {
  float v = readVoltage(PIN_TURBIDITY);
  float ntu = (v - turb_v_clear) * (turb_ntu_ref - 0.0) / (turb_v_ref - turb_v_clear);
  if (ntu < 0) ntu = 0;
  return ntu;
}

// ================= TIMESTAMP ISO8601 (UTC) =================
String getTimestamp() {
  time_t now;
  time(&now);
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);
  char buf[30];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buf);
}

// ================= LOAD KALIBRASI DARI NVS =================
void loadKalibrasi() {
  prefs.begin("calib", true); // read-only

  ph_v4        = prefs.getFloat("ph_v4", ph_v4);
  ph_v7        = prefs.getFloat("ph_v7", ph_v7);
  tds_k        = prefs.getFloat("tds_k", tds_k);
  turb_v_clear = prefs.getFloat("turb_vc", turb_v_clear);
  turb_v_ref   = prefs.getFloat("turb_vr", turb_v_ref);
  turb_ntu_ref = prefs.getFloat("turb_nr", turb_ntu_ref);
  temp_offset  = prefs.getFloat("temp_off", temp_offset);

  prefs.end();

  Serial.println("=== Nilai kalibrasi yang dipakai ===");
  Serial.printf("pH   : v4=%.3f V, v7=%.3f V\n", ph_v4, ph_v7);
  Serial.printf("TDS  : faktor k=%.3f\n", tds_k);
  Serial.printf("Turb : v_clear=%.3f V, v_ref=%.3f V @ %.1f NTU\n", turb_v_clear, turb_v_ref, turb_ntu_ref);
  Serial.printf("Suhu : offset=%.2f C\n", temp_offset);
}

// ================= KIRIM DATA KE API =================
void kirimData(float ph, float turb, float tds, float suhu) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi tidak terhubung, data tidak dikirim.");
    return;
  }

  HTTPClient http;
  http.begin(API_URL);
  http.addHeader("Content-Type", "application/json");
  if (strlen(API_KEY) > 0) {
    http.addHeader("Authorization", String("Bearer ") + API_KEY);
  }

  StaticJsonDocument<256> doc;
  doc["device_id"] = DEVICE_ID;
  doc["timestamp"] = getTimestamp();

  if (isnan(ph))   doc["ph"] = nullptr;            else doc["ph"] = round(ph * 100) / 100.0;
  if (isnan(turb)) doc["turbidity_ntu"] = nullptr; else doc["turbidity_ntu"] = round(turb * 100) / 100.0;
  if (isnan(tds))  doc["tds_ppm"] = nullptr;       else doc["tds_ppm"] = round(tds * 100) / 100.0;
  if (isnan(suhu)) doc["suhu_celcius"] = nullptr;  else doc["suhu_celcius"] = round(suhu * 100) / 100.0;

  String payload;
  serializeJson(doc, payload);

  Serial.println("Mengirim payload: " + payload);
  int httpCode = http.POST(payload);

  if (httpCode > 0) {
    Serial.printf("Response HTTP: %d\n", httpCode);
    Serial.println(http.getString());
  } else {
    Serial.printf("Gagal kirim, error: %s\n", http.errorToString(httpCode).c_str());
  }

  http.end();
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(1000);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  tempSensor.begin();

  loadKalibrasi();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Menghubungkan ke WiFi");
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 40) {
    delay(500);
    Serial.print(".");
    tries++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Terhubung, IP: ");
    Serial.println(WiFi.localIP());
    configTime(0, 0, "pool.ntp.org", "time.nist.gov"); // sinkronisasi waktu UTC untuk timestamp
  } else {
    Serial.println("Gagal terhubung ke WiFi, akan dicoba lagi di loop().");
  }
}

// ================= LOOP =================
void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
  }

  if (millis() - lastSend >= SEND_INTERVAL) {
    lastSend = millis();

    float suhu = readSuhu();
    float ph   = readPH();
    float tds  = readTDS(suhu);
    float turb = readTurbidity();

    Serial.println("---- Hasil Pembacaan Sensor ----");
    Serial.printf("pH        : %.2f\n", ph);
    Serial.printf("Turbidity : %.2f NTU\n", turb);
    Serial.printf("TDS       : %.2f ppm\n", tds);
    Serial.printf("Suhu      : %.2f C\n", suhu);

    kirimData(ph, turb, tds, suhu);
  }
}
