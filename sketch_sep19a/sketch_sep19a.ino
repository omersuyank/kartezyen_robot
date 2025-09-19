// ----------------------
// 3 Eksen Kartezyen: 1=Y, 2=X, 3=Z
// A4988 Step Motorlar + Kayit/Oynatma (10 ms tick) + Ivmelenme (min gecikmede ramp)
// ----------------------

#include <Arduino.h>
#include <math.h>
#include <stdint.h>

// --- Pinler ---
// 1: Y ekseni
#define PUL1 2
#define DIR1 3
#define ENA1 4
// 2: X ekseni
#define PUL2 5
#define DIR2 6
#define ENA2 7
// 3: Z ekseni
#define PUL3 8
#define DIR3 9
#define ENA3 10

// ----- Hız ve durum -----
int stepDelay = 600;                 // µs: küçüldükçe hız artar
const int STEP_DELAY_MIN = 150;      // en hızlı
const int STEP_DELAY_MAX = 4000;     // en yavaş

int   aktifMotor = 0;                // 1..3
int   motorState[4]    = {0,0,0,0};  // 0=dur, 1=ileri, 2=geri
long  motorSteps[4]    = {0,0,0,0};
long  baslangicKonum[4]= {0,0,0,0};

float adimAcisi    = 1.8;   // 200 step/rev -> 1.8°
int   adimSayisiTur= 200;

// -------------------------------------------------------------------
//                         KAYIT / OYNATMA
// -------------------------------------------------------------------
const uint16_t TICK_MS = 10;   // zaman çözünürlüğü 10 ms

enum EventType : uint8_t {
  EVT_STEP_STATE = 1  // value: 0=dur,1=ileri,2=geri (motor 1..3)
};

// 6 bayt/event
struct EventRec {
  uint16_t t_ticks;   // (ms / TICK_MS)
  uint8_t  type;      // EventType
  uint8_t  motor;     // 1..3
  int16_t  value;     // state
};

const uint16_t MAX_EVENTS = 800; // ≈ 4.8 KB
EventRec  events[MAX_EVENTS];
uint16_t  evCount       = 0;

bool      isRecording   = false;
bool      isPlaying     = false;
bool      loopPlay      = false;
bool      isReversePlay = false;  // Ters oynatma modu

uint32_t  recStartMs    = 0;
uint32_t  playStartMs   = 0;
uint16_t  playIndex     = 0;

uint32_t nowMs() { return (uint32_t)millis(); }
void clearRecording() { evCount = 0; }

// Tüm motorları durdurma
void stopAllMotors() {
  for (int m = 1; m <= 3; m++) {
    motorState[m] = 0;
  }
  Serial.println(F("[STOP] Tum eksenler durduruldu"));
}

void startRecording() {
  stopAllMotors();
  clearRecording();
  isRecording = true;
  recStartMs = nowMs();
  Serial.println(F("[REC] Kayit basladi - Tum eksenler durduruldu"));
}

void stopRecording() {
  stopAllMotors();
  isRecording = false;
  Serial.print(F("[REC] Kayit durdu. Toplam event: "));
  Serial.println(evCount);
}

void startPlayback() {
  if (evCount == 0) { Serial.println(F("[PLAY] Kayit yok")); return; }
  stopAllMotors();
  isPlaying   = true;
  isReversePlay = false;
  playIndex   = 0;
  playStartMs = nowMs();
  Serial.println(F("[PLAY] Oynatma basladi"));
}

void startReversePlayback() {
  if (evCount == 0) { Serial.println(F("[REVERSE] Kayit yok")); return; }
  stopAllMotors();
  isPlaying   = true;
  isReversePlay = true;
  playIndex   = evCount - 1;
  playStartMs = nowMs();
  uint16_t totalTime = events[evCount-1].t_ticks;
  Serial.print(F("[REVERSE] Ters oynatma basladi - Toplam sure: "));
  Serial.print(totalTime * TICK_MS);
  Serial.println(F(" ms"));
}

void stopPlayback() {
  stopAllMotors();
  isPlaying = false;
  isReversePlay = false;
  Serial.println(F("[PLAY] Oynatma durdu"));
}

