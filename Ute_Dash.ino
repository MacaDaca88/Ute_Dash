#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <DHT_U.h>

#define DHTPIN 4
#define DHTTYPE DHT11

#define LED 3
#define NUMPIXELS 8

//#define NUMPIXELS 132

#define BUTTON1 5
#define BUTTON2 7

U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#include "OTA.h"

DHT_Unified dht(DHTPIN, DHTTYPE);

Adafruit_NeoPixel pixels(NUMPIXELS, LED, NEO_GRB + NEO_KHZ800);

int button1 = 0;
int button2 = 0;

int button1State = 0;
int button2State = 0;

bool button1Pressed = false;
unsigned long pressStartTime = 0;
const unsigned long shortHold = 500;
const unsigned long longHold = 2000;

bool ledOn = false;  // Tracks toggle state of Button2

int ledMode = 0;  // LED mode (0 to 5)

unsigned long lastFlashTime = 0;          // Tracks the last time the LED Flash
const unsigned long flashInterval = 100;  // Flash interval in milliseconds

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "europe.pool.ntp.org", 43200, 10000);
unsigned long lastNtpEpoch = 0;

const String apiKey = "4a68ce6a2308c37c5359f808959da76b";
const String city = "Christchurch";
const String url = "http://api.openweathermap.org/data/2.5/weather?q=" + city + "&appid=" + apiKey + "&units=metric";  // Request URL
String weatherDescription;
float temperature;  // forcast
float humidity;     // forcast

float temp;  // actual temp
int humid;   // actual humdity

void ledStart() {
  uint32_t colors[] = {
    pixels.Color(255, 0, 0),     // Red
    pixels.Color(0, 255, 0),     // Green
    pixels.Color(0, 0, 255),     // Blue
    pixels.Color(255, 255, 0),   // Gold
    pixels.Color(0, 255, 255),   // Aqua
    pixels.Color(255, 255, 255)  // White
  };

  for (int c = 0; c < 6; c++) {
    for (int i = 0; i < NUMPIXELS; i++) {
      pixels.setPixelColor(i, colors[c]);
    }
    pixels.show();
    u8g2.print(". ");
    u8g2.sendBuffer();
    delay(10);
  }

  // Turn all LEDs off at the end
  for (int i = 0; i < NUMPIXELS; i++) {
    pixels.setPixelColor(i, 0);  // Off
  }
  pixels.show();
}

void drawPacmanScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(0);
  u8g2.drawBox(0, 0, 127, 63);
  u8g2.setDrawColor(1);

  // Draw big Pac-Man (circle with mouth) centered at (64, 32), radius 30
  int cx = 64;
  int cy = 32;
  int r = 30;

  // Draw Pac-Man arc (open mouth from 45° to 315°)
  for (int angle = 45; angle <= 315; angle++) {
    float rad = angle * 3.14159 / 180.0;
    int x = cx + r * cos(rad);
    int y = cy + r * sin(rad);
    u8g2.drawPixel(x, y);
  }

  // Fill Pac-Man (triangle mouth excluded)
  for (int radius = 0; radius < r; radius++) {
    for (int angle = 45; angle <= 315; angle++) {
      float rad = angle * 3.14159 / 180.0;
      int x = cx + radius * cos(rad);
      int y = cy + radius * sin(rad);
      u8g2.drawPixel(x, y);
    }
  }

  // Draw "Maca3D" centered
  u8g2.setFont(u8g2_font_ncenB14_tr);
  const char* text = "Maca3D";
  int textWidth = u8g2.getStrWidth(text);
  u8g2.setCursor((128 - textWidth) / 2, 38);  // Y=38 puts it inside Pac-Man
  u8g2.print(text);

  u8g2.sendBuffer();
  delay(2000);
}

void setup() {
  pinMode(BUTTON1, INPUT_PULLUP);
  pinMode(BUTTON2, INPUT_PULLUP);
  setCpuFrequencyMhz(240);

  // Connect to wifi
  WiFi.mode(WIFI_STA);
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.setCursor(10, 30);
  u8g2.print("Connecting");
  WiFi.begin(ssid, password);
  u8g2.sendBuffer();
  delay(3000);
  OTAinit();
  drawPacmanScreen();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.setCursor(10, 30);
  u8g2.print("Booting");
  u8g2.sendBuffer();
  u8g2.print(".");
  u8g2.sendBuffer();
  u8g2.print(".");
  u8g2.sendBuffer();

  // intiate SCREEN/DHT11
  u8g2.begin();
  dht.begin();
  timeClient.begin();
  timeClient.update();
  ledStart();
}

void loop() {
  setCpuFrequencyMhz(80);

  ArduinoOTA.handle();
  u8g2.clearBuffer();
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(ssid, password);
  } else {
    drawWifiSymbol(u8g2);
  }
  buttons();
  temps();
  clockDisplay();
  updateLEDMode();

  u8g2.sendBuffer();
}

