/*
  ==================================================
  KALIBRASI SENSOR TURBIDITY (KEKERUHAN) - ESP32
  ==================================================
  Kalibrasi 2 titik:
    Titik 1: air jernih / aquades (dianggap 0 NTU)
    Titik 2: larutan standar kekeruhan yang diketahui nilainya
             (larutan formazin standar, atau larutan kekeruhan
             lain yang sudah diukur dengan turbidimeter acuan)

  Cara pakai:
  1. Upload sketch, buka Serial Monitor baud 115200.
  2. Celupkan sensor ke air jernih/aquades, tunggu stabil, Enter.
  3. Bilas sensor, celupkan ke larutan standar kekeruhan, tunggu stabil.
  4. Masukkan nilai NTU larutan tersebut lalu Enter.
  5. Sketch menyimpan titik kalibrasi ke NVS.

  CATATAN: kalibrasi 2 titik ini linear. Untuk sensor yang responnya
  tidak linear, tambahkan lebih banyak titik standar dan gunakan
  regresi polinomial (lihat fungsi readTurbidity di
  monitoring_sensor_esp32.ino untuk menyesuaikan rumusnya).
  ==================================================
*/

#include <Preferences.h>

#define PIN_TURBIDITY 35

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
  Serial.println("       KALIBRASI SENSOR TURBIDITY (KEKERUHAN)");
  Serial.println("==================================================");

  Serial.println("\nLangkah 1: Celupkan sensor ke air jernih / aquades (0 NTU)");
  Serial.println("Tunggu stabil, lalu tekan ENTER...");
  tungguEnter();
  Serial.println("Membaca (5 detik)...");
  float vClear = bacaTeganganRerata(PIN_TURBIDITY);
  Serial.printf("Tegangan air jernih = %.4f V\n", vClear);

  Serial.println("\nLangkah 2: Bilas sensor, celupkan ke larutan standar kekeruhan");
  Serial.println("Tunggu stabil, lalu tekan ENTER...");
  tungguEnter();
  Serial.println("Membaca (5 detik)...");
  float vRef = bacaTeganganRerata(PIN_TURBIDITY);
  Serial.printf("Tegangan larutan standar = %.4f V\n", vRef);

  Serial.print("\nMasukkan nilai NTU larutan standar tersebut, lalu Enter: ");
  while (!Serial.available()) delay(50);
  float ntuRef = Serial.parseFloat();
  while (Serial.available()) Serial.read();
  Serial.printf("\nNilai NTU standar dimasukkan: %.1f NTU\n", ntuRef);

  if (fabs(vRef - vClear) < 0.01) {
    Serial.println("\nERROR: tegangan kedua titik terlalu dekat, cek sensor. Kalibrasi dibatalkan.");
    return;
  }

  prefs.begin("calib", false);
  prefs.putFloat("turb_vc", vClear);
  prefs.putFloat("turb_vr", vRef);
  prefs.putFloat("turb_nr", ntuRef);
  prefs.end();

  Serial.println("\n=== KALIBRASI SELESAI & TERSIMPAN ===");
  Serial.printf("v_clear = %.4f V (0 NTU)\n", vClear);
  Serial.printf("v_ref   = %.4f V (%.1f NTU)\n", vRef, ntuRef);
  Serial.println("Nilai sudah disimpan di NVS, siap dipakai monitoring_sensor_esp32.ino");
  Serial.println("\nSekarang loop() akan menampilkan pembacaan turbidity real-time untuk verifikasi.");
}

void loop() {
  float v = bacaTeganganRerata(PIN_TURBIDITY, 1);

  prefs.begin("calib", true);
  float vClear = prefs.getFloat("turb_vc", 0);
  float vRef   = prefs.getFloat("turb_vr", 0);
  float ntuRef = prefs.getFloat("turb_nr", 0);
  prefs.end();

  if (fabs(vRef - vClear) > 0.001) {
    float ntu = (v - vClear) * (ntuRef - 0.0) / (vRef - vClear);
    if (ntu < 0) ntu = 0;
    Serial.printf("Verifikasi -> Tegangan: %.4f V | Turbidity terhitung: %.2f NTU\n", v, ntu);
  }
  delay(2000);
}
