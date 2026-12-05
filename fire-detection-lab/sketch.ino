// ===== Fire Detection System (advanced version) =====
// Parts: Arduino Uno, MQ-2 gas sensor, DHT22, LCD 16x2 I2C,
//        3 LEDs, buzzer and a push button (reset / silence)
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ----- Which pin goes where -----
#define GAS_PIN     A0   // MQ-2 gas sensor
#define DHT_PIN     2    // DHT22 temperature sensor
#define BUTTON_PIN  3    // push button: one leg to D3, other leg to GND
#define GREEN_LED   5
#define YELLOW_LED  6
#define RED_LED     7
#define BUZZER      8

// ----- Settings (change these to tune the system) -----
#define CALIBRATE_MS     5000   // time to learn clean air (use 60000 on a real MQ-2)
#define READ_EVERY       1000   // read the sensors every 1 second
#define SAMPLES          5      // gas readings to average
#define HISTORY          10     // seconds of temperature history
#define CONFIRM          2      // FIRE readings in a row before the alarm
#define GAS_WARN_MARGIN  25     // ADC above clean air -> WARNING
#define GAS_BOTH_MARGIN  55     // ADC above clean air (with heat) -> FIRE
#define GAS_FIRE_MARGIN  80     // ADC above clean air -> FIRE
#define TEMP_WARN        40     // degrees C -> WARNING
#define TEMP_BOTH        55     // degrees C (with gas) -> FIRE
#define TEMP_FIRE        70     // degrees C -> FIRE
#define RISE_WARN        5      // degrees C rise in HISTORY seconds -> WARNING

LiquidCrystal_I2C lcd(0x27, 16, 2);   // screen: 16 columns, 2 rows
DHT dht(DHT_PIN, DHT22);

// The 3 states the system can be in
enum State { NORMAL, WARNING, FIRE };

State state = NORMAL;        // state shown right now
bool fireLatched = false;    // stays true after a FIRE until the button is pressed
bool silenced = false;       // buzzer muted with the button
bool sensorError = false;    // a sensor gave a bad reading

int gasBaseline = 0;         // clean-air reading learned at startup
int gasBuf[SAMPLES] = {0};   // last gas readings, for the average
int gasIndex = 0;
float tempHist[HISTORY] = {0};   // last temperatures, one per second
int histIndex = 0;
int fireCount = 0;           // FIRE readings in a row

unsigned long lastRead = 0;  // time of the last sensor reading
unsigned long lastPress = 0; // time of the last button press
int lastButton = HIGH;       // button was not pressed
int buzzFreq = -1;           // tone playing now (0 = quiet)

// Turn the 3 LEDs on/off in one line
void lights(int green, int yellow, int red) {
  digitalWrite(GREEN_LED, green);
  digitalWrite(YELLOW_LED, yellow);
  digitalWrite(RED_LED, red);
}

// Change the buzzer only when the sound really changes
void buzz(int freq) {
  if (freq == buzzFreq) return;
  buzzFreq = freq;
  if (freq == 0) noTone(BUZZER);
  else tone(BUZZER, freq);
}

// ----- Runs ONE time when the Arduino starts -----
void setup() {
  Serial.begin(9600);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);   // reads HIGH, and LOW while pressed

  lights(LOW, HIGH, LOW);   // yellow while starting
  buzz(0);

  lcd.init();
  lcd.backlight();
  dht.begin();

  Serial.println("Intelligent Fire Detection System (advanced)");
  Serial.println("--------------------------------------------");
  calibrateGas();
  lcd.clear();
}

// Learn the clean-air value of the MQ-2 (keep smoke away while starting)
void calibrateGas() {
  lcd.setCursor(0, 0);
  lcd.print("Calibrating MQ-2");
  lcd.setCursor(0, 1);
  lcd.print("Keep air clean..");
  Serial.println("Calibrating gas sensor in clean air...");

  long sum = 0;
  int count = 0;
  unsigned long start = millis();
  while (millis() - start < CALIBRATE_MS) {
    sum += analogRead(GAS_PIN);
    count++;
    delay(100);
  }
  gasBaseline = round(sum / count);
  gasBaseline = constrain(gasBaseline, 100, 940);   // never trust a crazy value

  // fill the averages so the first readings are correct
  for (int i = 0; i < SAMPLES; i++) {
    gasBuf[i] = gasBaseline;
  }
  float t = dht.readTemperature();
  if (isnan(t)) t = 25;
  for (int i = 0; i < HISTORY; i++) {
    tempHist[i] = t;
  }

  Serial.print("Clean air baseline: ");
  Serial.println(gasBaseline);
}

// ----- Runs AGAIN and AGAIN forever (never stops with delay) -----
void loop() {
  unsigned long now = millis();

  checkButton(now);

  if (now - lastRead >= READ_EVERY) {
    lastRead = now;
    readAndDecide();
  }

  updateBuzzer(now);
}

// Average of the last gas readings (removes noisy spikes)
int averageGas(int reading) {
  gasBuf[gasIndex] = reading;
  gasIndex = (gasIndex + 1) % SAMPLES;
  long sum = 0;
  for (int i = 0; i < SAMPLES; i++) {
    sum += gasBuf[i];
  }
  return round(sum / SAMPLES);
}

