/*
  ==================================================
  KALIBRASI SENSOR TDS - ESP32
  ==================================================
  Menggunakan 1 larutan standar TDS yang diketahui nilainya
  (misal larutan kalibrasi 707 ppm atau 1413 ppm/us).
  Sensor suhu DS18B20 dipakai untuk kompensasi suhu otomatis.

  Cara pakai:
  1. Upload sketch, buka Serial Monitor baud 115200.
  2. Bilas probe TDS dan sensor suhu dengan aquades.
  3. Celupkan keduanya ke larutan standar TDS yang diketahui nilainya.
  4. Tunggu beberapa saat sampai stabil.
  5. Masukkan nilai TDS larutan standar tsb (contoh: 707) lalu Enter
     di Serial Monitor.
  6. Sketch menghitung faktor koreksi & menyimpannya ke NVS.
  ==================================================
*/

#include <Preferences.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#define PIN_TDS 32
#define PIN_ONEWIRE_TEMP 4

OneWire oneWire(PIN_ONEWIRE_TEMP);
DallasTemperature tempSensor(&oneWire);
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

float bacaSuhu() {
  tempSensor.requestTemperatures();
  float t = tempSensor.getTempCByIndex(0);
  if (t == DEVICE_DISCONNECTED_C) return 25.0; // fallback jika sensor suhu tidak terpasang
  return t;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  tempSensor.begin();

  Serial.println("==================================================");
  Serial.println("           KALIBRASI SENSOR TDS");
  Serial.println("==================================================");
  Serial.println("Pastikan probe TDS & sensor suhu sudah dicelupkan");
  Serial.println("ke larutan standar TDS yang diketahui nilainya.");
  Serial.println();
  Serial.print("Masukkan nilai TDS larutan standar (ppm), lalu Enter: ");

  while (!Serial.available()) delay(50);
  float nilaiStandar = Serial.parseFloat();
  while (Serial.available()) Serial.read();
  Serial.printf("\nNilai standar dimasukkan: %.1f ppm\n", nilaiStandar);

  Serial.println("Membaca sensor (5 detik)...");
  float v = bacaTeganganRerata(PIN_TDS);
  float suhu = bacaSuhu();

  float compensationCoefficient = 1.0 + 0.02 * (suhu - 25.0);
  float compensationVoltage = v / compensationCoefficient;
  float rawTDS = (133.42 * pow(compensationVoltage, 3)
                - 255.86 * pow(compensationVoltage, 2)
                + 857.39 * compensationVoltage) * 0.5;

  if (rawTDS < 1.0) {
    Serial.println("ERROR: pembacaan TDS mentah terlalu kecil, cek sensor. Kalibrasi dibatalkan.");
    return;
  }

  float faktorK = nilaiStandar / rawTDS;

  prefs.begin("calib", false);
  prefs.putFloat("tds_k", faktorK);
  prefs.end();

  Serial.println("\n=== KALIBRASI SELESAI & TERSIMPAN ===");
  Serial.printf("Tegangan terbaca      : %.4f V\n", v);
  Serial.printf("Suhu saat kalibrasi   : %.2f C\n", suhu);
  Serial.printf("TDS mentah (blm dikoreksi): %.2f ppm\n", rawTDS);
  Serial.printf("Faktor koreksi (k)    : %.4f\n", faktorK);
  Serial.println("Nilai sudah disimpan di NVS, siap dipakai monitoring_sensor_esp32.ino");
  Serial.println("\nSekarang loop() akan menampilkan pembacaan TDS real-time untuk verifikasi.");
}

void loop() {
  float v = bacaTeganganRerata(PIN_TDS, 1);
  float suhu = bacaSuhu();

  prefs.begin("calib", true);
  float k = prefs.getFloat("tds_k", 1.0);
  prefs.end();

  float compensationCoefficient = 1.0 + 0.02 * (suhu - 25.0);
  float compensationVoltage = v / compensationCoefficient;
  float tds = (133.42 * pow(compensationVoltage, 3)
             - 255.86 * pow(compensationVoltage, 2)
             + 857.39 * compensationVoltage) * 0.5 * k;

  Serial.printf("Verifikasi -> TDS: %.2f ppm | Suhu: %.2f C\n", tds, suhu);
  delay(2000);
}
