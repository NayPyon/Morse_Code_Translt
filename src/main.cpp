#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// Inisialisasi LCD I2C (Alamat 0x27, 16 kolom, 2 baris)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Definisi Pin Input & Output
const int pinMorseBtn = 2;  // Input Digital 1: Tombol Ketuk Morse
const int pinClearBtn = 3;  // Input Digital 2: Tombol Reset Layar
const int pinLedReady = 6;  // Output Digital 1: LED Hijau (Siap huruf baru / Spasi tercatat)
const int pinLedDash  = 7;  // Output Digital 2: LED Biru (Durasi sudah mencapai GARIS '-')
const int pinLedDot   = 8;  // Output Digital 3: LED Kuning (Durasi masih TITIK '.')
const int pinBuzzer   = 9;  // Output PWM/Tone: Indikator Audio Morse

// Parameter Waktu (dalam milidetik)
const unsigned long debounceDelay = 30;
const unsigned long batasTitik    = 450;   // < 450ms = LED Kuning (Titik) | >= 450ms = LED Biru (Garis)
const unsigned long jedaHuruf     = 1800;  // Diam 1.8 detik = Kunci & terjemahkan huruf (LED Hijau menyala)
const unsigned long jedaSpasi     = 4000;  // Diam 4.0 detik = Tambah spasi kata (LED Hijau berkedip 1x)

// Variabel State Machine
unsigned long waktuTekan = 0;
unsigned long waktuLepas = 0;
unsigned long waktuDebounceClear = 0;

bool sedangDitekan = false;
bool modeGarisAktif = false;
bool spasiSudahDitambah = true;

String kodeMorseSaatIni = "";
String hasilTeks = "";

// Tabel Lookup Sandi Morse (A-Z dan 0-9)
const char* tabelMorse[] = {
  ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..",     // A-I
  ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.",    // J-R
  "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",           // S-Z
  "-----", ".----", "..---", "...--", "....-",                        // 0-4
  ".....", "-....", "--...", "---..", "----."                         // 5-9
};

const char tabelKarakter[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

char terjemahkanMorse(String kode) {
  for (int i = 0; i < 36; i++) {
    if (kode == tabelMorse[i]) {
      return tabelKarakter[i];
    }
  }
  return '?';
}

void updateTampilanLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Kode: ");
  lcd.print(kodeMorseSaatIni);

  lcd.setCursor(0, 1);
  if (hasilTeks.length() > 16) {
    lcd.print(hasilTeks.substring(hasilTeks.length() - 16));
  } else {
    lcd.print(hasilTeks);
  }
}

void setup() {
  pinMode(pinMorseBtn, INPUT_PULLUP);
  pinMode(pinClearBtn, INPUT_PULLUP);
  pinMode(pinLedReady, OUTPUT);
  pinMode(pinLedDash, OUTPUT);
  pinMode(pinLedDot, OUTPUT);
  pinMode(pinBuzzer, OUTPUT);

  Wire.begin();
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("MORSE TRANSLATOR");
  lcd.setCursor(0, 1);
  lcd.print("Siap Mengetik...");
  delay(1500);

  digitalWrite(pinLedReady, HIGH); // LED Hijau menyala menandakan sistem siap menerima huruf pertama
  updateTampilanLCD();
}

void loop() {
  unsigned long sekarang = millis();
  bool statusTombolMorse = (digitalRead(pinMorseBtn) == LOW);

  // 1. Cek Tombol Clear (Reset Layar)
  if (digitalRead(pinClearBtn) == LOW && (sekarang - waktuDebounceClear > 300)) {
    waktuDebounceClear = sekarang;
    kodeMorseSaatIni = "";
    hasilTeks = "";
    spasiSudahDitambah = true;
    sedangDitekan = false;
    modeGarisAktif = false;

    digitalWrite(pinLedDot, LOW);
    digitalWrite(pinLedDash, LOW);
    digitalWrite(pinLedReady, HIGH);
    noTone(pinBuzzer);
    updateTampilanLCD();
  }

  // 2. Saat Tombol Mulai Ditekan (Falling Edge) -> Masuk Mode TITIK (LED Kuning)
  if (statusTombolMorse && !sedangDitekan && (sekarang - waktuLepas > debounceDelay)) {
    sedangDitekan = true;
    modeGarisAktif = false;
    waktuTekan = sekarang;

    digitalWrite(pinLedReady, LOW); // Matikan indikator siap
    digitalWrite(pinLedDot, HIGH);  // Nyalakan LED Kuning (Indikator Titik)
    digitalWrite(pinLedDash, LOW);
    tone(pinBuzzer, 700);           // Nada 700Hz untuk Titik
  }

  // 3. Saat Tombol Sedang Ditahan -> Cek Transisi dari TITIK ke GARIS (LED Biru)
  if (sedangDitekan && !modeGarisAktif) {
    if (sekarang - waktuTekan >= batasTitik) {
      modeGarisAktif = true;
      digitalWrite(pinLedDot, LOW);   // Matikan LED Kuning
      digitalWrite(pinLedDash, HIGH); // Nyalakan LED Biru (Indikator Garis!)
      tone(pinBuzzer, 1000);          // Naikkan nada ke 1000Hz sebagai tanda sudah masuk Garis
    }
  }

  // 4. Saat Tombol Dilepas (Rising Edge) -> Simpan Simbol Sesuai LED yang Menyala
  if (!statusTombolMorse && sedangDitekan && (sekarang - waktuTekan > debounceDelay)) {
    sedangDitekan = false;
    waktuLepas = sekarang;

    digitalWrite(pinLedDot, LOW);
    digitalWrite(pinLedDash, LOW);
    noTone(pinBuzzer);

    if (!modeGarisAktif) {
      kodeMorseSaatIni += ".";
    } else {
      kodeMorseSaatIni += "-";
    }
    spasiSudahDitambah = false;
    updateTampilanLCD();
  }

  // 5. Deteksi Jeda Antar Huruf -> Terjemahkan & Nyalakan LED Hijau
  if (!sedangDitekan && kodeMorseSaatIni.length() > 0) {
    if (sekarang - waktuLepas >= jedaHuruf) {
      char huruf = terjemahkanMorse(kodeMorseSaatIni);
      hasilTeks += huruf;
      kodeMorseSaatIni = "";
      digitalWrite(pinLedReady, HIGH); // LED Hijau menyala: Huruf terkunci, siap huruf baru!
      updateTampilanLCD();
    }
  }

  // 6. Deteksi Jeda Antar Kata -> Tambah Spasi & Kedipkan LED Hijau
  if (!sedangDitekan && kodeMorseSaatIni.length() == 0 && !spasiSudahDitambah) {
    if (sekarang - waktuLepas >= jedaSpasi) {
      hasilTeks += " ";
      spasiSudahDitambah = true;
      
      // Kedipkan LED Hijau 1x sebagai konfirmasi visual spasi ditambahkan
      digitalWrite(pinLedReady, LOW);
      delay(150);
      digitalWrite(pinLedReady, HIGH);
      
      updateTampilanLCD();
    }
  }
}