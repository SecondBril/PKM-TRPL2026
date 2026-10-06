# Monitoring Sensor Air dengan ESP32 (pH, Turbidity, TDS, dan Suhu)

## Isi paket

| File | Fungsi |
|---|---|
| `monitoring_sensor_esp32.ino` | Sketch utama: baca 4 sensor, tampilkan realtime di LCD 20x4, kirim ke API |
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
| **LCD 20x4 (I2C)** | **SDA → GPIO 21, SCL → GPIO 22** | **VCC → 5V, GND → GND. Alamat I2C default `0x27` (coba `0x3F` jika layar blank)** |

Semua sensor analog **harus** disuplai sesuai spesifikasi modulnya (biasanya 3.3–5V tergantung modul) dan output sinyal analognya **tidak boleh melebihi 3.3V** karena ADC ESP32 hanya tahan 3.3V — cek datasheet modul masing-masing, tambahkan pembagi tegangan (voltage divider) jika perlu.

## Library yang harus diinstall (Arduino IDE → Library Manager)

- **ArduinoJson** (Benoit Blanchon)
- **OneWire** (Paul Stoffregen)
- **DallasTemperature** (Miles Burton)
- **LiquidCrystal I2C** (Frank de Brabander) — untuk tampilan LCD 20x4

(`WiFi.h`, `HTTPClient.h`, `Preferences.h`, `Wire.h` sudah bawaan board package ESP32.)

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

Untuk LCD, biasanya tidak perlu diubah kecuali layar blank atau ingin mengubah kecepatan refresh:

