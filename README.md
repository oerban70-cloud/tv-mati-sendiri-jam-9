# TV Mati Sendiri Jam 9 Malam — ESP32 + RTC DS3231 + Relay

Anak main game lupa waktu, TV menyala sampai tengah malam? Alat ini
memutus listrik TV tepat jam 21:00 lewat kontak relay yang menjadi
saklar stopkontak TV. Lima menit sebelumnya buzzer berbunyi pendek
tiap menit sebagai peringatan, jadi tidak kaget tiba-tiba. Tombol
orang tua bisa menambah 15 menit, maksimal 2 kali semalam.

Video: https://youtube.com/shorts/XyJRmVuVFco
Video panjang: https://www.youtube.com/watch?v=23-Z9lTIkfY

## Cara kerja

- TV boleh menyala pukul 06:00 sampai 21:00.
- Mulai 20:55, buzzer berbunyi pendek sekali tiap menit.
- Tepat 21:00, relay memutus listrik stopkontak TV.
- Tombol orang tua menambah 15 menit, maksimal 2 kali semalam.
  Tombol hanya bekerja mulai 5 menit sebelum batas mati sampai
  60 menit sesudahnya, supaya tidak tertekan iseng siang hari.
- LCD menampilkan jam sekarang, status TV, sisa waktu, dan berapa
  kali tombol sudah dipakai.
- Di luar jam boleh, relay selalu OFF. Kalau RTC tidak ditemukan,
  relay tetap OFF (alat tidak menebak jam).
- Setiap berganti hari, batas mati dan jatah tombol direset.

## Komponen

| Komponen | Keterangan |
|---|---|
| ESP32 DevKit | otak pengatur jadwal |
| RTC DS3231 | penjaga jam, baterai cadangan CR2032 |
| LCD 16x2 I2C | alamat umumnya 0x27, bus I2C sama dengan RTC |
| Modul relay 5V | aktif LOW, kontak COM-NO sebagai saklar stopkontak TV |
| Buzzer pasif | peringatan 5 menit sebelum TV mati |
| Tombol tekan | tambah 15 menit (orang tua) |
| Adaptor USB 5V | catu daya alat |
| Kotak tertutup + stopkontak | untuk sisi listrik PLN, lihat keselamatan |

## Wiring

| Dari | Ke |
|---|---|
| RTC DS3231 SDA | ESP32 GPIO21 |
| RTC DS3231 SCL | ESP32 GPIO22 |
| RTC DS3231 VCC | ESP32 3V3 |
| RTC DS3231 GND | GND bersama |
| LCD I2C SDA | ESP32 GPIO21 (bus sama dengan RTC) |
| LCD I2C SCL | ESP32 GPIO22 (bus sama dengan RTC) |
| LCD I2C VCC | 5V (VIN) |
| LCD I2C GND | GND bersama |
| Modul relay IN | ESP32 GPIO25 (aktif LOW) |
| Modul relay VCC | 5V (VIN) |
| Modul relay GND | GND bersama |
| Kontak relay COM | fasa stopkontak TV |
| Kontak relay NO | fasa PLN |
| Kontak relay NC | tidak dipakai |
| Netral PLN | netral stopkontak TV (langsung) |
| Buzzer pasif + | ESP32 GPIO27 |
| Buzzer pasif - | GND bersama |
| Tombol kaki 1 | ESP32 GPIO32 (pull-up internal) |
| Tombol kaki 2 | GND bersama |
| Adaptor USB 5V | VIN dan GND ESP32 |

Skema lengkap ada di `schematic.png`.

## Konfigurasi jam

Semua pengaturan ada di bagian atas sketch
`TvMatiSendiriJam9/TvMatiSendiriJam9.ino`:

```cpp
constexpr int JAM_BOLEH_NYALA = 6;       // TV boleh menyala mulai 06:00
constexpr int JAM_MATI = 21;             // TV diputus tepat 21:00
constexpr int PERINGATAN_MENIT = 5;      // buzzer mulai 5 menit sebelumnya
constexpr int TAMBAH_MENIT = 15;         // sekali tekan tombol = +15 menit
constexpr int MAKS_TAMBAH = 2;           // maksimal 2 kali semalam
constexpr int JENDELA_TOMBOL_MENIT = 60; // tombol bekerja 60 menit setelah batas
```

Kalau RTC kehilangan daya (baterai CR2032 habis atau modul baru),
sketch menyetel jam ke waktu compile. Setelah itu periksa jam di LCD;
bila belum tepat, atur ulang dan upload ulang sketch pada jam yang
benar, atau ganti baterai CR2032-nya.

## Angka terverifikasi

- DS3231 akurasi ±2 ppm pada 0–40 °C. Hitungannya:
  2e-6 × 86400 × 30 ≈ 5,2 detik meleset per bulan.
- Baterai CR2032 menjaga jam RTC saat listrik padam.
- LCD I2C alamat umumnya 0x27.
- Relay aktif LOW: IN = LOW menyambungkan COM-NO (TV dapat listrik),
  IN = HIGH memutusnya.
- Compile terverifikasi 15 Des 2026 dengan arduino-cli 1.6.0 dan
  ESP32 core 4.0.0: sketch 331.387 byte (25% dari 1.310.720 byte),
  RAM global 24.940 byte (7% dari 327.680 byte). Library: RTClib
  2.1.4 dan LiquidCrystal_I2C 1.1.2 (ZIP-nya ada di folder
  `libraries/`).

Catatan jujur: ini desain dan kode yang terverifikasi compile,
belum dites fisik sebagai satu alat jadi. Uji dulu tanpa beban TV
sebelum memasang sisi PLN.

## Keselamatan listrik PLN (wajib dibaca)

Kontak relay menangani listrik PLN. Karena itu:

- Pasang modul relay dan stopkontak di dalam kotak tertutup yang
  tidak bisa disentuh anak.
- Pastikan beban TV tidak melebihi rating kontak modul relay.
- Pemasangan sisi PLN hanya oleh orang yang paham listrik.
- Jangan memotong kabel TV sembarangan. Yang diputus adalah jalur
  fasa menuju stopkontak khusus TV, bukan kabel TV-nya.
- Matikan listrik dari MCB sebelum memasang atau mengubah wiring
  sisi PLN.

## Lisensi

MIT — lihat file `LICENSE`.