void recordEvent(uint8_t type, uint8_t motor, int16_t value) {
  if (!isRecording) return;
  if (evCount >= MAX_EVENTS) {
    Serial.println(F("[REC] Dolu! Kayit durdu."));
    isRecording = false;
    return;
  }
  uint16_t t = (uint16_t)((nowMs() - recStartMs) / TICK_MS);
  events[evCount++] = { t, type, motor, value };
}

// -------------------------------------------------------------------
//                          İVMELENME (RAMP)
// -------------------------------------------------------------------
const uint16_t ACCEL_TIME_MS       = 4000;   // 4 sn’de hedef hıza
const int      RAMP_START_DELAY_US = 4000;   // rampanın başında µs

unsigned long rampStartMs[4] = {0,0,0,0};
bool          ramping[4]     = {false,false,false,false};
int           curDelayUs[4]  = {0,0,0,0};

void beginRampIfNeeded(int m) {
  if (m < 1 || m > 3) return;
  if (stepDelay == STEP_DELAY_MIN) {
    ramping[m]     = true;
    rampStartMs[m] = nowMs();
    curDelayUs[m]  = RAMP_START_DELAY_US;
  } else {
    ramping[m]     = false;
    curDelayUs[m]  = stepDelay;
  }
}

void stopRamp(int m) {
  if (m < 1 || m > 3) return;
  ramping[m]    = false;
  curDelayUs[m] = stepDelay;
}

int effectiveDelayUs(int m) {
  if (m < 1 || m > 3) return stepDelay;

  if (ramping[m]) {
    unsigned long el = nowMs() - rampStartMs[m];
    if (el >= ACCEL_TIME_MS) {
      ramping[m]    = false;
      curDelayUs[m] = STEP_DELAY_MIN;
    } else {
      long start  = RAMP_START_DELAY_US;
      long target = STEP_DELAY_MIN;
      long val = start + (long)((target - start) * (float)el / (float)ACCEL_TIME_MS);
      if (val < STEP_DELAY_MIN) val = STEP_DELAY_MIN;
      curDelayUs[m] = (int)val;
    }
  } else {
    curDelayUs[m] = stepDelay;
  }
  return curDelayUs[m];
}

// -------------------------------------------------------------------
//                          Yardımcılar
// -------------------------------------------------------------------
float hesaplaAci(long steps) {
  float turns = fmod((double)steps, (double)adimSayisiTur);
  float aci = turns * adimAcisi;
  if (aci < 0) aci += 360.0;
  return aci;
}

void yazdirAciStepMotor(int m) {
  float baslangicAci = hesaplaAci(baslangicKonum[m]);
  float bitisAci     = hesaplaAci(motorSteps[m]);
  Serial.print("Eksen "); Serial.print(m);
  Serial.print(" durdu | Baslangic: ");
  Serial.print(baslangicAci, 2);
  Serial.print("°  Bitis: ");
  Serial.print(bitisAci, 2);
  Serial.println("°");
}

// -------------------------------------------------------------------
//                               SETUP
// -------------------------------------------------------------------
void setup() {
  pinMode(PUL1, OUTPUT); pinMode(DIR1, OUTPUT); pinMode(ENA1, OUTPUT);
  pinMode(PUL2, OUTPUT); pinMode(DIR2, OUTPUT); pinMode(ENA2, OUTPUT);
  pinMode(PUL3, OUTPUT); pinMode(DIR3, OUTPUT); pinMode(ENA3, OUTPUT);

  // A4988'ler için enable aktif (LOW aktif varsayımıyla)
  digitalWrite(ENA1, LOW);
  digitalWrite(ENA2, LOW);
  digitalWrite(ENA3, LOW);

  Serial.begin(9600);
  Serial.println(F("Eksen sec (1=Y, 2=X, 3=Z)."));
  Serial.println(F("Hareket: d=ileri, a=geri, w=dur"));
  Serial.println(F("Kayit/Oynatma: R=rec baslat, T=rec durdur, P=play, Q=ters play, S=play dur, L=loop, V=bilgi"));
  Serial.println(F("Hiz: Z#### (us)  [min=0150, max=4000]  Ornek: Z0200, Z1800"));
}

