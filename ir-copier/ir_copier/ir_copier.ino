// ===== IR Copier + Universal Power Codes + Saved Code =====
// Elegoo Uno + Prototype Shield
// Receiver Y -> pin 2 | IR transmitter -> pin 3 | Button -> pin 7
// Red "sent" LED -> pin 4 | Blue "received" LED -> pin 13

#include <IRremote.hpp>
#include <EEPROM.h>
#include <avr/pgmspace.h>

const int RECV_PIN    = 2;
const int SEND_PIN    = 3;
const int SENT_LED    = 4;
const int BUTTON_PIN  = 7;
const int RECV_LED    = 13;
const int MIN_RAW_LEN = 60;
const int REPEATS     = 2;
const unsigned long LONG_PRESS_MS = 800;
const uint16_t EE_MAGIC = 0xA5C3;

// ---------- Built-in code list ----------
enum CodeType : uint8_t { T_NEC, T_SAMSUNG, T_SONY12, T_RC6 };

struct IrCode {
  char     name[16];
  uint8_t  type;
  uint16_t address;
  uint16_t command;
  bool     inAll;
};

const IrCode CODES[] PROGMEM = {
  // name             type       address  command  inAll
  { "Samsung TV",     T_SAMSUNG, 0x0007,  0x02,    true  },
  { "LG / Vizio TV",  T_NEC,     0x0004,  0x08,    true  },
  { "Sony TV",        T_SONY12,  0x0001,  0x15,    true  },
  { "Roku TV/TCL/Onn",T_NEC,     0xC7EA,  0x17,    true  },
  { "Insignia/Roku",  T_NEC,     0x0586,  0x0F,    true  },
  { "Hisense TV",     T_NEC,     0xBF00,  0x0D,    true  },
  { "Element TV",     T_NEC,     0x0002,  0x46,    true  },
  { "Philips TV",     T_RC6,     0x0000,  0x0C,    true  },
  { "Fire TV (IR)",   T_NEC,     0x0003,  0x1D,    true  },
  { "Epson projector",T_NEC,     0x5583,  0x90,    true  },
  { "LED lights ON",  T_NEC,     0x0000,  0x45,    false },
  { "LED lights OFF", T_NEC,     0x0000,  0x47,    false },
  // Add your own after capturing (type i to see the values), e.g.:
  // { "Promethean",  T_NEC,     0x00??,  0x??,    false },
};
const uint8_t NUM_CODES = sizeof(CODES) / sizeof(CODES[0]);

// ---------- State ----------
IRData storedData;
uint8_t rawCode[RAW_BUFFER_LENGTH];
uint8_t rawLen = 0;
bool haveCode = false;
bool isRaw = false;
uint8_t mode = 1;                 // 1 = saved code, 2 = all power
unsigned long ignoreUntil = 0;

struct SavedHeader {
  uint16_t magic;
  bool     isRaw;
  uint8_t  rawLen;
  IRData   data;
};

// ---------- Helpers ----------
void irLedOff() {
  TCCR2A &= ~(_BV(COM2B1) | _BV(COM2B0));
  pinMode(SEND_PIN, OUTPUT);
  digitalWrite(SEND_PIN, LOW);
}

void flash(int pin, int times, int ms) {
  for (int i = 0; i < times; i++) {
    digitalWrite(pin, HIGH); delay(ms);
    digitalWrite(pin, LOW);  delay(ms);
  }
}

void readCode(uint8_t i, IrCode &c) {
  memcpy_P(&c, &CODES[i], sizeof(IrCode));
}

void beginSend() {
  digitalWrite(SENT_LED, HIGH);
  IrReceiver.stop();
}

void endSend() {
  irLedOff();
  delay(200);
  digitalWrite(SENT_LED, LOW);
  IrReceiver.start();
  irLedOff();
  ignoreUntil = millis() + 500;   // don't capture our own signal
}

void sendOne(const IrCode &c) {
  switch (c.type) {
    case T_NEC:     IrSender.sendNEC(c.address, (uint8_t)c.command, REPEATS);      break;
    case T_SAMSUNG: IrSender.sendSamsung(c.address, c.command, REPEATS);           break;
    case T_SONY12:  IrSender.sendSony(c.address, (uint8_t)c.command, REPEATS, 12); break;
    case T_RC6:     IrSender.sendRC6((uint8_t)c.address, (uint8_t)c.command, REPEATS, true); break;
  }
  irLedOff();
}

// ---------- Permanent storage ----------
void saveToEeprom() {
  SavedHeader h;
  h.magic  = EE_MAGIC;
  h.isRaw  = isRaw;
  h.rawLen = rawLen;
  h.data   = storedData;
  EEPROM.put(0, h);
  if (isRaw) {
    for (uint8_t i = 0; i < rawLen; i++) {
      EEPROM.update(sizeof(SavedHeader) + i, rawCode[i]);
    }
  }
}

void loadFromEeprom() {
  SavedHeader h;
  EEPROM.get(0, h);
  if (h.magic != EE_MAGIC || h.rawLen > RAW_BUFFER_LENGTH) return;
  isRaw = h.isRaw;
  rawLen = h.rawLen;
  storedData = h.data;
  storedData.flags = 0;
  if (isRaw) {
    for (uint8_t i = 0; i < rawLen; i++) {
      rawCode[i] = EEPROM.read(sizeof(SavedHeader) + i);
    }
  }
  haveCode = true;
}

