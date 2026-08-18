# Monitoring Sensor Air dengan ESP32 (pH, Turbidity, TDS, Suhu)

## Isi paket
| File | Fungsi |
|---|---|
| `monitoring_sensor_esp32.ino` | Sketch utama: baca 4 sensor, kirim ke API |
| `kalibrasi_pH.ino` | Kalibrasi mandiri sensor pH (2 titik) |
| `kalibrasi_TDS.ino` | Kalibrasi mandiri sensor TDS (1 titik + kompensasi suhu) |
| `kalibrasi_turbidity.ino` | Kalibrasi mandiri sensor turbidity (2 titik) |
| `kalibrasi_suhu.ino` | Kalibrasi mandiri sensor suhu DS18B20 (offset) |

## Mengapa cuma satu ESP32 tapi 5 sketch terpisah?
Nilai hasil kalibrasi disimpan di **NVS (Preferences)** — memori flash permanen ESP32 yang **tidak ikut terhapus saat upload sketch baru**. Jadi alurnya:
1. Upload & jalankan tiap sketch kalibrasi satu per satu → nilai tersimpan di NVS.
2. Upload sketch `monitoring_sensor_esp32.ino` → otomatis membaca nilai kalibrasi yang sama dari NVS.

Anda tidak perlu copy-paste angka kalibrasi secara manual.

## Wiring (contoh pin, bisa diubah di kode)
| Sensor | Pin ESP32 | Catatan |
|---|---|---|
| pH (analog) | GPIO 34 | ADC1, input only |
| Turbidity (analog) | GPIO 35 | ADC1, input only |
| TDS (analog) | GPIO 32 | ADC1 |
| Suhu DS18B20 (digital) | GPIO 4 | Wajib pasang resistor pull-up 4.7kΩ antara pin data & VCC 3.3V |

Semua sensor analog **harus** disuplai sesuai spesifikasi modulnya (biasanya 3.3–5V tergantung modul) dan output sinyal analognya **tidak boleh melebihi 3.3V** karena ADC ESP32 hanya tahan 3.3V — cek datasheet modul masing-masing, tambahkan pembagi tegangan (voltage divider) jika perlu.

## Library yang harus diinstall (Arduino IDE → Library Manager)
- **ArduinoJson** (Benoit Blanchon)
- **OneWire** (Paul Stoffregen)
- **DallasTemperature** (Miles Burton)

(`WiFi.h`, `HTTPClient.h`, `Preferences.h` sudah bawaan board package ESP32.)

## Urutan penggunaan
1. **Kalibrasi suhu** – `kalibrasi_suhu.ino` (paling awal, karena TDS butuh suhu akurat untuk kompensasi)
2. **Kalibrasi pH** – `kalibrasi_pH.ino` (butuh buffer pH 4.01 & 6.86, ganti di kode jika beda)
3. **Kalibrasi TDS** – `kalibrasi_TDS.ino` (butuh larutan standar TDS, misal 707 ppm)
4. **Kalibrasi turbidity** – `kalibrasi_turbidity.ino` (butuh air jernih + larutan standar NTU)
5. **Monitoring** – `monitoring_sensor_esp32.ino` (isi WiFi & API_URL dulu di bagian atas kode)

Setiap sketch kalibrasi bersifat interaktif lewat Serial Monitor (baud **115200**) — ikuti instruksi yang muncul.

## Yang perlu diisi di `monitoring_sensor_esp32.ino`
```cpp
const char* WIFI_SSID     = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";
const char* API_URL       = "https://api.contohserver.com/v1/sensor-data";
const char* API_KEY       = ""; // isi jika API pakai Bearer token
```

## Format data yang dikirim (JSON, HTTP POST)
```json
{
  "device_id": "esp32-water-monitor-01",
  "timestamp": "2026-08-18T09:30:00Z",
  "ph": 7.12,
  "turbidity_ntu": 3.45,
  "tds_ppm": 245.6,
  "suhu_celcius": 27.3
}
```
Sesuaikan nama field / struktur JSON ini dengan skema API tujuan Anda di fungsi `kirimData()`.

## Catatan akurasi
- Kalibrasi turbidity dan TDS di sini pakai model linear/2-titik sederhana — cukup untuk kebutuhan monitoring umum. Untuk akurasi lab, tambahkan lebih banyak titik standar dan ganti rumus interpolasi dengan regresi polinomial.
- Jalankan ulang kalibrasi secara berkala (misal tiap 1–3 bulan) karena elektroda pH dan sensor lain bisa "drift" seiring waktu.
