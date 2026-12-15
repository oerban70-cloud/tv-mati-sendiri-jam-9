/*
 * Video YouTube (Short): https://youtube.com/shorts/XyJRmVuVFco
 * Video tutorial lengkap: https://www.youtube.com/watch?v=23-Z9lTIkfY
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

/*
 * TV Mati Sendiri Jam 9 Malam — ESP32 + RTC DS3231 + relay
 * =========================================================
 * Anak main game lupa waktu? Alat ini memutus listrik TV tepat
 * jam 21:00 lewat kontak relay yang menjadi saklar stopkontak TV.
 *
 * Aturan bawaan:
 *   - TV boleh menyala pukul 06:00 sampai 21:00.
 *   - 5 menit sebelum batas mati, buzzer berbunyi pendek tiap menit
 *     sebagai peringatan supaya tidak kaget tiba-tiba.
 *   - Tepat pada batas mati, relay memutus listrik TV.
 *   - Tombol orang tua menambah 15 menit, maksimal 2 kali semalam.
 *     Tombol hanya bekerja mulai 5 menit sebelum batas mati sampai
 *     60 menit sesudahnya (jendela orang tua).
 *   - LCD menampilkan jam sekarang dan sisa waktu TV boleh menyala.
 *   - Di luar jam boleh, relay selalu OFF.
 *
 * KESELAMATAN LISTRIK PLN (WAJIB DIBACA):
 *   Kontak relay menangani listrik PLN. Pasang modul relay dan
 *   stopkontak di dalam kotak tertutup yang tidak bisa disentuh
 *   anak, pastikan beban TV tidak melebihi rating kontak modul
 *   relay, dan pemasangan sisi PLN hanya oleh orang yang paham
 *   listrik. Jangan memotong kabel TV sembarangan; yang diputus
 *   adalah jalur fasa menuju stopkontak khusus TV, bukan kabel TV.
 *
 * Wiring:
 *   RTC DS3231 : SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
 *   LCD I2C    : SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V (VIN), GND -> GND
 *                (alamat I2C umumnya 0x27, bus sama dengan RTC)
 *   Relay 5V   : IN -> GPIO25 (aktif LOW), VCC -> 5V (VIN), GND -> GND
 *                kontak COM-NO sebagai saklar stopkontak TV (COM ke stopkontak, NO ke fasa PLN)
 *   Buzzer pasif: kaki + -> GPIO27, kaki - -> GND
 *   Tombol     : GPIO32 -> tombol -> GND (pull-up internal ESP32)
 *   Catu       : adaptor USB 5V -> VIN/GND ESP32
 *
 * Library: RTClib (Adafruit), LiquidCrystal_I2C.
 * Board  : ESP32 Dev Module (arduino-cli: esp32:esp32:esp32).
 */

#include <Wire.h>
#include <RTClib.h>
#include <LiquidCrystal_I2C.h>

// ===================== KONFIGURASI =====================
// Pin
constexpr uint8_t PIN_SDA = 21;          // I2C data (RTC + LCD satu bus)
constexpr uint8_t PIN_SCL = 22;          // I2C clock
constexpr uint8_t PIN_RELAY = 25;        // IN modul relay, aktif LOW
constexpr uint8_t PIN_BUZZER = 27;       // buzzer pasif
constexpr uint8_t PIN_TOMBOL = 32;       // tombol tambah waktu, pull-up internal

// Jadwal (format 24 jam)
constexpr int JAM_BOLEH_NYALA = 6;       // TV boleh menyala mulai 06:00
constexpr int JAM_MATI = 21;             // TV diputus tepat 21:00
constexpr int PERINGATAN_MENIT = 5;      // buzzer peringatan mulai 5 menit sebelum mati
constexpr int TAMBAH_MENIT = 15;         // sekali tekan tombol = +15 menit
constexpr int MAKS_TAMBAH = 2;           // maksimal 2 kali semalam
constexpr int JENDELA_TOMBOL_MENIT = 60; // tombol masih bekerja 60 menit setelah batas

// Perangkat
constexpr uint8_t ALAMAT_LCD = 0x27;     // alamat I2C LCD (umumnya 0x27)
constexpr int FREKUENSI_BUZZER = 2000;   // Hz, untuk buzzer pasif
constexpr unsigned long DURASI_BIP_MS = 150;
constexpr unsigned long DURASI_BIP_PANJANG_MS = 600;
constexpr unsigned long DEBOUNCE_MS = 40;
constexpr unsigned long INTERVAL_LCD_MS = 1000;