void printSaved() {
  if (!haveCode) {
    Serial.println(F("No saved code."));
    return;
  }
  if (isRaw) {
    Serial.print(F("Saved: RAW code, length "));
    Serial.println(rawLen);
    return;
  }
  Serial.print(F("Saved: "));
  Serial.print(getProtocolString(storedData.protocol));
  Serial.print(F("  Address=0x"));
  Serial.print(storedData.address, HEX);
  Serial.print(F("  Command=0x"));
  Serial.println(storedData.command, HEX);
}

// ---------- Actions ----------
void listCodes() {
  Serial.println(F("--- Built-in codes ---"));
  IrCode c;
  for (uint8_t i = 0; i < NUM_CODES; i++) {
    readCode(i, c);
    Serial.print(i + 1);
    Serial.print(F(": "));
    Serial.println(c.name);
  }
  Serial.println(F("Number = send it | a = all | s = saved | i = saved info | l = list"));
}

void sendIndex(uint8_t i) {
  IrCode c;
  readCode(i, c);
  Serial.print(F("Sending: "));
  Serial.println(c.name);
  beginSend();
  sendOne(c);
  endSend();
}

void sendAll() {
  Serial.println(F("Sending all power codes..."));
  beginSend();
  IrCode c;
  for (uint8_t i = 0; i < NUM_CODES; i++) {
    readCode(i, c);
    if (!c.inAll) continue;
    Serial.print(F("  "));
    Serial.println(c.name);
    sendOne(c);
    digitalWrite(SENT_LED, LOW);  delay(60);
    digitalWrite(SENT_LED, HIGH); delay(90);
  }
  endSend();
  Serial.println(F("Done."));
}

void sendSaved() {
  if (!haveCode) {
    Serial.println(F("No code saved yet - point a remote at the receiver."));
    flash(SENT_LED, 3, 80);
    return;
  }
  beginSend();
  if (isRaw) {
    for (int i = 0; i <= REPEATS; i++) {
      IrSender.sendRaw(rawCode, rawLen, 38);
      delay(40);
    }
  } else {
    IrSender.write(&storedData, REPEATS);
  }
  endSend();
  Serial.println(F("Sent saved code."));
}

void switchMode() {
  if (mode == 1) {
    mode = 2;
    Serial.println(F("Mode 2: All power"));
  } else {
    mode = 1;
    Serial.println(F("Mode 1: Saved code"));
  }
  flash(RECV_LED, mode, 200);     // blue blinks 1x or 2x
}

void storeCode() {
  IRData &d = IrReceiver.decodedIRData;
  if (d.protocol == UNKNOWN) {
    if (d.rawlen < MIN_RAW_LEN) return;   // noise
    storedData = d;
    rawLen = d.rawlen - 1;
    IrReceiver.compensateAndStoreIRResultInArray(rawCode);
    isRaw = true;
  } else {
    storedData = d;
    isRaw = false;
  }
  haveCode = true;
  saveToEeprom();
  printSaved();
  Serial.println(F("(Saved permanently)"));
  flash(RECV_LED, 1, 300);
}

void handleSerial() {
  if (!Serial.available()) return;
  String in = Serial.readStringUntil('\n');
  in.trim();
  if (in.length() == 0) return;
  char c0 = tolower(in[0]);
  if      (c0 == 'l') listCodes();
  else if (c0 == 'a') sendAll();
  else if (c0 == 's') sendSaved();
  else if (c0 == 'i') printSaved();
  else {
    int n = in.toInt();
    if (n >= 1 && n <= NUM_CODES) sendIndex(n - 1);
    else Serial.println(F("Unknown command. Type l for the list."));
  }
}

void handleButton() {
  static bool wasPressed = false;
  static bool longDone = false;
  static unsigned long pressStart = 0;

  bool pressed = (digitalRead(BUTTON_PIN) == LOW);

  if (pressed && !wasPressed) {
    pressStart = millis();
    longDone = false;
  }
  if (pressed && !longDone && millis() - pressStart >= LONG_PRESS_MS) {
    switchMode();
    longDone = true;
  }
  if (!pressed && wasPressed) {
    if (!longDone && millis() - pressStart > 30) {
      if (mode == 1) sendSaved();
      else           sendAll();
    }
  }
  wasPressed = pressed;
}

// ---------- Main ----------
void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(RECV_LED, OUTPUT);
  pinMode(SENT_LED, OUTPUT);

  IrSender.begin(SEND_PIN);
  IrReceiver.begin(RECV_PIN, DISABLE_LED_FEEDBACK);
  irLedOff();

  loadFromEeprom();

  for (int i = 0; i < 2; i++) {       // both blink twice = ready
    digitalWrite(RECV_LED, HIGH); digitalWrite(SENT_LED, HIGH); delay(200);
    digitalWrite(RECV_LED, LOW);  digitalWrite(SENT_LED, LOW);  delay(200);
  }

  Serial.println(F("Ready. Mode 1: Saved code."));
  Serial.println(F("Button: short press = send, hold 1 s = switch mode."));
  printSaved();
  listCodes();
}

void loop() {
  irLedOff();

  if (IrReceiver.decode()) {
    if (millis() > ignoreUntil &&
        !(IrReceiver.decodedIRData.flags & IRDATA_FLAGS_IS_REPEAT)) {
      storeCode();
    }
    IrReceiver.resume();
  }

  handleButton();
  handleSerial();
}