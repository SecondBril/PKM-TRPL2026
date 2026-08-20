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

  TAMBAHAN DI VERSI INI:
    - LCD menampilkan status koneksi WiFi (berhasil / gagal), lengkap
      dengan indikator kecil "WiFi:OK" / "WiFi:X" di pojok kanan atas
      yang selalu update selama alat berjalan (bukan cuma sekali di awal).
    - Serial Monitor menampilkan rincian koneksi ke API tiap kali kirim
      data: URL tujuan, ukuran payload, waktu tempuh request (ms),
      kode HTTP beserta artinya, dan isi response dari server.

  PENTING soal kalibrasi:
    - Sketch ini TIDAK butuh sketch kalibrasi terpisah sama sekali.
      pH, TDS, Turbidity, dan Suhu semuanya pakai nilai/rumus tetap yang
      sudah ditulis langsung di kode ini (lihat bagian KONFIGURASI
      KALIBRASI di bawah). Tinggal upload dan jalankan.
    - Kalau nanti hasil pembacaan sensor dirasa kurang akurat, tinggal
      ubah angka-angka di bagian KONFIGURASI KALIBRASI (ph_calibration_value,
      tds_k, turb_v_clear/turb_v_ref/turb_ntu_ref, temp_offset) lalu upload
      ulang. Tidak ada lagi penyimpanan ke NVS/Preferences.
    - Kalibrasi pH: trimpot di papan sensor disetel sampai tegangan output
      terbaca ~2.50V saat probe dicelup di buffer pH 7.00, lalu hasil
      tegangan itu dikonversi ke pH pakai rumus tetap di kode ini.

  Library yang dibutuhkan (install via Library Manager Arduino IDE):
    - ArduinoJson       (by Benoit Blanchon)
    - OneWire           (by Paul Stoffregen)
    - DallasTemperature (by Miles Burton)
    - LiquidCrystal I2C (by Frank de Brabander) -> untuk LCD 20x4 realtime
  (WiFi.h, HTTPClient.h, Wire.h sudah bawaan ESP32 core)

  WIRING LCD 20x4 I2C (default ESP32):
    SDA -> GPIO21   SCL -> GPIO22   VCC -> 5V   GND -> GND
  ============================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <time.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h> // install via Library Manager: "LiquidCrystal I2C" by Frank de Brabander

// ------------------- KONFIGURASI WIFI -------------------
const char* WIFI_SSID     = "www";
const char* WIFI_PASSWORD = "lahNgaturr";

// ------------------- KONFIGURASI API -------------------
const char* API_URL   = "http://10.65.175.41:5000/api/readings"; // ganti dengan endpoint API Anda
const char* API_KEY    = "";  // isi jika API butuh Bearer token, kosongkan "" jika tidak perlu
// Token perangkat (harus SAMA PERSIS dengan env.DEVICE_API_SECRET di server).
// Dikirim lewat header "x-device-token" karena middleware verifyDeviceToken()
// di backend membaca dari header itu, BUKAN dari Authorization Bearer.
const char* DEVICE_TOKEN = "abdulGanteng";
const char* DEVICE_ID  = "WATER-001";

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
const unsigned long LCD_INTERVAL = 2000;   // interval baca sensor & refresh LCD (ms) -> tampilan realtime
const unsigned long WIFI_CHECK_INTERVAL = 3000; // interval cek & update status WiFi di LCD (ms)

OneWire oneWire(PIN_ONEWIRE_TEMP);
DallasTemperature tempSensor(&oneWire);
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);

// ================= KONFIGURASI KALIBRASI (semua nilai tetap, tanpa NVS) =================
// Tidak perlu sketch kalibrasi terpisah. Kalau hasil pembacaan kurang akurat,
// tinggal ubah angka-angka di bawah ini lalu upload ulang.

// --- pH ---
// Cara kalibrasi: celupkan probe ke buffer pH 7.00, putar trimpot di papan
// sensor sampai tegangan di pin PIN_PH terbaca ~2.50V, lalu rumus di bawah
// ini yang mengonversi tegangan -> pH:
//   pH = PH_SLOPE * V + ph_calibration_value
// 21.34 = nilai default umum dari datasheet/tutorial sensor,
// 1.5   = kompensasi tambahan hasil pengujian manual probe ini.
// Kalau pembacaan pH masih meleset, geser nilai 1.5 ini (naik/turun)
// sampai pembacaan pas dengan buffer pH 7.00 yang Anda pakai.
float ph_calibration_value = 21.34 + 0.9;   // = 22.84
const float PH_SLOPE = -5.70;

// --- TDS --- (nilai default pabrikan, dipakai apa adanya)
float tds_k = 1.00;     // faktor koreksi TDS, 1.00 = tanpa koreksi

// --- Turbidity --- (nilai default pabrikan, dipakai apa adanya)
float turb_v_clear = 3.30;  // tegangan (V) perkiraan di air jernih / 0 NTU
float turb_v_ref   = 2.50;  // tegangan (V) perkiraan di larutan standar NTU
float turb_ntu_ref = 100.0; // nilai NTU larutan standar tsb

