// ===== Fire Detection System (simple version) =====
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

#define GAS_PIN     A0   // MQ-2 gas sensor
#define DHT_PIN     2    // DHT22 temperature sensor
#define BUTTON      3    // push button (other leg to GND)
#define GREEN_LED   5
#define YELLOW_LED  6
#define RED_LED     7
#define BUZZER      8

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(DHT_PIN, DHT22);

bool silenced = false;   // true after the button is pressed

void setup() {
  Serial.begin(9600);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);   // pressed = LOW
  lcd.init();
  lcd.backlight();
  dht.begin();
}

void loop() {
  // 1) Read the sensors and the button
  int gas = analogRead(GAS_PIN);
  float temp = dht.readTemperature();
  if (digitalRead(BUTTON) == LOW) silenced = true;

  // 2) Turn all LEDs off, then light the right one
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);
  digitalWrite(RED_LED, LOW);

  lcd.setCursor(0, 1);
  if (gas >= 985 || temp >= 70) {          // FIRE
    digitalWrite(RED_LED, HIGH);
    if (silenced) noTone(BUZZER);
    else tone(BUZZER, 2000);
    lcd.print("FIRE!           ");
  }
  else if (gas >= 930 || temp >= 40) {     // WARNING
    digitalWrite(YELLOW_LED, HIGH);
    if (!silenced) tone(BUZZER, 1000, 200);
    lcd.print("WARNING         ");
  }
  else {                                   // NORMAL
    digitalWrite(GREEN_LED, HIGH);
    noTone(BUZZER);
    silenced = false;
    lcd.print("NORMAL          ");
  }

  // 3) Show the readings
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print(temp, 1);
  lcd.print("C G:");
  lcd.print(gas);
  lcd.print("   ");

  Serial.print("Gas: ");
  Serial.print(gas);
  Serial.print("  Temp: ");
  Serial.println(temp, 1);

  delay(500);
}
