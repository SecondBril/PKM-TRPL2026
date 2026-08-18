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
    - LiquidCrystal I2C (by Frank de Brabander) -> untuk LCD 20x4 realtime
  (WiFi.h, HTTPClient.h, Preferences.h, Wire.h sudah bawaan ESP32 core)

  WIRING LCD 20x4 I2C (default ESP32):
    SDA -> GPIO21   SCL -> GPIO22   VCC -> 5V   GND -> GND
  ============================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <time.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h> // install via Library Manager: "LiquidCrystal I2C" by Frank de Brabander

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

// ------------------- KONFIGURASI LCD 20x4 (I2C) -------------------
// Wiring default ESP32: SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V, GND -> GND
#define LCD_ADDR 0x27   // alamat I2C modul LCD. Jika layar blank, coba 0x3F (cek pakai I2C scanner)
#define LCD_COLS 20
#define LCD_ROWS 4
const unsigned long LCD_INTERVAL = 2000; // interval baca sensor & refresh LCD (ms) -> tampilan realtime

OneWire oneWire(PIN_ONEWIRE_TEMP);
DallasTemperature tempSensor(&oneWire);
Preferences prefs;
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);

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
unsigned long lastLCDUpdate = 0;

// Nilai pembacaan sensor terakhir (di-update tiap LCD_INTERVAL, dipakai juga saat kirim data)
float phTerakhir   = NAN;
float turbTerakhir = NAN;
float tdsTerakhir  = NAN;
float suhuTerakhir = NAN;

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

// ================= TAMPILKAN DATA REALTIME KE LCD 20x4 =================
void tampilkanLCD(float ph, float turb, float tds, float suhu) {
  lcd.setCursor(0, 0);
  lcd.print("pH  : ");
  if (isnan(ph)) lcd.print("--    "); else { lcd.print(ph, 2); lcd.print("     "); }

  lcd.setCursor(0, 1);
  lcd.print("Turb: ");
  if (isnan(turb)) lcd.print("--        "); else { lcd.print(turb, 1); lcd.print(" NTU      "); }

  lcd.setCursor(0, 2);
  lcd.print("TDS : ");
  if (isnan(tds)) lcd.print("--        "); else { lcd.print(tds, 1); lcd.print(" ppm      "); }

  lcd.setCursor(0, 3);
  lcd.print("Suhu: ");
  if (isnan(suhu)) lcd.print("--       "); else { lcd.print(suhu, 1); lcd.write(byte(223)); lcd.print("C      "); }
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

  Wire.begin(); // default ESP32: SDA=21, SCL=22. Ganti jadi Wire.begin(SDA_PIN, SCL_PIN) jika pin lain
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Monitoring Air");
  lcd.setCursor(0, 1);
  lcd.print("Menghubungkan WiFi");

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

  lcd.clear(); // bersihkan pesan "Menghubungkan WiFi" sebelum tampil data sensor
}

// ================= LOOP =================
void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
  }

  // -------- Baca sensor & tampilkan realtime di LCD --------
  if (millis() - lastLCDUpdate >= LCD_INTERVAL) {
    lastLCDUpdate = millis();

    suhuTerakhir = readSuhu();
    phTerakhir   = readPH();
    tdsTerakhir  = readTDS(suhuTerakhir);
    turbTerakhir = readTurbidity();

    Serial.println("---- Hasil Pembacaan Sensor ----");
    Serial.printf("pH        : %.2f\n", phTerakhir);
    Serial.printf("Turbidity : %.2f NTU\n", turbTerakhir);
    Serial.printf("TDS       : %.2f ppm\n", tdsTerakhir);
    Serial.printf("Suhu      : %.2f C\n", suhuTerakhir);

    tampilkanLCD(phTerakhir, turbTerakhir, tdsTerakhir, suhuTerakhir);
  }

  // -------- Kirim data ke API berkala (pakai nilai terakhir hasil baca) --------
  if (millis() - lastSend >= SEND_INTERVAL) {
    lastSend = millis();
    kirimData(phTerakhir, turbTerakhir, tdsTerakhir, suhuTerakhir);
  }
}
