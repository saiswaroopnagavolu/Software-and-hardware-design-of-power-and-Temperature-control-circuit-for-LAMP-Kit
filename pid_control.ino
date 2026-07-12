#include <SPI.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_MAX31865.h>

// ---------------- PIN DEFINITIONS ----------------
const int PIN_HEATER_PWM   = 9;   // MOSFET gate driver (via R6)
const int PIN_MAX_CS       = 0;   // MAX31865 chip select (SPI shared with ISP: 11/12/13)

// Panel buttons
const int PIN_SW_LEFT      = 2;   // PD2 (physical pin 4)
const int PIN_SW_RIGHT     = 3;   // PD3 (physical pin 5)
const int PIN_SW_UP        = 4;   // PD4 (physical pin 6)
const int PIN_SW_DOWN      = 5;   // PD5 (physical pin 11)
const int PIN_SW_SET       = 6;   // PD6 (physical pin 12)

const int PIN_HEATER_BTN   = 7;   // heater ON/OFF button (J1)
const int PIN_HEATER_LED   = A0;  // heater status LED
const int PIN_BUZZER       = 8;   // buzzer transistor base

// Battery voltage sense
const int PIN_BATTERY_SENSE = A1; // PC1 (physical pin 24) - voltage divider across Vin/GND

// ---------------- OBJECTS ----------------
LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_MAX31865 rtd = Adafruit_MAX31865(PIN_MAX_CS); // hardware SPI

// MAX31865 config - CHANGE WIRING TYPE IF NEEDED
#define RTD_WIRING     MAX31865_3WIRE
#define RREF           430.0
#define RNOMINAL       100.0

// ---------------- BATTERY SENSE CONFIG ----------------
const float ADC_VREF        = 4.5;
const float BATT_DIVIDER_R1 = 100000.0; // resistor from Vin side down to the A1 tap
const float BATT_DIVIDER_R2 = 22000.0;  // resistor from A1 tap down to GND
const float BATTERY_MIN_V   = 18.5;     // voltage you'd call 0%
const float BATTERY_MAX_V   = 25.0;     // voltage you'd call 100%

// ---------------- TEMPERATURE / PID ----------------
float set_temperature = 65.0;     // default setpoint
//float tempOffset      = -5.6;

float Kp = 15;
float Ki = 0.003;
float Kd = 50.0;

float error = 0, previous_error = 0, integral = 0, derivative = 0, pid_output = 0;
unsigned long lastPidTime = 0;
bool wasInBand = false;           // for integral-freeze-on-band-entry

// ---------------- TIME SETTING ----------------
int set_hour = 1;
int set_min  = 10;

// ---------------- DIGIT-EDIT STATE ----------------
// Temp digits: [hundreds, tens, units, tenths]  e.g. 065.0
// Time digits: [hourTens, hourUnits, minTens, minUnits]  e.g. 01:10
int tempDigits[4];
int timeDigits[4];
int editDigitIndex = 3; // which of the 4 digit positions is currently blinking

void tempToDigits() {
  int whole = (int)set_temperature;
  int tenths = (int)round((set_temperature - whole) * 10);
  if (tenths >= 10) { tenths = 0; whole++; }
  tempDigits[0] = (whole / 100) % 10;
  tempDigits[1] = (whole / 10) % 10;
  tempDigits[2] = whole % 10;
  tempDigits[3] = tenths;
}

void digitsToTemp() {
  int whole = tempDigits[0] * 100 + tempDigits[1] * 10 + tempDigits[2];
  float val = whole + tempDigits[3] * 0.1;
  val = constrain(val, 20.0, 100.0);
  set_temperature = val;
  tempToDigits(); // resync digits in case it got clamped
}

void timeToDigits() {
  timeDigits[0] = (set_hour / 10) % 10;
  timeDigits[1] = set_hour % 10;
  timeDigits[2] = (set_min / 10) % 10;
  timeDigits[3] = set_min % 10;
}

void digitsToTime() {
  int h = timeDigits[0] * 10 + timeDigits[1];
  int m = timeDigits[2] * 10 + timeDigits[3];
  h = constrain(h, 0, 23);
  m = constrain(m, 0, 59);
  set_hour = h;
  set_min = m;
  timeToDigits(); // resync digits in case it got clamped
}

void incDigit(int arr[], int idx) { arr[idx] = (arr[idx] + 1) % 10; }
void decDigit(int arr[], int idx) { arr[idx] = (arr[idx] + 9) % 10; }

// ---------------- MENU / STATE MACHINE ----------------
enum SystemState {
  ST_IDLE,        // ready screen, not running
  ST_EDIT_TEMP,
  ST_EDIT_TIME,
  ST_RUNNING,
  ST_DONE,
  ST_FAULT
};
SystemState state = ST_IDLE;

