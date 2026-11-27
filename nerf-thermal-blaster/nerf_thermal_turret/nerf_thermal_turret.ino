/*
 * Nerf Thermal Auto-Turret - ESP32
 * ---------------------------------
 * Sensor : AMG8833 (8x8 thermal grid) or MLX90614 (single-point IR), I2C
 * Outputs: 2 relay channels - flywheel rev motors + dart pusher
 * Inputs : FIRE button (manual shot), STOP button (arm / disarm toggle)
 *
 * Libraries needed (Library Manager):
 *   "Adafruit AMG88xx Library"   OR   "Adafruit MLX90614 Library"
 *   plus "Adafruit BusIO" (installs automatically as a dependency)
 *
 * WIRING
 *   Sensor VIN -> 3V3      Sensor SDA -> GPIO 21
 *   Sensor GND -> GND      Sensor SCL -> GPIO 22
 *
 *   Relay VCC  -> VIN (5V) Relay IN1 -> GPIO 26  (flywheels)
 *   Relay GND  -> GND      Relay IN2 -> GPIO 27  (pusher)
 *
 *   FIRE button -> GPIO 18 and GND
 *   STOP button -> GPIO 19 and GND
 *
 *   ALL grounds common, including the motor battery negative.
 *   Motors run from their own battery through the relay COM/NO terminals.
 */

// ===== pick your sensor =====
#define USE_AMG8833 1     // 1 = AMG8833 (8x8 grid), 0 = MLX90614 (single point)

#include <Wire.h>

#if USE_AMG8833
  #include <Adafruit_AMG88xx.h>
  Adafruit_AMG88xx amg;
  float pixels[AMG88xx_PIXEL_ARRAY_SIZE];
#else
  #include <Adafruit_MLX90614.h>
  Adafruit_MLX90614 mlx = Adafruit_MLX90614();
#endif

// ===== pins =====
const int PIN_SDA  = 21;
const int PIN_SCL  = 22;
const int PIN_REV  = 26;   // relay ch1 -> flywheel motors
const int PIN_PUSH = 27;   // relay ch2 -> dart pusher
const int PIN_FIRE = 18;   // manual fire button
const int PIN_STOP = 19;   // arm / disarm button
const int PIN_LED  = 2;    // onboard LED = armed indicator

// Most blue relay modules turn ON when the input is pulled LOW.
// If your relays click backwards, change this to false.
const bool RELAY_ACTIVE_LOW = true;

// ===== tuning =====
const float    TRIGGER_DELTA_C  = 3.0;    // how much hotter than baseline counts as a target
const int      CONFIRM_READS    = 3;      // consecutive hot reads before firing (rejects noise)
const uint32_t SENSE_PERIOD_MS  = 100;    // how often to read the sensor
const uint32_t REV_SPINUP_MS    = 400;    // flywheel spin-up before the pusher moves
const uint32_t PUSH_MS          = 180;    // how long the pusher is energised
const uint32_t REV_HOLD_MS      = 500;    // keep flywheels spinning after the shot
const uint32_t COOLDOWN_MS      = 1500;   // minimum time between shots
const uint32_t DEBOUNCE_MS      = 40;

// ===== state =====
enum State { IDLE, REVVING, PUSHING, RECOVER, COOLDOWN };
State    state       = IDLE;
uint32_t tState      = 0;
uint32_t tLastSense  = 0;
float    baseline    = 25.0;
int      hotStreak   = 0;
bool     armed       = false;
bool     sensorOK    = false;

// button debounce bookkeeping
bool     fireStable = HIGH, stopStable = HIGH;
bool     fireLast   = HIGH, stopLast   = HIGH;
uint32_t fireT = 0, stopT = 0;

// ---------------------------------------------------------------- helpers

void relay(int pin, bool on) {
  digitalWrite(pin, RELAY_ACTIVE_LOW ? !on : on);
}

void allOff() {
  relay(PIN_REV,  false);
  relay(PIN_PUSH, false);
}

// returns true only on the press edge (HIGH -> LOW)
bool pressed(int pin, bool &stable, bool &last, uint32_t &t) {
  bool raw = digitalRead(pin);
  if (raw != last) { last = raw; t = millis(); }
  if (millis() - t > DEBOUNCE_MS && raw != stable) {
    stable = raw;
    if (stable == LOW) return true;
  }
  return false;
}