// 1) Read the sensors  2) decide the state  3) show it
void readAndDecide() {
  int raw = analogRead(GAS_PIN);
  float temp = dht.readTemperature();

  // a) sensor checks
  if (isnan(temp) || raw < 50) {
    sensorError = true;
    showSensorError(isnan(temp));
    return;
  }
  sensorError = false;

  // b) smooth gas and measure how fast the temperature rises
  int gas = averageGas(raw);
  int gasRise = gas - gasBaseline;
  float rise = temp - tempHist[histIndex];   // change in the last HISTORY seconds
  tempHist[histIndex] = temp;
  histIndex = (histIndex + 1) % HISTORY;

  // c) decide the level for this reading
  State level = NORMAL;
  String reason = "";
  if (gasRise >= GAS_FIRE_MARGIN || temp >= TEMP_FIRE ||
      (gasRise >= GAS_BOTH_MARGIN && temp >= TEMP_BOTH)) {
    level = FIRE;
    reason = "smoke+heat";
  }
  else if (rise >= RISE_WARN) {
    level = WARNING;
    reason = "fast heat rise";
  }
  else if (gasRise >= GAS_WARN_MARGIN || temp >= TEMP_WARN) {
    level = WARNING;
    reason = "high reading";
  }

  // d) FIRE must be seen CONFIRM times in a row (stops false alarms)
  if (level == FIRE) fireCount++;
  else fireCount = 0;
  if (level == FIRE && fireCount < CONFIRM) {
    level = WARNING;
    reason = "checking fire";
  }
  if (fireCount >= CONFIRM) fireLatched = true;

  // e) after a FIRE the alarm stays on until someone presses the button
  if (fireLatched && level != FIRE) {
    level = FIRE;
    reason = "press button";
  }

  if (level != state) silenced = false;   // new danger: sound again
  state = level;

  setLights();
  showLCD(temp, gas);
  printSerial(temp, gas, gasRise, rise, reason);
}

// LEDs follow the state
void setLights() {
  switch (state) {
    case NORMAL:  lights(HIGH, LOW, LOW); break;
    case WARNING: lights(LOW, HIGH, LOW); break;
    case FIRE:    lights(LOW, LOW, HIGH); break;
  }
}

// Buzzer patterns without delay(): siren for FIRE, short beep for WARNING
void updateBuzzer(unsigned long now) {
  if (sensorError || silenced || state == NORMAL) {
    buzz(0);
  }
  else if (state == FIRE) {
    buzz((now % 500) < 250 ? 2000 : 1500);   // two-tone siren
  }
  else {
    buzz((now % 1500) < 120 ? 1000 : 0);     // beep every 1.5 s
  }
}

// Button: silence the buzzer, or reset the alarm when it is safe again
void checkButton(unsigned long now) {
  int reading = digitalRead(BUTTON_PIN);
  if (reading == LOW && lastButton == HIGH && now - lastPress > 250) {
    lastPress = now;
    if (fireLatched && fireCount == 0) {
      fireLatched = false;
      silenced = false;
      Serial.println(">> Button: alarm RESET");
      lastRead = 0;   // read the sensors again right now
    }
    else if (state != NORMAL) {
      silenced = true;
      Serial.println(">> Button: buzzer SILENCED");
      lastRead = 0;
    }
    else {
      Serial.println(">> Button: all OK, nothing to reset");
    }
  }
  lastButton = reading;
}

// LCD line 1: readings   LCD line 2: state
void showLCD(float temp, int gas) {
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print(temp, 1);
  lcd.print((char)223);                  // the degree symbol
  lcd.print("C G:");
  lcd.print(gas);
  lcd.print("   ");                      // clear old leftover numbers

  lcd.setCursor(0, 1);
  if (state == FIRE && fireCount == 0) lcd.print("FIRE-PRESS RESET");
  else if (silenced)                   lcd.print("ALARM SILENCED  ");
  else if (state == FIRE)              lcd.print("!!! FIRE ALERT! ");
  else if (state == WARNING)           lcd.print("STATUS: WARNING ");
  else                                 lcd.print("STATUS: NORMAL  ");
}

void showSensorError(bool dhtFailed) {
  lights(LOW, HIGH, LOW);   // yellow on
  lcd.setCursor(0, 0);
  if (dhtFailed) lcd.print("DHT22 READ ERROR");
  else           lcd.print("MQ-2 READ ERROR ");
  lcd.setCursor(0, 1);
  lcd.print("Check sensor    ");
  if (dhtFailed) Serial.println("ERROR: DHT22 reading is invalid.");
  else           Serial.println("ERROR: MQ-2 is not connected.");
}

void printSerial(float temp, int gas, int gasRise, float rise, String reason) {
  Serial.print("Gas: ");
  Serial.print(gas);
  Serial.print(" (");
  if (gasRise >= 0) Serial.print("+");
  Serial.print(gasRise);
  Serial.print(") | Temp: ");
  Serial.print(temp, 1);
  Serial.print(" C (rise ");
  Serial.print(rise, 1);
  Serial.print(") | State: ");
  if (state == FIRE) Serial.print("FIRE");
  else if (state == WARNING) Serial.print("WARNING");
  else Serial.print("NORMAL");
  if (reason != "") {
    Serial.print(" - ");
    Serial.print(reason);
  }
  Serial.println();
}