// -------------------------------------------------------------------
//                               LOOP
// -------------------------------------------------------------------
void playbackTick() {
  if (!isPlaying || evCount == 0) return;

  uint16_t elapsed = (uint16_t)((nowMs() - playStartMs) / TICK_MS);

  if (!isReversePlay) {
    // Normal oynatma
    while (playIndex < evCount && events[playIndex].t_ticks <= elapsed) {
      EventRec &e = events[playIndex];

      if (e.type == EVT_STEP_STATE && e.motor >= 1 && e.motor <= 3) {
        motorState[e.motor] = e.value; // 0/1/2
        if (e.value != 0) {
          baslangicKonum[e.motor] = motorSteps[e.motor];
          beginRampIfNeeded(e.motor);
        } else {
          stopRamp(e.motor);
        }
        Serial.print(F("[PLAY] Eksen ")); Serial.print(e.motor);
        if (e.value==0) Serial.println(F(" DUR"));
        else if (e.value==1) Serial.println(F(" ILERI"));
        else if (e.value==2) Serial.println(F(" GERI"));
      }
      playIndex++;
    }

    if (playIndex >= evCount) {
      if (loopPlay) {
        playIndex   = 0;
        playStartMs = nowMs();
        Serial.println(F("[PLAY] Loop -> basa dondu"));
      } else {
        stopPlayback();
      }
    }
  } else {
    // Ters oynatma
    uint16_t totalTime = events[evCount-1].t_ticks;
    uint16_t reverseElapsed = totalTime - elapsed;

    for (int i = evCount - 1; i >= 0; i--) {
      EventRec &e = events[i];
      if (e.t_ticks >= reverseElapsed) {
        if (i >= (int)playIndex) {
          if (e.type == EVT_STEP_STATE && e.motor >= 1 && e.motor <= 3) {
            int reverseValue = e.value;
            if (e.value == 1) reverseValue = 2;      // ileri -> geri
            else if (e.value == 2) reverseValue = 1; // geri -> ileri

            motorState[e.motor] = reverseValue;
            if (reverseValue != 0) {
              baslangicKonum[e.motor] = motorSteps[e.motor];
              beginRampIfNeeded(e.motor);
            } else {
              stopRamp(e.motor);
            }
            Serial.print(F("[REVERSE] Eksen ")); Serial.print(e.motor);
            Serial.print(F(" t=")); Serial.print(e.t_ticks);
            Serial.print(F(" revElapsed=")); Serial.print(reverseElapsed);
            if (reverseValue==0) Serial.println(F(" DUR"));
            else if (reverseValue==1) Serial.println(F(" ILERI"));
            else if (reverseValue==2) Serial.println(F(" GERI"));
          }
          playIndex = i;
        }
      } else {
        break;
      }
    }

    if (elapsed >= totalTime) {
      if (loopPlay) {
        playIndex   = evCount - 1;
        playStartMs = nowMs();
        Serial.println(F("[REVERSE] Loop -> basa dondu"));
      } else {
        stopPlayback();
      }
    }
  }
}