bool heaterRunning   = false;
bool tempReachedFlag = false;
bool faultBeeped      = false;    // so the fault long-beep only fires once per fault event
unsigned long runStartMillis = 0;
unsigned long runDurationMillis = 0;

// ---------------- BUTTON DEBOUNCE ----------------
struct Button {
  int pin;
  bool lastReading;
  bool stableState;
  unsigned long lastChange;
};

Button btnSet   = {PIN_SW_SET,   HIGH, HIGH, 0};
Button btnUp    = {PIN_SW_UP,    HIGH, HIGH, 0};
Button btnDown  = {PIN_SW_DOWN,  HIGH, HIGH, 0};
Button btnLeft  = {PIN_SW_LEFT,  HIGH, HIGH, 0};
Button btnRight = {PIN_SW_RIGHT, HIGH, HIGH, 0};
Button btnHeater= {PIN_HEATER_BTN, HIGH, HIGH, 0};

const unsigned long DEBOUNCE_MS = 30;

// returns true exactly once on a press (falling edge, active LOW)
bool buttonPressed(Button &b) {
  bool reading = digitalRead(b.pin);
  if (reading != b.lastReading) {
    b.lastChange = millis();
  }
  bool pressedEdge = false;
  if ((millis() - b.lastChange) > DEBOUNCE_MS) {
    if (reading != b.stableState) {
      b.stableState = reading;
      if (b.stableState == LOW) pressedEdge = true; // active LOW press
    }
  }
  b.lastReading = reading;
  return pressedEdge;
}

// ---------------- NON-BLOCKING BUZZER ----------------
enum BuzzPattern { BUZZ_NONE, BUZZ_SHORT, BUZZ_LONG };
bool buzzerActive = false;
unsigned long buzzerStart = 0;
unsigned long buzzerDuration = 0;

void startBuzz(BuzzPattern p) {
  buzzerActive = true;
  buzzerStart = millis();
  buzzerDuration = (p == BUZZ_SHORT) ? 120 : 800; // short=120ms (power/button), long=800ms (temp/time/fault)
  digitalWrite(PIN_BUZZER, HIGH);
}

void updateBuzzer() {
  if (buzzerActive && (millis() - buzzerStart >= buzzerDuration)) {
    digitalWrite(PIN_BUZZER, LOW);
    buzzerActive = false;
  }
}

// ---------------- BATTERY ----------------
float readBatteryPercent() {
  int raw = analogRead(PIN_BATTERY_SENSE);
  float vOut = raw * (ADC_VREF / 1023.0);
  float vBatt = vOut * ((BATT_DIVIDER_R1 + BATT_DIVIDER_R2) / BATT_DIVIDER_R2);
  float pct = (vBatt - BATTERY_MIN_V) / (BATTERY_MAX_V - BATTERY_MIN_V) * 100.0;
  pct = constrain(pct, 0, 100);
  return pct;
}

// ---------------- LCD HELPERS ----------------
void lcdPrintPadded(int row, const String &text) {
  lcd.setCursor(0, row);
  String s = text;
  if (s.length() > 16) s = s.substring(0, 16); // safety: never overflow into the other row
  while (s.length() < 16) s += ' ';
  lcd.print(s);
}

// builds "065.0" with the currently-selected digit blanked out on the "off" blink phase
String buildTempDisplay(bool blinkOn) {
  String s = "";
  for (int i = 0; i < 3; i++) {
    if (!blinkOn && editDigitIndex == i) s += ' ';
    else s += String(tempDigits[i]);
  }
  s += '.';
  if (!blinkOn && editDigitIndex == 3) s += ' ';
  else s += String(tempDigits[3]);
  return s;
}

// builds "01:10" with the currently-selected digit blanked out on the "off" blink phase
String buildTimeDisplay(bool blinkOn) {
  String s = "";
  for (int i = 0; i < 2; i++) {
    if (!blinkOn && editDigitIndex == i) s += ' ';
    else s += String(timeDigits[i]);
  }
  s += ':';
  for (int i = 2; i < 4; i++) {
    if (!blinkOn && editDigitIndex == i) s += ' ';
    else s += String(timeDigits[i]);
  }
  return s;
}

// ---------------- HEATER RUN CONTROL ----------------
void startHeaterRun() {
  heaterRunning = true;
  tempReachedFlag = false;
  runStartMillis = millis();
  runDurationMillis = ((unsigned long)set_hour * 3600000UL) + ((unsigned long)set_min * 60000UL);
  integral = 0;
  previous_error = 0;
  wasInBand = false;
  state = ST_RUNNING;
}

void stopHeaterRun() {
  heaterRunning = false;
  analogWrite(PIN_HEATER_PWM, 255); // heater off (inverted)
  digitalWrite(PIN_HEATER_LED, LOW);
  state = ST_IDLE;
}

