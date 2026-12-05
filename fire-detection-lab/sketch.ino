// ===== Fire Detection System (easy version) =====
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ----- Which pin goes where -----
#define GAS_PIN     A0   // MQ-2 gas sensor
#define DHT_PIN     2    // DHT22 temperature sensor
#define GREEN_LED   5
#define YELLOW_LED  6
#define RED_LED     7
#define BUZZER      8
#define BUTTON_PIN  3    // push button: one leg to D3, other leg to GND

LiquidCrystal_I2C lcd(0x27, 16, 2);   // screen: 16 columns, 2 rows
DHT dht(DHT_PIN, DHT22);

bool silenced = false;   // true after the button is pressed (buzzer quiet)

// Turn the 3 LEDs on/off in one line
void lights(int green, int yellow, int red) {
  digitalWrite(GREEN_LED, green);
  digitalWrite(YELLOW_LED, yellow);
  digitalWrite(RED_LED, red);
}

// ----- Runs ONE time when the Arduino starts -----
void setup() {
  Serial.begin(9600);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);   // HIGH normally, LOW while pressed

  lights(HIGH, LOW, LOW);   // start with green on
  noTone(BUZZER);

  lcd.init();
  lcd.backlight();
  dht.begin();

  lcd.setCursor(0, 0);
  lcd.print("Fire Detection");
  lcd.setCursor(0, 1);
  lcd.print("Starting...");
  Serial.println("Intelligent Fire Detection System");
  Serial.println("---------------------------------");
  delay(1800);
  lcd.clear();
}

// ----- Runs AGAIN and AGAIN forever -----
void loop() {
  // 1) Read the sensors
  int gas = analogRead(GAS_PIN);         // number from 0 to 1023 (not ppm)
  float temp = dht.readTemperature();    // degrees C

  // 2) If the temperature sensor failed, show an error and try again
  if (isnan(temp)) {
    lights(LOW, HIGH, LOW);              // yellow on
    noTone(BUZZER);
    lcd.setCursor(0, 0);
    lcd.print("DHT22 READ ERROR");
    lcd.setCursor(0, 1);
    lcd.print("Check sensor    ");
    Serial.println("ERROR: DHT22 reading is invalid.");
    delay(1500);
    return;                              // skip the rest, start loop again
  }

  // 3) Decide: FIRE, WARNING or NORMAL
  String status;      // word for the Serial Monitor
  String screenText;  // text for line 2 of the LCD

  if (gas >= 985 || temp >= 70 || (gas >= 960 && temp >= 55)) {
    // FIRE: one sensor is very high, OR both are high together
    status = "FIRE";
    screenText = "!!! FIRE ALERT! ";
    lights(LOW, LOW, HIGH);              // red on
    if (silenced) noTone(BUZZER);        // button was pressed: quiet
    else tone(BUZZER, 2000);             // loud beep that does not stop
  }
  else if (gas >= 930 || temp >= 40) {
    // WARNING: one sensor is a little high
    status = "WARNING";
    screenText = "STATUS: WARNING ";
    lights(LOW, HIGH, LOW);              // yellow on
    if (!silenced) tone(BUZZER, 1000, 180);   // short beep (not after button)
  }
  else {
    // NORMAL: everything is OK
    status = "NORMAL";
    screenText = "STATUS: NORMAL  ";
    lights(HIGH, LOW, LOW);              // green on
    noTone(BUZZER);                      // quiet
    silenced = false;                    // danger is gone: button ready again
  }

  // 4) Show the readings on the LCD
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print(temp, 1);
  lcd.print((char)223);                  // the degree symbol
  lcd.print("C G:");
  lcd.print(gas);
  lcd.print("   ");                      // clear old leftover numbers
  lcd.setCursor(0, 1);
  lcd.print(screenText);

  // 5) Show the readings on the Serial Monitor
  Serial.print("Gas ADC: ");
  Serial.print(gas);
  Serial.print(" | Temperature: ");
  Serial.print(temp, 1);
  Serial.print(" C | State: ");
  Serial.println(status);

  // 6) Wait 1.5 seconds, but keep checking the button
  for (int i = 0; i < 150; i++) {
    if (digitalRead(BUTTON_PIN) == LOW) {   // button pressed
      silenced = true;
      noTone(BUZZER);                       // stop the buzzer now
    }
    delay(10);
  }
}