float readHottest() {
#if USE_AMG8833
  amg.readPixels(pixels);
  float mx = -100.0;
  for (int i = 0; i < AMG88xx_PIXEL_ARRAY_SIZE; i++)
    if (pixels[i] > mx) mx = pixels[i];
  return mx;
#else
  return mlx.readObjectTempC();
#endif
}

void scanI2C() {
  Serial.println(F("Scanning I2C bus..."));
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  device at 0x%02X\n", a);
      found++;
    }
  }
  if (!found) Serial.println(F("  NOTHING FOUND - check SDA/SCL/power/ground."));
  // 0x68 or 0x69 = AMG8833   |   0x5A = MLX90614   |   0x33 = MLX90640
}

void calibrate() {
  Serial.println(F("Calibrating baseline - keep the field of view clear..."));
  float sum = 0; int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 2000) {
    sum += readHottest();
    n++;
    delay(100);
  }
  baseline = sum / n;
  Serial.printf("Baseline = %.1f C  |  fires above %.1f C\n",
                baseline, baseline + TRIGGER_DELTA_C);
}

void startShot() {
  state = REVVING;
  tState = millis();
  relay(PIN_REV, true);
  Serial.println(F("-> revving"));
}

// ---------------------------------------------------------------- setup

void setup() {
  // Relays first, so nothing twitches while the pins settle.
  pinMode(PIN_REV,  OUTPUT);
  pinMode(PIN_PUSH, OUTPUT);
  allOff();

  pinMode(PIN_FIRE, INPUT_PULLUP);
  pinMode(PIN_STOP, INPUT_PULLUP);
  pinMode(PIN_LED,  OUTPUT);
  digitalWrite(PIN_LED, LOW);

  Serial.begin(115200);
  delay(300);
  Serial.println(F("\n=== Nerf thermal turret ==="));

  Wire.begin(PIN_SDA, PIN_SCL);
  scanI2C();

#if USE_AMG8833
  sensorOK = amg.begin();            // try amg.begin(0x68) if the scan shows 0x68
#else
  sensorOK = mlx.begin();
#endif

  if (!sensorOK) {
    Serial.println(F("SENSOR NOT FOUND - manual fire button still works."));
  } else {
    delay(100);
    calibrate();
  }

  Serial.println(F("DISARMED. Press the STOP button to arm."));
}

// ---------------------------------------------------------------- loop

void loop() {
  uint32_t now = millis();

  // --- STOP button: toggles armed, and always kills the motors ---
  if (pressed(PIN_STOP, stopStable, stopLast, stopT)) {
    armed = !armed;
    allOff();
    state = IDLE;
    hotStreak = 0;
    digitalWrite(PIN_LED, armed);
    Serial.println(armed ? F("ARMED") : F("DISARMED"));
  }

  // --- FIRE button: one manual shot ---
  bool manualFire = pressed(PIN_FIRE, fireStable, fireLast, fireT);
  if (manualFire && armed && state == IDLE) {
    Serial.println(F("manual trigger"));
    startShot();
  }

  // --- thermal sensing ---
  if (armed && sensorOK && state == IDLE && now - tLastSense >= SENSE_PERIOD_MS) {
    tLastSense = now;
    float t = readHottest();
    if (t > baseline + TRIGGER_DELTA_C) {
      hotStreak++;
      if (hotStreak >= CONFIRM_READS) {
        Serial.printf("heat trigger: %.1f C\n", t);
        hotStreak = 0;
        startShot();
      }
    } else {
      hotStreak = 0;
      // slowly follow room temperature drift so it doesn't false-trigger later
      baseline += (t - baseline) * 0.01;
    }
  }

  // --- firing state machine (non-blocking) ---
  switch (state) {
    case REVVING:
      if (now - tState >= REV_SPINUP_MS) {
        relay(PIN_PUSH, true);
        tState = now;
        state = PUSHING;
      }
      break;

    case PUSHING:
      if (now - tState >= PUSH_MS) {
        relay(PIN_PUSH, false);
        tState = now;
        state = RECOVER;
      }
      break;

    case RECOVER:
      if (now - tState >= REV_HOLD_MS) {
        relay(PIN_REV, false);
        tState = now;
        state = COOLDOWN;
      }
      break;

    case COOLDOWN:
      if (now - tState >= COOLDOWN_MS) {
        state = IDLE;
        Serial.println(F("ready"));
      }
      break;

    case IDLE:
    default:
      break;
  }

  // safety net: if we somehow get disarmed mid-shot, cut everything
  if (!armed && state != IDLE) { allOff(); state = IDLE; }
}
