/*
  ==================================================
  KALIBRASI SENSOR SUHU (DS18B20) - ESP32
  ==================================================
  DS18B20 umumnya sudah cukup akurat dari pabrik (±0.5°C),
  tapi sketch ini memungkinkan Anda menambahkan offset koreksi
  dengan membandingkan terhadap termometer acuan yang akurat.

  Cara pakai:
  1. Upload sketch, buka Serial Monitor baud 115200.
  2. Celupkan sensor DS18B20 dan termometer acuan pada media yang
     sama (air), tunggu suhu stabil (±1-2 menit).
  3. Masukkan suhu sebenarnya menurut termometer acuan, lalu Enter.
  4. Sketch menghitung offset = suhu_acuan - suhu_terbaca dan
     menyimpannya ke NVS.
  ==================================================
*/

#include <Preferences.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#define PIN_ONEWIRE_TEMP 4

OneWire oneWire(PIN_ONEWIRE_TEMP);
DallasTemperature tempSensor(&oneWire);
Preferences prefs;

float bacaSuhuRerata(int detikBaca = 5) {
  double sum = 0;
  int count = 0;
  unsigned long start = millis();
  while (millis() - start < (unsigned long)detikBaca * 1000) {
    tempSensor.requestTemperatures();
    float t = tempSensor.getTempCByIndex(0);
    if (t != DEVICE_DISCONNECTED_C) {
      sum += t;
      count++;
    }
    delay(200);
  }
  return count > 0 ? (sum / count) : NAN;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  tempSensor.begin();

  Serial.println("==================================================");
  Serial.println("         KALIBRASI SENSOR SUHU (DS18B20)");
  Serial.println("==================================================");
  Serial.println("Celupkan sensor DS18B20 & termometer acuan pada media");
  Serial.println("yang sama, tunggu suhu stabil (1-2 menit), lalu lanjut.");
  Serial.println();
  Serial.println("Membaca DS18B20 (5 detik)...");

  float terbaca = bacaSuhuRerata();
  if (isnan(terbaca)) {
    Serial.println("ERROR: sensor DS18B20 tidak terdeteksi. Cek pengkabelan / resistor pull-up 4.7k.");
    return;
  }
  Serial.printf("Suhu terbaca DS18B20: %.2f C\n", terbaca);

  Serial.print("\nMasukkan suhu sebenarnya menurut termometer acuan (C), lalu Enter: ");
  while (!Serial.available()) delay(50);
  float suhuAcuan = Serial.parseFloat();
  while (Serial.available()) Serial.read();
  Serial.printf("\nSuhu acuan dimasukkan: %.2f C\n", suhuAcuan);

  float offset = suhuAcuan - terbaca;

  prefs.begin("calib", false);
  prefs.putFloat("temp_off", offset);
  prefs.end();

  Serial.println("\n=== KALIBRASI SELESAI & TERSIMPAN ===");
  Serial.printf("Suhu terbaca sensor : %.2f C\n", terbaca);
  Serial.printf("Suhu acuan          : %.2f C\n", suhuAcuan);
  Serial.printf("Offset tersimpan    : %.2f C\n", offset);
  Serial.println("Nilai sudah disimpan di NVS, siap dipakai monitoring_sensor_esp32.ino");
  Serial.println("\nSekarang loop() akan menampilkan suhu terkoreksi real-time untuk verifikasi.");
}

void loop() {
  tempSensor.requestTemperatures();
  float t = tempSensor.getTempCByIndex(0);

  prefs.begin("calib", true);
  float offset = prefs.getFloat("temp_off", 0);
  prefs.end();

  if (t != DEVICE_DISCONNECTED_C) {
    Serial.printf("Verifikasi -> Suhu terkoreksi: %.2f C (offset %.2f)\n", t + offset, offset);
  }
  delay(2000);
}