void loop() {
  static bool zReading = false;
  static uint8_t zIdx = 0;
  static char zBuf[5]; // 4 digit + '\0'

  if (Serial.available() > 0) {
    char komut = Serial.read();

    // Hız (stepDelay) komutu okuma: 'Z' + 4 hane
    if (zReading) {
      if (komut >= '0' && komut <= '9' && zIdx < 4) {
        zBuf[zIdx++] = komut;
        if (zIdx == 4) {
          zBuf[4] = '\0';
          int val = atoi(zBuf);
          if (val < STEP_DELAY_MIN) val = STEP_DELAY_MIN;
          if (val > STEP_DELAY_MAX) val = STEP_DELAY_MAX;
          stepDelay = val;
          Serial.print(F("[SPEED] stepDelay(us)="));
          Serial.println(stepDelay);

          // En hızlı modda rampayı anında başlat
          if (stepDelay == STEP_DELAY_MIN) {
            for (int m = 1; m <= 3; ++m) {
              if (motorState[m] == 1 || motorState[m] == 2) {
                beginRampIfNeeded(m);
              }
            }
          } else {
            // değilse rampayı kapat
            for (int m = 1; m <= 3; ++m) {
              if (motorState[m] == 1 || motorState[m] == 2) {
                stopRamp(m);
              }
            }
          }

          zReading = false;
          zIdx = 0;
        }
      } else {
        zReading = false;
        zIdx = 0;
      }
      return;
    }

    // Yeni hız komutu başlangıcı
    if (komut == 'Z') {
      zReading = true;
      zIdx = 0;
      return;
    }

    // Kayıt/Oynatma
    if      (komut == 'R') startRecording();
    else if (komut == 'T') stopRecording();
    else if (komut == 'P') startPlayback();
    else if (komut == 'Q') startReversePlayback();
    else if (komut == 'S') stopPlayback();
    else if (komut == 'L') { loopPlay = !loopPlay; Serial.print(F("Loop: ")); Serial.println(loopPlay ? F("ACIK") : F("KAPALI")); }
    else if (komut == 'V') { Serial.print(F("Event sayisi: ")); Serial.println(evCount); }

    // Eksen seçimi
    else if (komut >= '1' && komut <= '3') {
      aktifMotor = komut - '0';
      const char* axisName = (aktifMotor==1) ? "Y" : (aktifMotor==2) ? "X" : "Z";
      Serial.print("Eksen "); Serial.print(axisName); Serial.print(" ("); Serial.print(aktifMotor); Serial.println(") secildi");
      Serial.print("Anlik Aci (step->deg): ");
      Serial.print(hesaplaAci(motorSteps[aktifMotor]), 2);
      Serial.println("°");
    }
    else {
      // Hareket komutları (yalnızca 1..3)
      if (aktifMotor >= 1 && aktifMotor <= 3) {
        if (komut == 'd') {
          motorState[aktifMotor] = 1;  // ileri
          baslangicKonum[aktifMotor] = motorSteps[aktifMotor];
          beginRampIfNeeded(aktifMotor);
          Serial.print("Eksen "); Serial.print(aktifMotor); Serial.println(" ileri donuyor");
          recordEvent(EVT_STEP_STATE, (uint8_t)aktifMotor, 1);
        } else if (komut == 'a') {
          motorState[aktifMotor] = 2;  // geri
          baslangicKonum[aktifMotor] = motorSteps[aktifMotor];
          beginRampIfNeeded(aktifMotor);
          Serial.print("Eksen "); Serial.print(aktifMotor); Serial.println(" geri donuyor");
          recordEvent(EVT_STEP_STATE, (uint8_t)aktifMotor, 2);
        } else if (komut == 'w') {
          motorState[aktifMotor] = 0;  // dur
          stopRamp(aktifMotor);
          yazdirAciStepMotor(aktifMotor);
          recordEvent(EVT_STEP_STATE, (uint8_t)aktifMotor, 0);
        }
      }
    }
  }

  // Oynatma uygulayıcı
  playbackTick();

  // Step motor sürüş (blocking mikro-saniye darbeli)
  motorKontrol(1, PUL1, DIR1);
  motorKontrol(2, PUL2, DIR2);
  motorKontrol(3, PUL3, DIR3);
}

// -------------------------------------------------------------------
// Step motor sürüşü (1–3) - basit, blocking darbe üretir
// -------------------------------------------------------------------
void motorKontrol(int motorNum, int pulPin, int dirPin) {
  int dly = effectiveDelayUs(motorNum);

  if (motorState[motorNum] == 1) {        // ileri
    digitalWrite(dirPin, HIGH);
    digitalWrite(pulPin, HIGH);
    delayMicroseconds(dly);
    digitalWrite(pulPin, LOW);
    delayMicroseconds(dly);
    motorSteps[motorNum]++;
  }
  else if (motorState[motorNum] == 2) {   // geri
    digitalWrite(dirPin, LOW);
    digitalWrite(pulPin, HIGH);
    delayMicroseconds(dly);
    digitalWrite(pulPin, LOW);
    delayMicroseconds(dly);
    motorSteps[motorNum]--;
  }
}
