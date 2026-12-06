#include <Adafruit_TinyUSB.h>
#include <MIDI.h>

// ---------- Matriz de botones ----------
const uint8_t ROW_PINS[4] = {2, 3, 4, 5};
const uint8_t COL_PINS[5] = {6, 7, 8, 9, 10};
const uint8_t N_ROWS_ACTIVE = 2;   // fila 0 (GP2) = CH1, fila 1 (GP3) = CH2
const uint8_t N_COLS = 5;

// ---------- Encoder de navegación (KY-040) ----------
const uint8_t ENC_CLK = 18, ENC_DT = 19, ENC_SW = 20;
const uint8_t CC_BROWSE        = 2;
const uint8_t NOTE_BROWSE_PUSH = 48;
const int8_t  ENC_STEPS  = 4;       // transiciones por clic (si salta de a 2, probá 2)
const bool    ENC_INVERT = false;   // poner true si el sentido queda al revés

// tabla indexada por (estado_anterior << 2) | estado_actual, con estado = (CLK << 1) | DT
const int8_t ENC_TABLE[16] = { 0, 1,-1, 0,
                              -1, 0, 0, 1,
                               1, 0, 0,-1,
                               0,-1, 1, 0 };
uint8_t  encPrev = 0;
int8_t   encAcc  = 0;
bool     swState = false, swLastRaw = false;
uint32_t swT = 0;

// ---------- Crossfader (directo, sin mux todavía) ----------
const uint8_t XFADER_PIN = 26;
const uint8_t CC_XFADER  = 1;
const float   ALPHA      = 0.2f;

// ---------- LEDs (74HC595, aún no construidos) ----------
#define USE_LED_SR 0                    // poner en 1 cuando estén los 595
const uint8_t SR_DATA = 11, SR_CLK = 12, SR_LATCH = 13;
uint32_t ledBits = 0;

const uint16_t DEBOUNCE_MS = 20;

Adafruit_USBD_MIDI usb_midi;
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usb_midi, MIDI);

// ---------- Notas MIDI (iguales en ambos decks) ----------
const uint8_t NOTE_PLAY = 36, NOTE_LOAD = 37, NOTE_SYNC = 38;
const uint8_t NOTE_HC1  = 39, NOTE_HC2  = 40;

// ---------- Tabla de botones ----------
struct Btn {
  uint8_t  row, col;
  uint8_t  note;      // nota MIDI
  uint8_t  midiCh;    // 1 = deck 1, 2 = deck 2
  int8_t   led;       // bit del 595 (-1 = sin LED)
  bool     state;     // true = presionado (estable)
  bool     lastRaw;
  uint32_t t;
};

Btn btns[] = {
  // fila 0 = CH1
  {0, 0, NOTE_PLAY, 1,  0, false, false, 0},
  {0, 1, NOTE_LOAD, 1, -1, false, false, 0},
  {0, 2, NOTE_SYNC, 1,  1, false, false, 0},
  {0, 3, NOTE_HC1,  1,  2, false, false, 0},
  {0, 4, NOTE_HC2,  1,  3, false, false, 0},
  // fila 1 = CH2
  {1, 0, NOTE_PLAY, 2, 10, false, false, 0},
  {1, 1, NOTE_LOAD, 2, -1, false, false, 0},
  {1, 2, NOTE_SYNC, 2, 11, false, false, 0},
  {1, 3, NOTE_HC1,  2, 12, false, false, 0},
  {1, 4, NOTE_HC2,  2, 13, false, false, 0},
};
const uint8_t N_BTNS = sizeof(btns) / sizeof(btns[0]);

bool raw[4][5];

// ---------- Crossfader ----------
float   adcFiltered = 0;
uint8_t lastCC      = 255;

// ---------- LEDs ----------
void writeLeds() {
#if USE_LED_SR
  digitalWrite(SR_LATCH, LOW);
  for (int i = 2; i >= 0; i--)
    shiftOut(SR_DATA, SR_CLK, MSBFIRST, (ledBits >> (8 * i)) & 0xFF);
  digitalWrite(SR_LATCH, HIGH);
#endif
  // Mientras no haya 595: el LED de la placa se enciende si cualquier deck está en play
  bool anyPlay = (ledBits & ((1UL << 0) | (1UL << 10))) != 0;
  digitalWrite(LED_BUILTIN, anyPlay ? HIGH : LOW);
}