// ===================== OBJEK & STATE =====================
RTC_DS3231 rtc;
LiquidCrystal_I2C lcd(ALAMAT_LCD, 16, 2);

int batasMatiMenit = JAM_MATI * 60;      // batas mati hari ini (menit sejak 00:00)
int jumlahTambah = 0;                    // berapa kali tombol sudah dipakai malam ini
long tanggalTerakhir = -1;               // YYYYMMDD terakhir, untuk reset harian
int menitPeringatanTerakhir = -1;        // menit terakhir buzzer peringatan berbunyi
bool relayNyala = false;
bool sudahBipMati = false;               // bip panjang saat memutus hanya sekali

// Debounce tombol
bool tombolTerakhir = HIGH;
bool tombolStabil = HIGH;
unsigned long waktuBerubahTombol = 0;

unsigned long waktuLcdTerakhir = 0;

// ===================== FUNGSI BANTU =====================

// Relay aktif LOW: LOW = kontak COM-NO tersambung (TV dapat listrik).
void setRelay(bool nyala) {
  relayNyala = nyala;
  digitalWrite(PIN_RELAY, nyala ? LOW : HIGH);
}

void bip(unsigned long durasiMs) {
  tone(PIN_BUZZER, FREKUENSI_BUZZER, durasiMs);
}

// Format menit-sejak-tengah-malam menjadi "HH:MM".
String formatJamMenit(int menitTotal) {
  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", menitTotal / 60, menitTotal % 60);
  return String(buf);
}

// Reset aturan setiap berganti hari: batas kembali 21:00, jatah tombol penuh.
void resetHarianBilaPerlu(const DateTime &now) {
  long tanggal = (long)now.year() * 10000L + now.month() * 100L + now.day();
  if (tanggal != tanggalTerakhir) {
    tanggalTerakhir = tanggal;
    batasMatiMenit = JAM_MATI * 60;
    jumlahTambah = 0;
    menitPeringatanTerakhir = -1;
    sudahBipMati = false;
    Serial.println(F("Hari baru: batas mati dan jatah tombol direset."));
  }
}

// Tombol orang tua: +15 menit, maksimal 2 kali semalam.
// Hanya bekerja di jendela orang tua (5 menit sebelum batas s.d.
// 60 menit sesudah batas) supaya tidak tertekan iseng siang hari.
void tanganiTombol(int menitSekarang) {
  bool diJendela = menitSekarang >= batasMatiMenit - PERINGATAN_MENIT &&
                   menitSekarang <= batasMatiMenit + JENDELA_TOMBOL_MENIT;
  if (!diJendela) {
    Serial.println(F("Tombol ditekan di luar jendela orang tua, diabaikan."));
    return;
  }
  if (jumlahTambah >= MAKS_TAMBAH) {
    Serial.println(F("Jatah tambah waktu malam ini sudah habis."));
    bip(DURASI_BIP_MS);
    delay(200);
    bip(DURASI_BIP_MS);  // bip ganda = ditolak
    return;
  }
  jumlahTambah++;
  if (menitSekarang < batasMatiMenit) {
    batasMatiMenit += TAMBAH_MENIT;      // TV masih menyala: batas mundur 15 menit
  } else {
    batasMatiMenit = menitSekarang + TAMBAH_MENIT;  // TV sudah mati: nyala lagi 15 menit
  }
  sudahBipMati = false;
  menitPeringatanTerakhir = -1;
  bip(DURASI_BIP_PANJANG_MS);            // bip panjang = diterima
  Serial.printf("Tambah waktu ke-%d, batas mati sekarang %s\n",
                jumlahTambah, formatJamMenit(batasMatiMenit).c_str());
}

void bacaTombol(int menitSekarang) {
  bool bacaan = digitalRead(PIN_TOMBOL);
  if (bacaan != tombolTerakhir) {
    waktuBerubahTombol = millis();
    tombolTerakhir = bacaan;
  }
  if (millis() - waktuBerubahTombol > DEBOUNCE_MS && bacaan != tombolStabil) {
    tombolStabil = bacaan;
    if (tombolStabil == LOW) {           // tombol ditekan (ke GND)
      tanganiTombol(menitSekarang);
    }
  }
}