```cpp
#define LCD_ADDR 0x27               // ganti ke 0x3F jika layar blank
const unsigned long LCD_INTERVAL = 2000; // refresh LCD tiap 2 detik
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

## Tampilan LCD Realtime

Sketch menampilkan pH, Turbidity, TDS, dan Suhu secara realtime di LCD 20x4 (I2C), di-refresh tiap `LCD_INTERVAL` (default 2 detik) — terpisah dari `SEND_INTERVAL` yang tetap mengirim data ke API tiap 10 detik. Nilai terakhir yang tampil di LCD adalah nilai yang sama yang dikirim ke API pada siklus berikutnya, jadi tidak ada pembacaan sensor ganda.

## Catatan akurasi

- Kalibrasi turbidity dan TDS di sini pakai model linear/2-titik sederhana — cukup untuk kebutuhan monitoring umum. Untuk akurasi lab, tambahkan lebih banyak titik standar dan ganti rumus interpolasi dengan regresi polinomial.
- Jalankan ulang kalibrasi secara berkala (misal tiap 1–3 bulan) karena elektroda pH dan sensor lain bisa "drift" seiring waktu.


# Panduan Instalasi, Kalibrasi, dan Pengoperasian Sistem Monitoring Kualitas Air Berbasis ESP32

**Sensor pH · Turbidity · TDS · Suhu · LCD 20x4 Realtime**
Dokumen Teknis — Versi 1.1, Agustus 2026

---

## Daftar Isi

1. [Pendahuluan](#1-pendahuluan)
2. [Alat dan Bahan](#2-alat-dan-bahan)
3. [Diagram Pengkabelan (Wiring)](#3-diagram-pengkabelan-wiring)
4. [Instalasi Perangkat Lunak](#4-instalasi-perangkat-lunak)
5. [Persiapan Sebelum Kalibrasi](#5-persiapan-sebelum-kalibrasi)
6. [Prosedur Kalibrasi Sensor](#6-prosedur-kalibrasi-sensor)
7. [Konfigurasi dan Menjalankan Sistem Monitoring](#7-konfigurasi-dan-menjalankan-sistem-monitoring)
8. [Format Data yang Dikirim ke API](#8-format-data-yang-dikirim-ke-api)
9. [Verifikasi dan Pengujian](#9-verifikasi-dan-pengujian)
10. [Troubleshooting](#10-troubleshooting)
11. [Jadwal Perawatan dan Kalibrasi Ulang](#11-jadwal-perawatan-dan-kalibrasi-ulang)
12. [Lampiran](#12-lampiran)

---

## 1. Pendahuluan

Dokumen ini menjelaskan langkah-langkah instalasi, kalibrasi mandiri, dan pengoperasian sistem monitoring kualitas air menggunakan mikrokontroler ESP32 dengan empat sensor: pH, turbidity (kekeruhan), TDS (Total Dissolved Solids), dan suhu. Sistem membaca keempat sensor secara berkala, menampilkannya secara **realtime di LCD 20x4 (I2C)**, dan mengirimkan hasilnya ke sebuah REST API dalam format JSON.

Dokumen ini ditujukan bagi siapa pun yang akan memasang, mengkalibrasi, dan menjalankan perangkat ini di lapangan, baik untuk keperluan riset, edukasi, maupun pemantauan kualitas air secara rutin.

### 1.1 Berkas Kode Terkait

Paket proyek terdiri dari 5 berkas kode (sketch) Arduino/ESP32 yang saling terhubung melalui memori kalibrasi (NVS) pada ESP32:

- `monitoring_sensor_esp32.ino` — sketch utama, membaca 4 sensor, menampilkan realtime di LCD 20x4, dan mengirim data ke API
- `kalibrasi_suhu.ino` — kalibrasi mandiri sensor suhu DS18B20
- `kalibrasi_pH.ino` — kalibrasi mandiri sensor pH (2 titik)
- `kalibrasi_TDS.ino` — kalibrasi mandiri sensor TDS (1 titik + kompensasi suhu)
- `kalibrasi_turbidity.ino` — kalibrasi mandiri sensor turbidity (2 titik)

> **Catatan:** Semua sketch kalibrasi menyimpan hasilnya ke NVS (Preferences) ESP32 — memori flash permanen yang tidak terhapus saat mengganti sketch. Sketch monitoring otomatis membaca nilai tersebut, sehingga tidak perlu menyalin angka kalibrasi secara manual.

---

## 2. Alat dan Bahan

### 2.1 Perangkat Keras

| No | Komponen | Jumlah | Keterangan |
|---|---|---|---|
| 1 | Board ESP32 DevKit | 1 | Mikrokontroler utama |
| 2 | Modul sensor pH (analog) | 1 | Lengkap dengan elektroda/probe pH |
| 3 | Modul sensor TDS (analog) | 1 | Lengkap dengan probe TDS |
| 4 | Modul sensor turbidity (analog) | 1 | Sensor kekeruhan cahaya inframerah |
| 5 | Sensor suhu DS18B20 | 1 | Tipe waterproof disarankan |
| 6 | Resistor 4.7 kΩ | 1 | Pull-up jalur data DS18B20 |
| 7 | Kabel jumper & breadboard/PCB | secukupnya | Untuk pengkabelan |
| 8 | Sumber daya (USB / adaptor 5V) | 1 | Catu daya ESP32 |
| 9 | Larutan buffer pH 4.01 dan 6.86 | masing-masing 1 | Untuk kalibrasi pH |
| 10 | Larutan standar TDS (mis. 707 ppm) | 1 | Untuk kalibrasi TDS |
| 11 | Air jernih/aquades + larutan standar NTU | 1 set | Untuk kalibrasi turbidity |
| 12 | Termometer acuan terkalibrasi | 1 | Untuk kalibrasi suhu |
| 13 | Wadah kecil & tisu bebas serat | secukupnya | Membilas & mengeringkan probe |
| 14 | **LCD 20x4 dengan modul I2C (PCF8574)** | **1** | **Untuk tampilan data sensor realtime** |

### 2.2 Perangkat Lunak

| Nama | Versi / Sumber | Fungsi |
|---|---|---|
| Arduino IDE | 2.x atau lebih baru | Menulis, meng-compile, dan mengunggah sketch ke ESP32 |
| ESP32 Board Package | Espressif Systems (Boards Manager) | Dukungan board ESP32 di Arduino IDE |
| ArduinoJson | Benoit Blanchon (Library Manager) | Membentuk payload JSON untuk dikirim ke API |
| OneWire | Paul Stoffregen (Library Manager) | Komunikasi protokol 1-Wire untuk DS18B20 |
| DallasTemperature | Miles Burton (Library Manager) | Antarmuka pembacaan sensor DS18B20 |
| LiquidCrystal I2C | Frank de Brabander (Library Manager) | Antarmuka LCD 20x4 melalui I2C |

---

## 3. Diagram Pengkabelan (Wiring)

Tabel berikut merupakan pemetaan pin default yang digunakan pada seluruh sketch. Pin dapat diubah sesuai kebutuhan dengan mengedit baris `#define` pada bagian atas tiap sketch.