// --- Suhu --- (nilai default, dipakai apa adanya)
float temp_offset = 0.0;    // offset suhu (°C), 0.0 = tanpa koreksi

unsigned long lastSend = 0;
unsigned long lastLCDUpdate = 0;
unsigned long lastWifiCheck = 0;

// Nilai pembacaan sensor terakhir (di-update tiap LCD_INTERVAL, dipakai juga saat kirim data)
float phTerakhir   = NAN;
float turbTerakhir = NAN;
float tdsTerakhir  = NAN;
float suhuTerakhir = NAN;

bool statusWifiTerakhir = false; // dipakai supaya tidak spam Serial tiap status WiFi sama terus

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
  float v = readVoltage(PIN_PH); // tegangan langsung dari ADC ESP32 (0-3.3V), TANPA dibagi 6
  return PH_SLOPE * v + ph_calibration_value;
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
  if (isnan(ph)) lcd.print("--   "); else { lcd.print(ph, 2); lcd.print("   "); }
  // kolom 17-19 baris 0 dipakai khusus indikator WiFi, lihat tampilkanStatusWifiLCD()

  lcd.setCursor(0, 1);
  lcd.print("Turb: ");
  if (isnan(turb)) lcd.print("--        "); else { lcd.print(turb, 1); lcd.print(" NTU      "); }

  lcd.setCursor(0, 2);
  lcd.print("TDS : ");
  if (isnan(tds)) lcd.print("--        "); else { lcd.print(tds, 1); lcd.print(" ppm      "); }

  lcd.setCursor(0, 3);
  lcd.print("Suhu: ");
  if (isnan(suhu)) lcd.print("--       "); else { lcd.print(suhu, 1); lcd.write(byte(223)); lcd.print("C      "); }

  // indikator WiFi ditulis paling akhir supaya tidak ketiban tulisan baris 0 lainnya
  tampilkanStatusWifiLCD(WiFi.status() == WL_CONNECTED);
}

// ================= INDIKATOR STATUS WIFI DI POJOK KANAN ATAS LCD =================
// Selalu tampil di baris 0, kolom 17-19, formatnya "OK " atau "X! "
void tampilkanStatusWifiLCD(bool terhubung) {
  lcd.setCursor(17, 0);
  if (terhubung) {
    lcd.print("OK ");
  } else {
    lcd.print("X! ");
  }
}

// ================= TAMPILAN AWAL: HASIL KONEKSI WIFI SAAT BOOT =================
void tampilkanHasilWifiBoot(bool berhasil) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Status WiFi:");
  lcd.setCursor(0, 1);
  if (berhasil) {
    lcd.print("BERHASIL terhubung");
    lcd.setCursor(0, 2);
    lcd.print(WiFi.localIP().toString());
  } else {
    lcd.print("GAGAL terhubung");
    lcd.setCursor(0, 2);
    lcd.print("Cek SSID/Password");
  }
  delay(2000); // kasih waktu supaya sempat dibaca sebelum pindah ke tampilan sensor
  lcd.clear();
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

// ================= TAMPILKAN NILAI KALIBRASI YANG DIPAKAI (semua tetap, tanpa NVS) =================
void tampilkanInfoKalibrasi() {
  Serial.println("=== Nilai kalibrasi yang dipakai (tetap di kode, tanpa NVS) ===");
  Serial.printf("pH   : slope=%.2f, calibration_value=%.2f\n", PH_SLOPE, ph_calibration_value);
  Serial.printf("TDS  : faktor k=%.3f\n", tds_k);
  Serial.printf("Turb : v_clear=%.3f V, v_ref=%.3f V @ %.1f NTU\n", turb_v_clear, turb_v_ref, turb_ntu_ref);
  Serial.printf("Suhu : offset=%.2f C\n", temp_offset);
}

// ================= ARTI KODE HTTP (untuk log Serial yang lebih jelas) =================
String artiKodeHTTP(int code) {
  switch (code) {
    case 200: return "OK - data diterima server";
    case 201: return "Created - data berhasil disimpan";
    case 204: return "No Content - diterima, tanpa isi response";
    case 400: return "Bad Request - format data ditolak server";
    case 401: return "Unauthorized - x-device-token salah/tidak cocok dengan server";
    case 403: return "Forbidden - akses ditolak";
    case 404: return "Not Found - cek lagi API_URL";
    case 408: return "Request Timeout";
    case 500: return "Internal Server Error - masalah di sisi server";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    default:  return (code < 0) ? "Gagal terhubung ke server" : "Kode HTTP tidak umum";
  }
}