// LCD baris 1: jam + status TV. Baris 2: sisa waktu / info berikutnya.
void perbaruiLcd(const DateTime &now, int menitSekarang, bool bolehNyala) {
  char baris1[17];
  snprintf(baris1, sizeof(baris1), "%02d:%02d:%02d TV:%s",
           now.hour(), now.minute(), now.second(),
           relayNyala ? "ON " : "OFF");
  lcd.setCursor(0, 0);
  lcd.print(baris1);

  char baris2[17];
  if (bolehNyala) {
    int sisa = batasMatiMenit - menitSekarang;
    snprintf(baris2, sizeof(baris2), "Sisa %02d:%02d  +%dx",
             sisa / 60, sisa % 60, jumlahTambah);
  } else if (menitSekarang < JAM_BOLEH_NYALA * 60) {
    snprintf(baris2, sizeof(baris2), "Nyala lagi %02d:00", JAM_BOLEH_NYALA);
  } else {
    snprintf(baris2, sizeof(baris2), "Mati s.d. %02d:00", JAM_BOLEH_NYALA);
  }
  lcd.setCursor(0, 1);
  lcd.print(baris2);
}

// ===================== SETUP & LOOP =====================
void setup() {
  Serial.begin(115200);

  // Keselamatan dulu: relay OFF sebelum apa pun, supaya TV tidak
  // menyala sesaat saat alat baru dinyalakan di luar jam boleh.
  pinMode(PIN_RELAY, OUTPUT);
  setRelay(false);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_TOMBOL, INPUT_PULLUP);

  Wire.begin(PIN_SDA, PIN_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("TV Jam 9 Malam");
  lcd.setCursor(0, 1);
  lcd.print("Memulai...");

  if (!rtc.begin()) {
    // Tanpa jam yang benar alat tidak boleh menebak: relay tetap OFF.
    Serial.println(F("RTC DS3231 tidak ditemukan! Relay tetap OFF."));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("RTC TIDAK ADA!");
    lcd.setCursor(0, 1);
    lcd.print("Periksa kabel");
    while (true) {
      bip(DURASI_BIP_MS);
      delay(1000);
    }
  }

  if (rtc.lostPower()) {
    // Baterai CR2032 habis / RTC baru: set ke waktu compile sketch.
    // Setelah itu atur ulang jam yang benar lalu upload ulang bila perlu.
    Serial.println(F("RTC kehilangan daya, jam diset ke waktu compile."));
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  Serial.println(F("TV Mati Sendiri Jam 9 Malam siap."));
  Serial.printf("Boleh menyala %02d:00-%s, peringatan %d menit sebelumnya.\n",
                JAM_BOLEH_NYALA, formatJamMenit(batasMatiMenit).c_str(),
                PERINGATAN_MENIT);
}

void loop() {
  DateTime now = rtc.now();
  resetHarianBilaPerlu(now);

  int menitSekarang = now.hour() * 60 + now.minute();
  bool bolehNyala = menitSekarang >= JAM_BOLEH_NYALA * 60 &&
                    menitSekarang < batasMatiMenit;

  bacaTombol(menitSekarang);
  // Tombol bisa mengubah batas, jadi hitung ulang setelah membacanya.
  bolehNyala = menitSekarang >= JAM_BOLEH_NYALA * 60 &&
               menitSekarang < batasMatiMenit;

  if (bolehNyala != relayNyala) {
    setRelay(bolehNyala);
    Serial.printf("%02d:%02d Relay %s\n", now.hour(), now.minute(),
                  bolehNyala ? "ON (TV dapat listrik)" : "OFF (TV diputus)");
    if (!bolehNyala && menitSekarang >= batasMatiMenit && !sudahBipMati) {
      bip(DURASI_BIP_PANJANG_MS);        // tanda TV diputus
      sudahBipMati = true;
    }
  }

  // Peringatan: bip pendek sekali tiap menit pada 5 menit terakhir.
  if (bolehNyala) {
    int sisaMenit = batasMatiMenit - menitSekarang;
    if (sisaMenit <= PERINGATAN_MENIT && sisaMenit > 0 &&
        menitPeringatanTerakhir != menitSekarang) {
      menitPeringatanTerakhir = menitSekarang;
      bip(DURASI_BIP_MS);
      Serial.printf("Peringatan: TV mati %d menit lagi.\n", sisaMenit);
    }
  }

  if (millis() - waktuLcdTerakhir >= INTERVAL_LCD_MS) {
    waktuLcdTerakhir = millis();
    perbaruiLcd(now, menitSekarang, bolehNyala);
  }

  delay(50);
}