// ---------------- SETUP ----------------
void setup() {
  pinMode(PIN_HEATER_PWM, OUTPUT);
  pinMode(PIN_HEATER_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_HEATER_LED, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  pinMode(PIN_SW_SET, INPUT_PULLUP);
  pinMode(PIN_SW_UP, INPUT_PULLUP);
  pinMode(PIN_SW_DOWN, INPUT_PULLUP);
  pinMode(PIN_SW_LEFT, INPUT_PULLUP);
  pinMode(PIN_SW_RIGHT, INPUT_PULLUP);
  pinMode(PIN_HEATER_BTN, INPUT_PULLUP);

  SPI.begin();
  rtd.begin(RTD_WIRING);

  lcd.init();
  lcd.backlight();

  // heater off at boot (inverted PWM: 255 = off)
  analogWrite(PIN_HEATER_PWM, 255);

  lcd.setCursor(0, 0);
  lcd.print("LAMP Controller");
  lcd.setCursor(0, 1);
  lcd.print("Initializing...");

  startBuzz(BUZZ_SHORT); // power-on beep
  delay(600);            // let boot beep finish visually (non-blocking not needed once, at boot only)
  lcd.clear();

  tempToDigits();
  timeToDigits();

  lastPidTime = millis();
}

// ---------------- RTD READ + FAULT CHECK ----------------
bool readTemperature(float &tempOut) {
  uint16_t rtdRaw = rtd.readRTD();
  float ratio = rtdRaw;
//  ratio /= 32768;
  float measured = rtd.temperature(RNOMINAL, RREF);

  uint8_t fault = rtd.readFault();
  if (fault) {
    rtd.clearFault();
    return false; // fault present
  }

  tempOut = measured + tempOffset;
  if (isnan(tempOut)) return false;
  return true;
}

// ---------------- PID / HEATER CONTROL ----------------
int computeHeaterPWM(float temperature) {
  unsigned long now = millis();
  float dt = (now - lastPidTime) / 1000.0;
  if (dt <= 0) dt = 0.01;
  lastPidTime = now;

  int pwmValue;
  bool inBand = (temperature >= (set_temperature - 6.5));

  if (!inBand) {
    // FAST HEATING ZONE - full power
    pwmValue = 255;
    integral = 0;
    previous_error = 0;
    wasInBand = false;
  } else {
    // just entered the band -> freeze/reset integral to avoid windup
    if (!wasInBand) {
      integral = 0;
      previous_error = set_temperature - temperature;
      wasInBand = true;
    }

    error = set_temperature - temperature;

    integral += error * dt;
    integral = constrain(integral, -95, 95);

    derivative = (error - previous_error) / dt;

    pid_output = 70 +
      (Kp * error) +
      (Ki * integral) +
      (Kd * derivative);

    previous_error = error;

    pwmValue = constrain((int)pid_output, 0, 255);

    if (temperature >= set_temperature) {
      pwmValue = 0;
    }
  }

  return pwmValue;
}

// ---------------- MENU HANDLING ----------------
void handleMenuButtons() {

  // ---- SET: advance through the flow (Temp -> Time -> start run) ----
  if (buttonPressed(btnSet)) {
    startBuzz(BUZZ_SHORT);
    if (state == ST_IDLE) {
      tempToDigits();
      editDigitIndex = 3;
      state = ST_EDIT_TEMP;
    } else if (state == ST_EDIT_TEMP) {
      timeToDigits();
      editDigitIndex = 3;
      state = ST_EDIT_TIME;
    } else if (state == ST_EDIT_TIME) {
      startHeaterRun(); // confirms time and starts the heater run immediately
    }
    // ignored while ST_RUNNING / ST_DONE / ST_FAULT
  }

  // ---- LEFT / RIGHT: move which digit is selected ----
  if (buttonPressed(btnLeft)) {
    startBuzz(BUZZ_SHORT);
    if (state == ST_EDIT_TEMP || state == ST_EDIT_TIME) {
      if (editDigitIndex > 0) editDigitIndex--;
    }
  }
  if (buttonPressed(btnRight)) {
    startBuzz(BUZZ_SHORT);
    if (state == ST_EDIT_TEMP || state == ST_EDIT_TIME) {
      if (editDigitIndex < 3) editDigitIndex++;
    }
  }

  // ---- UP / DOWN: change the value of the selected digit ----
  if (buttonPressed(btnUp)) {
    startBuzz(BUZZ_SHORT);
    if (state == ST_EDIT_TEMP) { incDigit(tempDigits, editDigitIndex); digitsToTemp(); }
    else if (state == ST_EDIT_TIME) { incDigit(timeDigits, editDigitIndex); digitsToTime(); }
  }
  if (buttonPressed(btnDown)) {
    startBuzz(BUZZ_SHORT);
    if (state == ST_EDIT_TEMP) { decDigit(tempDigits, editDigitIndex); digitsToTemp(); }
    else if (state == ST_EDIT_TIME) { decDigit(timeDigits, editDigitIndex); digitsToTime(); }
  }

  // ---- Heater button: quick start (from idle) or abort (while running) ----
  if (buttonPressed(btnHeater)) {
    if (state == ST_IDLE && !heaterRunning) {
      startBuzz(BUZZ_SHORT); // power ON beep
      startHeaterRun();
    } else if (heaterRunning) {
      startBuzz(BUZZ_SHORT); // power OFF beep
      stopHeaterRun();
    }
    // ignored while mid-edit, to avoid accidentally starting with half-set values
  }
}

// ---------------- LCD RENDER ----------------
void renderLCD(float temperature, unsigned long remainingMs, float batteryPct) {
  bool blinkOn = ((millis() / 400) % 2 == 0);
  String battStr = "B:" + String((int)batteryPct) + "%";

  switch (state) {
    case ST_EDIT_TEMP: {
      lcdPrintPadded(0, "Temp " + buildTempDisplay(blinkOn) + " " + battStr);
      lcdPrintPadded(1, "L/R:digit U/D:val");
      break;
    }
    case ST_EDIT_TIME: {
      lcdPrintPadded(0, "Time " + buildTimeDisplay(blinkOn) + " " + battStr);
      lcdPrintPadded(1, "L/R:digit U/D:val");
      break;
    }
    case ST_FAULT: {
      lcdPrintPadded(0, "NOT OKAY  " + battStr);
      lcdPrintPadded(1, "Check RTD/wiring");
      break;
    }
    case ST_DONE: {
      lcdPrintPadded(0, "Done  " + battStr);
      lcdPrintPadded(1, "T:" + String(temperature, 1) + "C");
      break;
    }
    case ST_RUNNING: {
      unsigned long remSec = remainingMs / 1000;
      unsigned long remH = remSec / 3600;
      unsigned long remM = (remSec % 3600) / 60;
      String line0 = "S:" + String(set_temperature, 1) + " " + battStr;
      String line1 = "T:" + String(temperature, 1) + " Rem" + String(remH) + ":" +
                      (remM < 10 ? "0" : "") + String(remM);
      lcdPrintPadded(0, line0);
      lcdPrintPadded(1, line1);
      break;
    }
    case ST_IDLE:
    default: {
      lcdPrintPadded(0, "S:" + String(set_temperature, 1) + " " + String(set_hour) + ":" +
                          (set_min < 10 ? "0" : "") + String(set_min));
      lcdPrintPadded(1, "T:" + String(temperature, 1) + " " + battStr);
      break;
    }
  }
}

// ---------------- MAIN LOOP ----------------
void loop() {
  updateBuzzer();
  handleMenuButtons();

  float temperature = 0;
  bool ok = readTemperature(temperature);
  float batteryPct = readBatteryPercent();

  if (!ok) {
    // fault: force heater off (255 raw = 0 after inversion)
    analogWrite(PIN_HEATER_PWM, 255);
    digitalWrite(PIN_HEATER_LED, LOW);
    heaterRunning = false;
    state = ST_FAULT;
    if (!faultBeeped) {
      startBuzz(BUZZ_LONG); // internal fault beep (once per fault event)
      faultBeeped = true;
    }
    renderLCD(temperature, 0, batteryPct);
    delay(200);
    return;
  } else if (state == ST_FAULT) {
    // fault cleared, go back to idle
    state = ST_IDLE;
    faultBeeped = false;
  }

  unsigned long remainingMs = 0;

  if (heaterRunning && state == ST_RUNNING) {
    unsigned long elapsed = millis() - runStartMillis;

    // temperature-reached beep (once)
    if (!tempReachedFlag && temperature >= (set_temperature - 0.3)) {
      tempReachedFlag = true;
      startBuzz(BUZZ_LONG);
    }

    if (elapsed >= runDurationMillis) {
      // set time is over
      heaterRunning = false;
      analogWrite(PIN_HEATER_PWM, 255); // heater off (inverted)
      digitalWrite(PIN_HEATER_LED, LOW);
      state = ST_DONE;
      startBuzz(BUZZ_LONG);
    } else {
      remainingMs = runDurationMillis - elapsed;
      int pwmValue = computeHeaterPWM(temperature);
      analogWrite(PIN_HEATER_PWM, 255 - pwmValue); // inverted PWM output
      digitalWrite(PIN_HEATER_LED, HIGH);
    }
  } else {
    // not running: heater fully off, LED off
    analogWrite(PIN_HEATER_PWM, 255);
    digitalWrite(PIN_HEATER_LED, LOW);
  }

  renderLCD(temperature, remainingMs, batteryPct);

  delay(100); // small loop pacing (non-blocking buzzer/buttons still respond via millis)
}