// ================= KIRIM DATA KE API (dengan log rinci di Serial Monitor) =================
void kirimData(float ph, float turb, float tds, float suhu) {
  Serial.println("==================== KIRIM DATA KE API ====================");

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[API] Dibatalkan: WiFi tidak terhubung, data tidak dikirim.");
    Serial.println("=============================================================");
    return;
  }

  // PENTING: nama key di bawah ini HARUS PERSIS sama dengan createReadingSchema
  // di reading.validator.ts (deviceId, ph, turbidity, tds, temperature).
  // Kalau namanya beda (mis. device_id, turbidity_ntu, tds_ppm, suhu_celcius),
  // Zod akan anggap field itu kosong dan server balas 400 Bad Request.
  StaticJsonDocument<256> doc;
  doc["deviceId"] = DEVICE_ID;
  doc["timestamp"] = getTimestamp(); // field ekstra, aman - otomatis di-strip oleh Zod, tidak dipakai/disimpan

  if (isnan(ph))   doc["ph"] = nullptr;          else doc["ph"] = round(ph * 100) / 100.0;
  if (isnan(turb)) doc["turbidity"] = nullptr;   else doc["turbidity"] = round(turb * 100) / 100.0;
  if (isnan(tds))  doc["tds"] = nullptr;         else doc["tds"] = round(tds * 100) / 100.0;
  if (isnan(suhu)) doc["temperature"] = nullptr; else doc["temperature"] = round(suhu * 100) / 100.0;

  String payload;
  serializeJson(doc, payload);

  Serial.printf("[API] Endpoint     : %s\n", API_URL);
  Serial.printf("[API] Device ID    : %s\n", DEVICE_ID);
  Serial.printf("[API] Pakai Bearer : %s\n", (strlen(API_KEY) > 0) ? "Ya" : "Tidak");
  Serial.printf("[API] Pakai x-device-token: %s\n", (strlen(DEVICE_TOKEN) > 0) ? "Ya" : "Tidak (KOSONG! server akan menolak dengan 401)");
  Serial.printf("[API] Ukuran payload: %d byte\n", payload.length());
  Serial.println("[API] Payload JSON  : " + payload);
  Serial.printf("[API] Sinyal WiFi (RSSI): %d dBm\n", WiFi.RSSI());

  HTTPClient http;
  http.begin(API_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN); // wajib, dicek oleh middleware verifyDeviceToken() di server
  if (strlen(API_KEY) > 0) {
    http.addHeader("Authorization", String("Bearer ") + API_KEY);
  }

  unsigned long waktuMulai = millis();
  int httpCode = http.POST(payload);
  unsigned long waktuTempuh = millis() - waktuMulai;

  Serial.printf("[API] Waktu tempuh request: %lu ms\n", waktuTempuh);

  if (httpCode > 0) {
    Serial.printf("[API] Kode HTTP     : %d (%s)\n", httpCode, artiKodeHTTP(httpCode).c_str());
    String responseBody = http.getString();
    Serial.println("[API] Isi response  : " + responseBody);
    if (httpCode >= 200 && httpCode < 300) {
      Serial.println("[API] Hasil         : BERHASIL terkirim");
    } else {
      Serial.println("[API] Hasil         : GAGAL/DITOLAK server, cek kode HTTP di atas");
    }
  } else {
    Serial.printf("[API] Hasil         : GAGAL terhubung ke server\n");
    Serial.printf("[API] Error         : %s\n", http.errorToString(httpCode).c_str());
  }

  http.end();
  Serial.println("=============================================================");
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

  tampilkanInfoKalibrasi();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Menghubungkan ke WiFi");
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 40) {
    delay(500);
    Serial.print(".");
    lcd.setCursor(tries % LCD_COLS, 2);
    lcd.print(".");
    tries++;
  }
  Serial.println();

  bool wifiBerhasil = (WiFi.status() == WL_CONNECTED);

  if (wifiBerhasil) {
    Serial.print("[WiFi] Status  : BERHASIL terhubung, IP: ");
    Serial.println(WiFi.localIP());
    Serial.printf("[WiFi] SSID    : %s\n", WIFI_SSID);
    Serial.printf("[WiFi] RSSI    : %d dBm\n", WiFi.RSSI());
    configTime(0, 0, "pool.ntp.org", "time.nist.gov"); // sinkronisasi waktu UTC untuk timestamp
  } else {
    Serial.println("[WiFi] Status  : GAGAL terhubung. Akan terus dicoba ulang otomatis di loop().");
  }
  statusWifiTerakhir = wifiBerhasil;

  // tampilkan hasil koneksi WiFi di LCD sebelum pindah ke tampilan sensor
  tampilkanHasilWifiBoot(wifiBerhasil);
}

// ================= LOOP =================
void loop() {
  // -------- Cek ulang status WiFi secara berkala & update indikator di LCD --------
  if (millis() - lastWifiCheck >= WIFI_CHECK_INTERVAL) {
    lastWifiCheck = millis();
    bool wifiSekarang = (WiFi.status() == WL_CONNECTED);

    if (wifiSekarang != statusWifiTerakhir) {
      // status berubah (baru putus atau baru berhasil reconnect) -> catat di Serial
      if (wifiSekarang) {
        Serial.print("[WiFi] Status berubah: BERHASIL reconnect, IP: ");
        Serial.println(WiFi.localIP());
      } else {
        Serial.println("[WiFi] Status berubah: KONEKSI TERPUTUS.");
      }
      statusWifiTerakhir = wifiSekarang;
    }

    if (!wifiSekarang) {
      WiFi.reconnect();
    }

    tampilkanStatusWifiLCD(wifiSekarang);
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