| Sensor | Pin ESP32 | Tipe | Catatan |
|---|---|---|---|
| pH (analog) | GPIO 34 | ADC1, input only | Hubungkan output analog probe pH |
| Turbidity (analog) | GPIO 35 | ADC1, input only | Hubungkan output analog sensor kekeruhan |
| TDS (analog) | GPIO 32 | ADC1 | Hubungkan output analog probe TDS |
| Suhu DS18B20 (digital) | GPIO 4 | OneWire | Wajib pull-up 4.7 kΩ ke jalur 3.3V |
| **LCD 20x4 (I2C)** | **SDA → GPIO 21, SCL → GPIO 22** | **I2C** | **VCC → 5V, GND → GND. Alamat default `0x27`, ganti ke `0x3F` di kode bila layar blank** |

> **Catatan:** Tegangan keluaran seluruh sensor analog tidak boleh melebihi 3.3V karena ADC ESP32 hanya tahan hingga 3.3V. Periksa datasheet modul masing-masing; tambahkan pembagi tegangan (voltage divider) bila keluaran modul mencapai 5V.

---

## 4. Instalasi Perangkat Lunak

### 4.1 Memasang Arduino IDE dan Board ESP32

**Langkah 1.** Unduh dan pasang Arduino IDE versi terbaru dari situs resmi arduino.cc.