void setLedByNote(uint8_t ch, uint8_t note, bool on) {
  for (uint8_t i = 0; i < N_BTNS; i++) {
    if (btns[i].note == note && btns[i].midiCh == ch && btns[i].led >= 0) {
      if (on) ledBits |=  (1UL << btns[i].led);
      else    ledBits &= ~(1UL << btns[i].led);
      writeLeds();
    }
  }
}

// Feedback desde Mixxx
void onNoteOn(byte ch, byte note, byte vel)  { setLedByNote(ch, note, vel > 0); }
void onNoteOff(byte ch, byte note, byte vel) { setLedByNote(ch, note, false); }

// ---------- Matriz ----------
void scanMatrix() {
  for (uint8_t r = 0; r < N_ROWS_ACTIVE; r++) {
    pinMode(ROW_PINS[r], OUTPUT);
    digitalWrite(ROW_PINS[r], LOW);
    delayMicroseconds(10);
    for (uint8_t c = 0; c < N_COLS; c++)
      raw[r][c] = (digitalRead(COL_PINS[c]) == LOW);
    pinMode(ROW_PINS[r], INPUT);       // alta impedancia entre filas
  }
}

void updateButtons() {
  uint32_t now = millis();
  for (uint8_t i = 0; i < N_BTNS; i++) {
    Btn &b = btns[i];
    bool r = raw[b.row][b.col];
    if (r != b.lastRaw) { b.lastRaw = r; b.t = now; }
    if ((now - b.t) >= DEBOUNCE_MS && r != b.state) {
      b.state = r;
      MIDI.sendNoteOn(b.note, r ? 127 : 0, b.midiCh);
    }
  }
}

void updateCrossfader() {
  adcFiltered += ALPHA * (analogRead(XFADER_PIN) - adcFiltered);
  uint8_t cc = (uint8_t)(adcFiltered * 127.0f / 4095.0f + 0.5f);
  if (cc != lastCC) {
    MIDI.sendControlChange(CC_XFADER, cc, 1);
    lastCC = cc;
  }
}

void updateEncoder() {
  uint8_t cur = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);
  if (cur != encPrev) {
    encAcc += ENC_TABLE[(encPrev << 2) | cur];
    encPrev = cur;
    if (encAcc >= ENC_STEPS || encAcc <= -ENC_STEPS) {
      int8_t dir = (encAcc > 0) ? 1 : -1;
      encAcc = 0;
      if (ENC_INVERT) dir = -dir;
      MIDI.sendControlChange(CC_BROWSE, dir > 0 ? 1 : 127, 1);
    }
    if (cur == 3) encAcc = 0;   // en reposo, resincroniza
  }
}

void updateEncButton() {
  uint32_t now = millis();
  bool r = (digitalRead(ENC_SW) == LOW);
  if (r != swLastRaw) { swLastRaw = r; swT = now; }
  if ((now - swT) >= DEBOUNCE_MS && r != swState) {
    swState = r;
    MIDI.sendNoteOn(NOTE_BROWSE_PUSH, r ? 127 : 0, 1);
  }
}

void setup() {
  usb_midi.setStringDescriptor("DJ Pico Controller");
  MIDI.begin(MIDI_CHANNEL_OMNI);
  MIDI.turnThruOff();
  MIDI.setHandleNoteOn(onNoteOn);
  MIDI.setHandleNoteOff(onNoteOff);

  for (uint8_t c = 0; c < N_COLS; c++) pinMode(COL_PINS[c], INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
#if USE_LED_SR
  pinMode(SR_DATA, OUTPUT); pinMode(SR_CLK, OUTPUT); pinMode(SR_LATCH, OUTPUT);
#endif
  writeLeds();

  analogReadResolution(12);
  adcFiltered = analogRead(XFADER_PIN);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT,  INPUT_PULLUP);
  pinMode(ENC_SW,  INPUT_PULLUP);
  encPrev = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);

  while (!TinyUSBDevice.mounted()) delay(1);
}

void loop() {
  MIDI.read();
  scanMatrix();
  updateButtons();
  updateCrossfader();
  updateEncoder();
  updateEncButton();
}