void drawWifiSymbol(U8G2& u8g2) {
  int x = 120;             // X position of the center
  int y = 15;              // Y position of the base
  int rssi = WiFi.RSSI();  // Get signal strength
  int level = 0;

  // Determine signal level
  if (rssi > -50) level = 3;       // Excellent
  else if (rssi > -60) level = 2;  // Good
  else if (rssi > -70) level = 1;  // Fair
  else level = 0;                  // Weak

  // Always draw center dot
  u8g2.drawDisc(x, y, 1, U8G2_DRAW_ALL);

  // Draw arcs based on signal level
  if (level >= 1)
    u8g2.drawCircle(x, y, 4, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
  if (level >= 2)
    u8g2.drawCircle(x, y, 7, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
  if (level >= 3)
    u8g2.drawCircle(x, y, 10, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
}

void clockDisplay() {

  u8g2.setDrawColor(1);  // Set text color to white
  u8g2.setFont(u8g2_font_ncenB08_tr);

  // update timeBuffer
  timeClient.update();
  //WiFi.disconnect();
  //set hours 24hr
  int hours = timeClient.getHours();
  if (hours >= 24) {
    hours -= 24;
  }

  // Intiate min/sec
  int minutes = timeClient.getMinutes();
  int seconds = timeClient.getSeconds();

  // Set hours AM/PM
  String period = "AM";
  if (hours >= 12) {
    period = "PM";
    if (hours > 12) hours -= 12;
  } else if (hours == 0) {
    hours = 12;
  }
  // Log Time as Formated Time
  char timeBuffer[9];
  sprintf(timeBuffer, "%02d:%02d:%02d", hours, minutes, seconds);

  // Decode Day Of Week
  String dayOfWeek;
  int day = timeClient.getDay();
  switch (day) {
    case 0: dayOfWeek = "Sunday"; break;
    case 1: dayOfWeek = "Monday"; break;
    case 2: dayOfWeek = "Tuesday"; break;
    case 3: dayOfWeek = "Wednesday"; break;
    case 4: dayOfWeek = "Thursday"; break;
    case 5: dayOfWeek = "Friday"; break;
    case 6: dayOfWeek = "Saturday"; break;
  }
  time_t rawTime = timeClient.getEpochTime();
  struct tm* timeInfo = localtime(&rawTime);

  int date = timeInfo->tm_mday;
  int month = timeInfo->tm_mon;  // 0 = Jan, 3 = April, etc.

  String suffix = "th";
  if (date % 10 == 1 && date != 11) suffix = "st";
  else if (date % 10 == 2 && date != 12) suffix = "nd";
  else if (date % 10 == 3 && date != 13) suffix = "rd";

  const char* months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
  };

  String fullDate = String(date) + suffix + " " + months[month];

  // u8g2.setFont(u8g2_font_osr18_tf);
  u8g2.setFont(u8g2_font_ncenB14_tr);

  u8g2.setCursor(15, 20);
  u8g2.print(timeBuffer);

  u8g2.setFont(u8g2_font_6x10_mf);
  u8g2.print(period);
  u8g2.setCursor(5, 40);
  u8g2.setFont(u8g2_font_timR10_tf);
  u8g2.print(dayOfWeek);
  u8g2.setFont(u8g2_font_timR10_tf);
  u8g2.setCursor(80, 40);
  u8g2.print(fullDate);

  if (hours == 4 && minutes == 20) {

    u8g2.clearBuffer();
    u8g2.setDrawColor(1);
    u8g2.drawBox(0, 0, 127, 63);
    u8g2.setCursor(30, 25);
    u8g2.setDrawColor(0);
    u8g2.setFont(u8g2_font_fub14_tf);
    u8g2.print("4:20");
    u8g2.setCursor(30, 40);
    u8g2.print("Bitches");

    for (int i = 0; i < NUMPIXELS; i++) {
      pixels.setPixelColor(i, 0, 255, 0);  // Green
    }
    pixels.show();

    u8g2.sendBuffer();
  }
}

void weather() {
  // Display Weather (NOT CURRANTLY WORKING BUTTON NOT WORKING)

  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(url);
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      DynamicJsonDocument doc(1024);
      deserializeJson(doc, payload);
      weatherDescription = doc["weather"][0]["description"].as<String>();
      temperature = doc["main"]["temp"].as<float>();
      humidity = doc["main"]["humidity"].as<float>();
      u8g2.clearBuffer();
      u8g2.setCursor(5, 12);
      u8g2.print(weatherDescription);
      u8g2.setCursor(10, 30);
      u8g2.print("Temp: " + String(temperature) + " C");
      u8g2.setCursor(10, 50);
      u8g2.print("Humidity: " + String(humidity) + " %");
    } else {
      u8g2.setCursor(10, 10);
      u8g2.print("Failed to fetch");
      u8g2.setCursor(10, 30);
      u8g2.print("weather data.");
    }
    http.end();
    u8g2.sendBuffer();
    delay(3000);
  } else {
    u8g2.clearBuffer();
    u8g2.setCursor(10, 10);
    u8g2.print("No Wi-Fi connection");
    u8g2.sendBuffer();
    delay(2000);
  }
}


