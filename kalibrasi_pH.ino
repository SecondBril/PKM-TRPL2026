/*
  ==================================================
  KALIBRASI SENSOR pH - ESP32 (2 titik)
  ==================================================
  Menggunakan larutan buffer standar pH 4.01 dan pH 6.86
  (ganti REF_PH_2 di bawah jika buffer Anda 7.01).

  Cara pakai:
  1. Upload sketch ini ke ESP32.
  2. Buka Serial Monitor, baud 115200, line ending "Newline".
  3. Bilas probe pH dengan air suling (aquades).
  4. Celupkan probe ke buffer pH 4.01, tunggu stabil (±30 detik).
  5. Ketik apa saja lalu tekan Enter untuk merekam titik 1.
  6. Bilas probe, celupkan ke buffer pH 6.86, tunggu stabil.
  7. Ketik apa saja lalu tekan Enter untuk merekam titik 2.
  8. Sketch menghitung slope & menyimpan ke NVS (memori permanen).
     Nilai otomatis dipakai oleh monitoring_sensor_esp32.ino.
  9. Setelah kalibrasi, loop() menampilkan pembacaan pH real-time
     untuk verifikasi (celupkan ke air biasa untuk cek kewajaran).
  ==================================================
*/

#include <Preferences.h>

#define PIN_PH 34

const float REF_PH_1 = 4.01;
const float REF_PH_2 = 6.86; // ganti ke 7.01 jika larutan buffer Anda itu

Preferences prefs;

float bacaTeganganRerata(int pin, int detikBaca = 5) {
  uint64_t sum = 0;
  uint32_t count = 0;
  unsigned long start = millis();
  while (millis() - start < (unsigned long)detikBaca * 1000) {
    sum += analogReadMilliVolts(pin);
    count++;
    delay(20);
  }
  return (sum / (float)count) / 1000.0;
}

void tungguEnter() {
  while (Serial.available()) Serial.read();
  while (!Serial.available()) delay(50);
  while (Serial.available()) Serial.read();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  Serial.println("==================================================");
  Serial.println("        KALIBRASI SENSOR pH - 2 TITIK");
  Serial.println("==================================================");

  Serial.printf("\nLangkah 1: Celupkan probe ke buffer pH %.2f\n", REF_PH_1);
  Serial.println("Tunggu pembacaan stabil, lalu tekan ENTER di Serial Monitor...");
  tungguEnter();

  Serial.println("Membaca tegangan (5 detik)...");
  float v1 = bacaTeganganRerata(PIN_PH);
  Serial.printf("Tegangan pada pH %.2f = %.4f V\n", REF_PH_1, v1);

  Serial.printf("\nLangkah 2: Bilas probe, lalu celupkan ke buffer pH %.2f\n", REF_PH_2);
  Serial.println("Tunggu pembacaan stabil, lalu tekan ENTER di Serial Monitor...");
  tungguEnter();

  Serial.println("Membaca tegangan (5 detik)...");
  float v2 = bacaTeganganRerata(PIN_PH);
  Serial.printf("Tegangan pada pH %.2f = %.4f V\n", REF_PH_2, v2);

  if (fabs(v2 - v1) < 0.01) {
    Serial.println("\nERROR: tegangan kedua titik terlalu dekat / probe mungkin bermasalah.");
    Serial.println("Kalibrasi dibatalkan. Silakan cek sensor dan ulangi.");
    return;
  }

  prefs.begin("calib", false);
  prefs.putFloat("ph_v4", v1);
  prefs.putFloat("ph_v7", v2);
  prefs.end();

  float slope = (REF_PH_2 - REF_PH_1) / (v2 - v1);

  Serial.println("\n=== KALIBRASI SELESAI & TERSIMPAN ===");
  Serial.printf("v(pH %.2f) = %.4f V\n", REF_PH_1, v1);
  Serial.printf("v(pH %.2f) = %.4f V\n", REF_PH_2, v2);
  Serial.printf("Slope   = %.4f pH/V\n", slope);
  Serial.println("Nilai sudah disimpan di NVS, siap dipakai monitoring_sensor_esp32.ino");
  Serial.println("\nSekarang loop() akan menampilkan pembacaan pH real-time untuk verifikasi.");
}

void loop() {
  float v = analogReadMilliVolts(PIN_PH) / 1000.0;

  prefs.begin("calib", true);
  float v1 = prefs.getFloat("ph_v4", 0);
  float v2 = prefs.getFloat("ph_v7", 0);
  prefs.end();

  if (v1 != 0 && v2 != 0 && fabs(v2 - v1) > 0.001) {
    float slope = (REF_PH_2 - REF_PH_1) / (v2 - v1);
    float ph = REF_PH_1 + slope * (v - v1);
    Serial.printf("Verifikasi -> Tegangan: %.4f V | pH terhitung: %.2f\n", v, ph);
  }
  delay(2000);
}
