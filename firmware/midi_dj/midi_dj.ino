#include <Adafruit_TinyUSB.h>
#include <MIDI.h>

// ---------- Pines ----------
const uint8_t BTN_PINS[2]  = {2, 4};   // Play CH1, CH2
const uint8_t LED_PINS[2]  = {3, 5};
//const uint8_t XFADER_PIN   = 26;       // ADC0

// ---------- Mapa MIDI (canal 1) ----------
const uint8_t MIDI_CH      = 1;
const uint8_t NOTE_PLAY[2] = {36, 37}; // CH1 = C2, CH2 = C#2
//const uint8_t CC_XFADER    = 1;

// ---------- Parámetros ----------
const uint16_t DEBOUNCE_MS = 20;
const float    ALPHA       = 0.2f;     // filtro exponencial del ADC

Adafruit_USBD_MIDI usb_midi;
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usb_midi, MIDI);

bool     btnState[2]     = {false, false};  // true = presionado (estable)
bool     btnLastRaw[2]   = {false, false};
uint32_t btnChangeTime[2] = {0, 0};

float   adcFiltered = 0;
uint8_t lastCC      = 255;

// ---- Feedback desde Mixxx: encender/apagar LEDs ----
void setLed(uint8_t note, bool on) {
  for (int i = 0; i < 2; i++)
    if (note == NOTE_PLAY[i]) digitalWrite(LED_PINS[i], on ? HIGH : LOW);
}
void onNoteOn(byte ch, byte note, byte vel)  { setLed(note, vel > 0); }
void onNoteOff(byte ch, byte note, byte vel) { setLed(note, false); }

void setup() {
  usb_midi.setStringDescriptor("DJ Pico Controller");
  MIDI.begin(MIDI_CHANNEL_OMNI);
  MIDI.turnThruOff();
  MIDI.setHandleNoteOn(onNoteOn);
  MIDI.setHandleNoteOff(onNoteOff);

  for (int i = 0; i < 2; i++) {
    pinMode(BTN_PINS[i], INPUT_PULLUP);
    pinMode(LED_PINS[i], OUTPUT);
    digitalWrite(LED_PINS[i], LOW);
  }
  //analogReadResolution(12);
  //adcFiltered = analogRead(XFADER_PIN);

  while (!TinyUSBDevice.mounted()) delay(1);
}

void loop() {
  MIDI.read();   // procesa mensajes entrantes (LEDs)

  // ---- Botones con antirrebote ----
  uint32_t now = millis();
  for (int i = 0; i < 2; i++) {
  bool raw = (digitalRead(BTN_PINS[i]) == LOW);
    if (raw != btnLastRaw[i]) { btnLastRaw[i] = raw; btnChangeTime[i] = now; }
    if ((now - btnChangeTime[i]) >= DEBOUNCE_MS && raw != btnState[i]) {
      btnState[i] = raw;
      MIDI.sendNoteOn(NOTE_PLAY[i], raw ? 127 : 0, MIDI_CH);
    }
  }

  // ---- Crossfader ----
  //adcFiltered += ALPHA * (analogRead(XFADER_PIN) - adcFiltered);
  //uint8_t cc = (uint8_t)(adcFiltered * 127.0f / 4095.0f + 0.5f);
  //if (cc != lastCC) {
  //  MIDI.sendControlChange(CC_XFADER, cc, MIDI_CH);
  //  lastCC = cc;
  //}
}