void buttons() {
  unsigned long currentTime = millis();

  button1 = digitalRead(BUTTON1);
  button2 = digitalRead(BUTTON2);

  if (button1 == LOW) {
    if (!button1Pressed) {
      button1Pressed = true;
      pressStartTime = currentTime;
    }
  } else {
    if (button1Pressed) {
      unsigned long pressDuration = currentTime - pressStartTime;
      if (pressDuration >= longHold) ledMode = 0;
      else if (pressDuration >= shortHold) ledMode = 5;
      button1Pressed = false;
    }
  }

  // BUTTON1: cycles modes on press (goes LOW when pressed)
  if (button1 != button1State) {
    button1State = button1;
    if (button1 == LOW) {
      ledMode = (ledMode + 1) % 6;
      delay(10);  // debounce
    }
  }
  if (button2 != button2State) {
    button2State = button2;
      delay(10);  // debounce
    weather();
  }
}


void temps() {
  sensors_event_t event;

  // Read temperature
  dht.temperature().getEvent(&event);
  temp = event.temperature;

  // Draw temperature
  u8g2.setCursor(5, 55);
  u8g2.print("T = ");
  u8g2.print(temp);
  u8g2.print("c");

  // Read humidity
  dht.humidity().getEvent(&event);
  humid = event.relative_humidity;

  // Draw humidity
  u8g2.setCursor(75, 55);
  u8g2.print("H = ");
  u8g2.print(humid);
  u8g2.print("%");
}

void updateLEDMode() {
  unsigned long currentTime = millis();  // Get the current time

  switch (ledMode) {
    case 0:  // LED OFF

      for (int i = 0; i < NUMPIXELS; i++) {
        pixels.setPixelColor(i, 0);  // Off
      }
      pixels.show();
      break;
    case 1:  // Solid White LED

      for (int i = 0; i < NUMPIXELS; i++) {
        pixels.setPixelColor(i, 255, 255, 255);  //WHITE
      }
      pixels.show();

      break;
    case 2:  // Strobe White LED

      // Strobe flashing mode
      if (currentTime - lastFlashTime >= 25) {  //blink 50x per second
        // Toggle the LED state
        static bool flashState = false;  // Tracks the ON/OFF state of the flashing
        flashState = !flashState;

        if (flashState) {
          for (int i = 0; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 255, 255, 255);  // WHITE STROBE
          }
        } else {
          for (int i = 0; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 0);  // Off
          }
        }
        pixels.show();
        lastFlashTime = currentTime;  // Update the last flash time
      }
      break;
    case 3:  // Solid Green Led

      for (int i = 0; i < NUMPIXELS; i++) {
        pixels.setPixelColor(i, 0, 255, 0);  // GREEN
      }
      pixels.show();
      break;
    case 4:  // Strobe Green LED

      // Green flashing mode
      if (currentTime - lastFlashTime >= 200) {  //blink 5x per second
        // Toggle the LED state
        static bool flashState = false;  // Tracks the ON/OFF state of the flashing
        flashState = !flashState;

        if (flashState) {
          for (int i = 0; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 0, 255, 0);  // GREEN STROBE
          }
        } else {
          for (int i = 0; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 0);  // Off
          }
        }
        pixels.show();

        lastFlashTime = currentTime;  // Update the last flash time
      }
      break;
    case 5:
      // 50 flashing mode
      if (currentTime - lastFlashTime >= 100) {  // blink 5x per second
        static bool flashState = false;          // Tracks ON/OFF state
        flashState = !flashState;

        int half = NUMPIXELS / 2;

        if (flashState) {
          // Left side blue, right side red
          for (int i = 0; i < half; i++) {
            pixels.setPixelColor(i, 0, 0, 255);  // Blue
          }
          for (int i = half; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 255, 0, 0);  // Red
          }
        } else {
          // Left side red, right side blue
          for (int i = 0; i < half; i++) {
            pixels.setPixelColor(i, 255, 0, 0);  // Red
          }
          for (int i = half; i < NUMPIXELS; i++) {
            pixels.setPixelColor(i, 0, 0, 255);  // Blue
          }
        }

        pixels.show();
        lastFlashTime = currentTime;
      }
  }
}