**Langkah 2.** Buka Arduino IDE, masuk ke menu **File > Preferences**, lalu tambahkan URL berikut pada kolom "Additional Boards Manager URLs":
```
https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

**Langkah 3.** Buka menu **Tools > Board > Boards Manager**, cari "esp32", lalu klik **Install** pada paket dari Espressif Systems.

**Langkah 4.** Setelah selesai, pilih **Tools > Board > ESP32 Arduino**, kemudian pilih tipe board ESP32 DevKit yang sesuai dengan perangkat Anda.

**Langkah 5.** Hubungkan ESP32 ke komputer via kabel USB, lalu pilih port yang sesuai pada menu **Tools > Port**.

### 4.2 Memasang Library

Buka menu **Sketch > Include Library > Manage Libraries**, lalu cari dan pasang empat library berikut satu per satu:

- **ArduinoJson** (by Benoit Blanchon)
- **OneWire** (by Paul Stoffregen)
- **DallasTemperature** (by Miles Burton)
- **LiquidCrystal I2C** (by Frank de Brabander)

> **Catatan:** Library `WiFi.h`, `HTTPClient.h`, `Preferences.h`, dan `Wire.h` sudah termasuk dalam paket board ESP32, tidak perlu dipasang terpisah.

---

## 5. Persiapan Sebelum Kalibrasi

Kalibrasi yang baik menentukan akurasi seluruh sistem. Lakukan persiapan berikut sebelum memulai:

- Pastikan seluruh sensor terpasang dengan benar sesuai Bab 3 sebelum menyalakan ESP32.
- Nyalakan sistem dan biarkan sensor "pemanasan" (warm-up) selama 5–10 menit sebelum kalibrasi, terutama sensor pH.
- Siapkan seluruh larutan standar (buffer pH, larutan TDS, larutan turbidity) dan pastikan belum kedaluwarsa.
- Bilas setiap probe dengan air suling (aquades) sebelum dan sesudah dicelupkan ke larutan berbeda, lalu keringkan dengan tisu bebas serat.
- Siapkan Arduino IDE dengan Serial Monitor pada baud rate **115200** dan line ending diatur ke **"Newline"**.

Urutan kalibrasi yang disarankan: **suhu → pH → TDS → turbidity**. Sensor suhu dikalibrasi lebih dulu karena pembacaan TDS bergantung pada kompensasi suhu yang akurat.

---

## 6. Prosedur Kalibrasi Sensor

Bagian ini menjelaskan langkah demi langkah kalibrasi mandiri untuk masing-masing sensor. Setiap sketch kalibrasi bersifat interaktif melalui Serial Monitor.

### 6.1 Kalibrasi Sensor Suhu (DS18B20)

Berkas: `kalibrasi_suhu.ino` — hasil berupa nilai offset koreksi suhu.

**Langkah 1.** Unggah sketch `kalibrasi_suhu.ino` ke ESP32, lalu buka Serial Monitor (baud 115200).

**Langkah 2.** Celupkan sensor DS18B20 dan termometer acuan ke dalam media yang sama (air), pastikan keduanya benar-benar terendam.

**Langkah 3.** Tunggu suhu stabil selama 1–2 menit agar kedua alat membaca kondisi termal yang sama.

**Langkah 4.** Sketch akan otomatis membaca dan merata-ratakan suhu DS18B20 selama 5 detik, lalu menampilkan hasilnya di Serial Monitor.

**Langkah 5.** Masukkan nilai suhu sebenarnya menurut termometer acuan pada Serial Monitor, lalu tekan Enter.

**Langkah 6.** Sketch menghitung offset (selisih suhu acuan dan suhu terbaca) dan menyimpannya secara otomatis ke NVS.

**Langkah 7.** Setelah kalibrasi selesai, program akan menampilkan pembacaan suhu terkoreksi secara berulang setiap 2 detik sebagai verifikasi — pastikan nilainya mendekati suhu ruangan/air saat itu.

> **Catatan:** Jika Serial Monitor menampilkan pesan sensor tidak terdeteksi, periksa kembali resistor pull-up 4.7 kΩ dan pastikan sambungan data DS18B20 ke GPIO 4 sudah benar.

### 6.2 Kalibrasi Sensor pH

Berkas: `kalibrasi_pH.ino` — kalibrasi 2 titik menggunakan larutan buffer pH 4.01 dan pH 6.86 (dapat diganti ke pH 7.01 sesuai larutan yang tersedia, dengan mengubah konstanta `REF_PH_2` pada kode).

**Langkah 1.** Unggah sketch `kalibrasi_pH.ino`, buka Serial Monitor (baud 115200, line ending "Newline").

**Langkah 2.** Bilas probe pH dengan aquades, lalu celupkan ke larutan buffer pH 4.01.

**Langkah 3.** Tunggu pembacaan stabil (sekitar 30 detik), lalu ketik sembarang karakter dan tekan Enter di Serial Monitor untuk merekam titik pertama.

**Langkah 4.** Sketch membaca dan merata-ratakan tegangan selama 5 detik, lalu menampilkan hasilnya.

**Langkah 5.** Bilas kembali probe dengan aquades, celupkan ke larutan buffer pH 6.86, tunggu stabil, lalu tekan Enter untuk merekam titik kedua.

**Langkah 6.** Sketch menghitung kemiringan (slope) kurva pH terhadap tegangan dan menyimpan kedua titik kalibrasi ke NVS.

**Langkah 7.** Program menampilkan pembacaan pH real-time setiap 2 detik untuk verifikasi. Celupkan probe ke air biasa untuk memastikan nilai yang muncul masuk akal (umumnya pH 6–8 untuk air keran).

> **Catatan:** Jika muncul pesan error "tegangan kedua titik terlalu dekat", periksa kondisi elektroda pH — kemungkinan sudah kotor, kering, atau rusak.

### 6.3 Kalibrasi Sensor TDS

Berkas: `kalibrasi_TDS.ino` — kalibrasi 1 titik menggunakan larutan standar TDS yang telah diketahui nilainya (misalnya larutan 707 ppm), dengan kompensasi otomatis dari sensor suhu.

**Langkah 1.** Pastikan sensor suhu DS18B20 sudah terpasang dan sebaiknya sudah dikalibrasi terlebih dahulu (lihat 6.1).

**Langkah 2.** Unggah sketch `kalibrasi_TDS.ino`, buka Serial Monitor (baud 115200).

**Langkah 3.** Bilas probe TDS dan sensor suhu dengan aquades, lalu celupkan keduanya ke larutan standar TDS.

**Langkah 4.** Tunggu pembacaan stabil, lalu masukkan nilai TDS larutan standar tersebut (contoh: 707) pada Serial Monitor, tekan Enter.

**Langkah 5.** Sketch membaca tegangan dan suhu selama 5 detik, menghitung TDS mentah, lalu menentukan faktor koreksi (k) sehingga hasil perhitungan sesuai dengan nilai standar yang dimasukkan.

**Langkah 6.** Faktor koreksi tersimpan otomatis ke NVS. Program kemudian menampilkan pembacaan TDS real-time setiap 2 detik sebagai verifikasi.

> **Catatan:** Jika muncul pesan error "pembacaan TDS mentah terlalu kecil", periksa sambungan probe TDS dan pastikan probe benar-benar terendam larutan.

### 6.4 Kalibrasi Sensor Turbidity

Berkas: `kalibrasi_turbidity.ino` — kalibrasi 2 titik menggunakan air jernih (dianggap 0 NTU) dan larutan standar kekeruhan yang telah diketahui nilai NTU-nya.

**Langkah 1.** Unggah sketch `kalibrasi_turbidity.ino`, buka Serial Monitor (baud 115200).

**Langkah 2.** Celupkan sensor ke air jernih/aquades, tunggu pembacaan stabil, lalu tekan Enter untuk merekam titik pertama (0 NTU).

**Langkah 3.** Bilas sensor, celupkan ke larutan standar kekeruhan yang sudah diketahui nilainya, tunggu stabil, lalu tekan Enter.

**Langkah 4.** Masukkan nilai NTU larutan standar tersebut pada Serial Monitor, tekan Enter.

**Langkah 5.** Sketch menyimpan kedua titik kalibrasi (tegangan pada air jernih dan tegangan pada larutan standar beserta nilai NTU-nya) ke NVS.

**Langkah 6.** Program menampilkan pembacaan turbidity real-time setiap 2 detik untuk verifikasi.

> **Catatan:** Kalibrasi 2 titik ini bersifat linear dan cukup untuk kebutuhan pemantauan umum. Untuk akurasi setingkat laboratorium, gunakan lebih banyak titik standar dan ganti rumus interpolasi pada fungsi `readTurbidity()` di `monitoring_sensor_esp32.ino` dengan regresi polinomial.

---

## 7. Konfigurasi dan Menjalankan Sistem Monitoring

Setelah keempat sensor selesai dikalibrasi, langkah selanjutnya adalah mengonfigurasi dan menjalankan sketch utama `monitoring_sensor_esp32.ino`.

### 7.1 Mengisi Parameter Konfigurasi

Buka berkas `monitoring_sensor_esp32.ino` di Arduino IDE, lalu sesuaikan baris berikut di bagian atas kode:

```cpp
const char* WIFI_SSID     = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";
const char* API_URL       = "https://api.contohserver.com/v1/sensor-data";
const char* API_KEY       = ""; // isi jika API memerlukan Bearer token
const char* DEVICE_ID     = "esp32-water-monitor-01";
```

| Parameter | Keterangan |
|---|---|
| `WIFI_SSID` / `WIFI_PASSWORD` | Nama dan kata sandi jaringan WiFi yang akan digunakan ESP32 |
| `API_URL` | Alamat endpoint REST API tujuan pengiriman data |
| `API_KEY` | Token otorisasi API (opsional), dikirim sebagai header `Authorization: Bearer` |
| `DEVICE_ID` | Identitas unik perangkat, berguna jika ada banyak unit di lapangan |
| `SEND_INTERVAL` | Interval pengiriman data ke API dalam milidetik (default 10000 = 10 detik) |
| `LCD_ADDR` | Alamat I2C modul LCD (default `0x27`, ganti ke `0x3F` bila layar blank) |
| `LCD_INTERVAL` | Interval baca sensor & refresh LCD dalam milidetik (default 2000 = 2 detik), terpisah dari `SEND_INTERVAL` |

### 7.2 Mengunggah dan Menjalankan

**Langkah 1.** Pastikan board dan port sudah dipilih dengan benar di menu Tools.

**Langkah 2.** Klik tombol **Upload** pada Arduino IDE untuk mengunggah sketch ke ESP32.

**Langkah 3.** Setelah unggahan selesai, buka Serial Monitor (baud 115200) untuk memantau proses.

**Langkah 4.** Sketch akan menampilkan nilai kalibrasi yang dipakai (dibaca dari NVS), lalu mencoba terhubung ke WiFi.

**Langkah 5.** Setelah terhubung, ESP32 akan menyinkronkan waktu (NTP) dan mulai membaca sensor serta mengirim data ke API sesuai `SEND_INTERVAL`.

**Langkah 6.** Selain tampil di Serial Monitor, pembacaan pH, Turbidity, TDS, dan Suhu juga langsung tampil realtime di LCD 20x4 tiap `LCD_INTERVAL`, tanpa perlu menunggu siklus pengiriman ke API.

**Langkah 7.** Perhatikan log "Response HTTP" pada Serial Monitor untuk memastikan API menerima data dengan baik (kode 200/201 menandakan sukses).

> **Catatan:** Jika Serial Monitor menampilkan "Nilai kalibrasi terpakai" dengan angka default (bukan hasil kalibrasi Anda), berarti sketch kalibrasi terkait belum pernah dijalankan pada ESP32 ini. Ulangi Bab 6 untuk sensor tersebut.

---

## 8. Format Data yang Dikirim ke API

Data dikirim melalui HTTP POST dengan body JSON berikut:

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

| Field | Tipe | Keterangan |
|---|---|---|
| `device_id` | string | Identitas unik perangkat pengirim |
| `timestamp` | string (ISO 8601, UTC) | Waktu pengambilan data, disinkronkan via NTP |
| `ph` | number | Hasil pembacaan pH terkalibrasi |
| `turbidity_ntu` | number | Tingkat kekeruhan dalam satuan NTU |
| `tds_ppm` | number | Total padatan terlarut dalam satuan ppm |
| `suhu_celcius` | number | Suhu air dalam derajat Celsius |

> **Catatan:** Jika struktur JSON pada API tujuan Anda berbeda, sesuaikan nama field pada fungsi `kirimData()` di `monitoring_sensor_esp32.ino`.

---

## 9. Verifikasi dan Pengujian

- Periksa log Serial Monitor: setiap siklus pengiriman menampilkan payload JSON yang dikirim beserta kode respons HTTP dari server.
- Kode HTTP 200 atau 201 umumnya menandakan data berhasil diterima server; kode 4xx/5xx menandakan ada masalah pada endpoint, autentikasi, atau format data.
- Lakukan pengecekan silang: bandingkan nilai pH, TDS, dan suhu yang tampil dengan alat ukur manual pada sampel air yang sama.
- Untuk turbidity, uji dengan air jernih dan air keruh untuk memastikan nilai NTU berubah sesuai arah yang diharapkan.
- Bandingkan nilai yang tampil di LCD dengan nilai pada Serial Monitor dan alat ukur manual untuk memastikan keduanya konsisten.

---

## 10. Troubleshooting

| Masalah | Kemungkinan Penyebab | Solusi |
|---|---|---|
| ESP32 tidak terhubung ke WiFi | SSID/password salah, sinyal lemah | Periksa kembali `WIFI_SSID` dan `WIFI_PASSWORD`; dekatkan ke router |
| Data gagal terkirim ke API | URL salah, tidak ada koneksi internet, API_KEY tidak valid | Periksa `API_URL`, koneksi internet, dan token API |
| Nilai pH tidak masuk akal | Kalibrasi belum dilakukan atau elektroda kotor/rusak | Ulangi kalibrasi (6.2); bersihkan/ganti elektroda |
| Sensor suhu terbaca -127°C atau NaN | Kabel data DS18B20 lepas, pull-up resistor tidak terpasang | Periksa sambungan dan resistor 4.7 kΩ |
| Nilai TDS tidak stabil | Gelembung udara pada probe, larutan belum homogen | Aduk larutan, pastikan probe terendam sempurna tanpa gelembung |
| Nilai turbidity selalu 0 atau maksimum | Kalibrasi 2 titik terbalik atau sensor terkena cahaya luar | Ulangi kalibrasi (6.4); lindungi sensor dari cahaya langsung |
| Nilai kalibrasi kembali ke default | Sketch kalibrasi belum pernah dijalankan pada board ini | Jalankan seluruh sketch kalibrasi pada Bab 6 |
| **LCD blank / tidak menyala** | **Alamat I2C salah, kabel SDA/SCL tertukar, kontras belum diatur** | **Cek alamat pakai I2C scanner (coba `0x27`/`0x3F`), periksa wiring SDA→21/SCL→22, putar trimpot kontras di modul I2C LCD** |

---

## 11. Jadwal Perawatan dan Kalibrasi Ulang

Akurasi sensor dapat menurun (drift) seiring waktu akibat pemakaian dan kontaminasi. Disarankan jadwal kalibrasi ulang berikut sebagai acuan awal, dan dapat disesuaikan dengan kondisi lapangan:

| Sensor | Interval Disarankan | Catatan |
|---|---|---|
| pH | Setiap 2–4 minggu | Lebih sering bila digunakan pada air dengan kontaminasi tinggi |
| TDS | Setiap 1–3 bulan | Kalibrasi ulang bila hasil menyimpang jauh dari alat pembanding |
| Turbidity | Setiap 1–3 bulan | Bersihkan lensa/optik sensor secara berkala agar tidak berdebu/berlumut |
| Suhu (DS18B20) | Setiap 3–6 bulan | Umumnya stabil; cek ulang bila selisih dengan termometer acuan melebihi 0,5°C |

- Bersihkan seluruh probe secara rutin dengan air bersih setelah digunakan di lapangan.
- Simpan probe pH sesuai anjuran pabrikan (umumnya dalam larutan penyimpanan/storage solution, jangan dibiarkan kering).
- Catat tanggal dan hasil setiap kalibrasi untuk keperluan pelacakan riwayat perangkat.

---

## 12. Lampiran

### 12.1 Ringkasan Pin

| Sensor | Pin ESP32 |
|---|---|
| pH | GPIO 34 |
| Turbidity | GPIO 35 |
| TDS | GPIO 32 |
| Suhu (DS18B20) | GPIO 4 |
| LCD (I2C) SDA | GPIO 21 |
| LCD (I2C) SCL | GPIO 22 |

### 12.2 Daftar Berkas Kode

| Berkas | Fungsi |
|---|---|
| `monitoring_sensor_esp32.ino` | Sketch utama: membaca 4 sensor, menampilkan realtime di LCD 20x4, dan mengirim data ke API |
| `kalibrasi_suhu.ino` | Kalibrasi mandiri sensor suhu DS18B20 (offset) |
| `kalibrasi_pH.ino` | Kalibrasi mandiri sensor pH (2 titik) |
| `kalibrasi_TDS.ino` | Kalibrasi mandiri sensor TDS (1 titik + kompensasi suhu) |
| `kalibrasi_turbidity.ino` | Kalibrasi mandiri sensor turbidity (2 titik) |



