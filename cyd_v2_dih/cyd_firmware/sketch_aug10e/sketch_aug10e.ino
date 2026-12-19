#include <TFT_eSPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <SPI.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <esp_arduino_version.h>
#include <Preferences.h>
#include "skull.h"
#include "ios_ble_arr.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
TFT_eSPI tft = TFT_eSPI();
Preferences prefs;

// ---------------- Pins (unchanged from your original) ----------------
const int CLK = 26;
const int DT  = 25;
const int SW  = 27;

const int buttonPin  = 32;
const int buttonPin2 = 14;
bool haspressed  = false;
bool haspressed1 = false;

const int led1 = 4;
const int led2 = 5;
const int led3 = 19;

// ---------------- WiFi ----------------
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

#define MAX_NETWORKS 5
struct WifiNetwork {
  String ssid;
  String pass;
};
WifiNetwork savedNetworks[MAX_NETWORKS];
int savedCount = 0;
//----------------- BLE functions---------------

#if defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32C2) || defined(CONFIG_IDF_TARGET_ESP32S3)
#define MAX_TX_POWER ESP_PWR_LVL_P21  // ESP32C3 ESP32C2 ESP32S3
#elif defined(CONFIG_IDF_TARGET_ESP32H2) || defined(CONFIG_IDF_TARGET_ESP32C6)
#define MAX_TX_POWER ESP_PWR_LVL_P20  // ESP32H2 ESP32C6
#else
#define MAX_TX_POWER ESP_PWR_LVL_P9   // Default
#endif

BLEAdvertising *pAdvertising;  // global variable
uint32_t delayMilliseconds = 1000;

// ---------------- Menu state ----------------
int selected = 0;
int sn = 1;
int size = 8;
String menus[6] = {"Settings", "Games", "BLE functions", "N/A", "N/A", "N/A"};

bool enterPressed = false;
int lastCLK;

// A MenuAction is just a void-no-args function. Every submenu action
// (wifiScanAndConnect, tetrisGame, a showStub wrapper, etc.) fits this
// shape, so one menu runner can drive any menu in the project.
typedef void (*MenuAction)();

// ============================================================================
// SETUP
// ============================================================================
void setup() {
  Serial.begin(115200);

  BLEDevice::init("AirPods 69");

  esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, MAX_TX_POWER);
  
  BLEServer *pServer = BLEDevice::createServer();
  pAdvertising = pServer->getAdvertising();

  esp_bd_addr_t null_addr = {0xFE, 0xED, 0xC0, 0xFF, 0xEE, 0x69};
  pAdvertising->setDeviceAddress(null_addr, BLE_ADDR_TYPE_RANDOM);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(buttonPin2, INPUT_PULLUP);
  pinMode(led1, OUTPUT);
  pinMode(led2, OUTPUT);
  pinMode(led3, OUTPUT);

  pinMode(CLK, INPUT);
  pinMode(DT, INPUT);
  pinMode(SW, INPUT_PULLUP);
  lastCLK = digitalRead(CLK);

  tft.init();
  tft.setRotation(1);
  tft.setTextFont(2);
  tft.fillScreen(TFT_BLACK);

  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED failed");
    while (1);
  }
  display.clearDisplay();
  display.drawBitmap(0, 0, skullBitmap, 128, 64, WHITE);
  display.display();

  // Load saved WiFi networks from flash and try to auto-connect
  loadSavedNetworks();
  autoConnectWifi();

  drawMenuScreen("CYBERDECK", menus, size, selected);
}

// ============================================================================
// MAIN LOOP
// ============================================================================
void loop() {
  mainmenu();


  if (enterPressed) {
    enterPressed = false;
    dispatchSelection();
    // whatever we just ran (wifi menu / game) took over the screen -
    // redraw the main menu when we come back
    drawMenuScreen("CYBERDECK", menus, size, selected);
  }
}

// ============================================================================
// ONE function draws every menu/list screen - main menu and all submenus
// call this instead of each having their own drawing code.
// sel is 0-indexed. Handles scrolling window + highlight + truncation.
// ============================================================================
void drawMenuScreen(String title, String items[], int count, int sel) {
  int visibleRows = 7;
  int winStart = 0;
  if (sel >= winStart + visibleRows) winStart = sel - visibleRows + 1;
  if (sel < winStart) winStart = sel;

  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(3);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(title, 30, 20);
  tft.drawRect(10, 70, 460, 240, TFT_WHITE);
  tft.drawRect(455, 75, 10, 230, TFT_WHITE);

  tft.setTextFont(1); // smaller font for list rows - title above stays on the larger font
  for (int row = 0; row < visibleRows; row++) {
    int idx = row + winStart;
    int y = 75 + row * 30;
    if (idx >= count) {
      tft.fillRect(20, y, 425, 30, TFT_BLACK);
      continue;
    }
    tft.setTextSize(3);
    String label = items[idx];
    if (label.length() > 22) label = label.substring(0, 20) + "..";
    if (idx == sel) {
      tft.fillRect(20, y, 425, 30, TFT_WHITE);
      tft.setTextColor(TFT_BLACK, TFT_WHITE);
    } else {
      tft.fillRect(20, y, 425, 30, TFT_BLACK);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
    }
    tft.drawString(label, 20, y + 3);
  }
}

// ============================================================================
// MAIN MENU NAVIGATION (0-indexed: selected ranges 0..size-1)
// ============================================================================
void mainmenu() {
  int currentCLK = digitalRead(CLK);

  if (currentCLK != lastCLK && currentCLK == HIGH) {
    if (digitalRead(DT) != currentCLK) {
      if (selected + 1 < size) {
        selected++;
        drawMenuScreen("CYBERDECK", menus, size, selected);
      }
    } else {
      if (selected - 1 >= 0) {
        selected--;
        drawMenuScreen("CYBERDECK", menus, size, selected);
      }
    }
  }
  lastCLK = currentCLK;

  static bool swWasLow = false;
  if (digitalRead(SW) == LOW) {
    if (!swWasLow) {
      enterPressed = true;
      swWasLow = true;
    }
  } else {
    swWasLow = false;
  }

  if (digitalRead(buttonPin) == HIGH && haspressed == false) {
    if (selected + 1 < size) {
      selected++;
      drawMenuScreen("CYBERDECK", menus, size, selected);
    }
    haspressed = true;
  }
  if (digitalRead(buttonPin2) == HIGH && haspressed1 == false) {
    if (selected - 1 >= 0) {
      selected--;
      drawMenuScreen("CYBERDECK", menus, size, selected);
    }
    haspressed1 = true;
  }
  if (digitalRead(buttonPin) == LOW && haspressed == true) {
    haspressed = false;
  }
  if (digitalRead(buttonPin2) == LOW && haspressed1 == true) {
    haspressed1 = false;
  }
}

void menu_smile() {
  if (sn == 1) {
    display.clearDisplay();
    display.drawBitmap(1, 0, skullBitmap, 128, 64, WHITE);
    display.display();
  }
  if (sn == 100000) {
    display.clearDisplay();
    display.drawBitmap(1, 1, skullBitmap, 128, 64, WHITE);
    display.display();
  }
  if (sn == 200000) {
    display.clearDisplay();
    display.drawBitmap(0, 0, skullBitmap, 128, 64, WHITE);
    display.display();
  }
  if (sn == 300000) {
    display.clearDisplay();
    display.drawBitmap(-1, 0, skullBitmap, 128, 64, WHITE);
    display.display();
  }
  if (sn == 400000) {
    display.clearDisplay();
    display.drawBitmap(-1, -1, skullBitmap, 128, 64, WHITE);
    display.display();
    sn = 0;
  }
  sn++;
}

// ============================================================================
// DISPATCH - what happens when you press SW on the main menu.
// Same pattern as every submenu: one action per menu item, matched by index.
// ============================================================================

// TO MAKE STUB
//~~~~~~~~~~~~~~~~
//void ExampleStub() { showStub("Example functions"); }

MenuAction mainMenuActions[6] = {
  settingsMenu, gamesMenu, bleFunctions,
  nullptr, nullptr, nullptr
};

void dispatchSelection() {
  if (selected >= 0 && selected < size && mainMenuActions[selected] != nullptr) {
    mainMenuActions[selected]();
  }
}

// ============================================================================
// SETTINGS / GAMES / WIFI MENUS - each is just a label list + action list
// handed to the generic runMenu(). Add a new item to any of these by adding
// one label and one function pointer - no new menu-loop code needed.
// ============================================================================
void lightStub() { showStub("Light"); }

void settingsMenu() {
  display.clearDisplay();
  display.fillRect(0, 0, 32, 64, WHITE);
  display.fillRect(96, 0, 32, 64, WHITE);
  display.drawBitmap(32, 1, settings_bitmap, 64, 64, WHITE);
  display.display();
  String items[3]     = {"WiFi", "Light", "Back"};
  MenuAction actions[3] = {wifiMenu, lightStub, nullptr};
  runMenu("Settings", items, actions, 3);
}

void gamesMenu() {
  String items[3]     = {"Tetris", "Pong", "Back"};
  MenuAction actions[3] = {tetrisGame, pongGame, nullptr};
  runMenu("Games", items, actions, 3);
}

void bleFunctions() { 
  String items[2]     = {"IOS Spam", "Back"};
  MenuAction actions[2] = {iosspam, nullptr};
  runMenu("Settings", items, actions, 2);
}

void wifiMenu() {
  display.clearDisplay();
  display.fillRect(0, 0, 32, 64, WHITE);
  display.fillRect(96, 0, 32, 64, WHITE);
  display.drawBitmap(32, 1, wifi_fullstrength_symbol_bitmap, 64, 64, WHITE);
  display.display();
  String items[4]     = {"Scan & Connect", "Saved Networks", "Add Manually", "Back"};
  MenuAction actions[4] = {wifiScanAndConnect, wifiSavedNetworksMenu, wifiAddNetworkManually, nullptr};
  runMenu("WiFi", items, actions, 4);
}

void showStub(String name) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(name + " - not built yet", 20, 100);
  tft.drawString("Hold right button to go back", 20, 140);
  waitForBack();
}

// Blocks until buttonPin2 is held down, used by simple stub screens
void waitForBack() {
  while (true) {
    if (digitalRead(buttonPin2) == HIGH) {
      delay(300);
      return;
    }
    delay(20);
  }
}

// ============================================================================
// GENERIC MENU RUNNER
// Pass a title, item labels, and a matching array of functions to call -
// this replaces having a separate hand-written function for every submenu.
// A nullptr entry means "this item exits the menu" (used for "Back").
// ============================================================================
void runMenu(String title, String items[], MenuAction actions[], int count) {
  while (true) {
    int choice = selectFromList(title, items, count);
    if (choice == -1) return;                 // backed out via button
    if (actions[choice] == nullptr) return;    // chose a "Back" item
    actions[choice]();
  }
}

int selectFromList(String title, String items[], int count) {
  int sel = 0;
  bool needsRedraw = true;
  int localLastCLK = digitalRead(CLK);
  bool swWasLow = false;
  unsigned long lastActionTime = 0;
  const unsigned long actionCooldown = 180; // non-blocking debounce, doesn't freeze CLK reads

  while (true) {
    if (needsRedraw) {
      drawMenuScreen(title, items, count, sel);
      needsRedraw = false;
    }

    int currentCLK = digitalRead(CLK);
    if (currentCLK != localLastCLK && currentCLK == HIGH) {
      if (digitalRead(DT) != currentCLK) {
        if (sel + 1 < count) sel++;
      } else {
        if (sel - 1 >= 0) sel--;
      }
      needsRedraw = true;
    }
    localLastCLK = currentCLK;

    bool cooldownOver = (millis() - lastActionTime > actionCooldown);

    if (digitalRead(SW) == LOW) {
      if (!swWasLow && cooldownOver) {
        swWasLow = true;
        lastActionTime = millis();
        return sel;
      }
    } else {
      swWasLow = false;
    }

    if (digitalRead(buttonPin) == HIGH && cooldownOver) {
      lastActionTime = millis();
      return -1; // back
    }
  }
}

// ============================================================================
// ON-SCREEN KEYBOARD
// Rotate = move through characters, Click = add character,
// buttonPin = backspace, buttonPin2 = confirm/done
// ============================================================================
const String KB_CHARSET = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%^&*()-_=+.,";

String onScreenKeyboard(String prompt) {
  String typed = "";
  int charIndex = 0;
  int localLastCLK = digitalRead(CLK);
  bool swWasLow = false;
  bool needsRedraw = true;
  unsigned long lastActionTime = 0;
  const unsigned long actionCooldown = 150;

  while (true) {
    if (needsRedraw) {
      tft.fillScreen(TFT_BLACK);
      tft.setTextSize(3);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString(prompt, 30, 20);
      tft.drawRect(10, 70, 460, 240, TFT_WHITE);
      tft.drawRect(455, 75, 10, 230, TFT_WHITE);

      // typed text so far
      tft.setTextSize(1);
      String shown = typed;
      if (shown.length() > 55) shown = shown.substring(shown.length() - 55);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString(shown, 25, 85);

      // character picker window, styled like main menu rows
      int windowSize = 9;
      int half = windowSize / 2;
      tft.setTextSize(2);
      for (int i = 0; i < windowSize; i++) {
        int idx = charIndex - half + i;
        String ch = " ";
        if (idx >= 0 && idx < (int)KB_CHARSET.length()) {
          ch = String(KB_CHARSET[idx]);
          if (ch == " ") ch = "_";
        }
        int x = 40 + i * 45;
        if (i == half) {
          tft.fillRect(x - 5, 140, 40, 40, TFT_WHITE);
          tft.setTextColor(TFT_BLACK, TFT_WHITE);
        } else {
          tft.fillRect(x - 5, 140, 40, 40, TFT_BLACK);
          tft.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        tft.drawString(ch, x, 148);
      }

      tft.setTextSize(1);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString("Rotate: pick char   Click: add char", 20, 230);
      tft.drawString("Left btn: backspace   Right btn: done", 20, 250);
      needsRedraw = false;
    }

    int currentCLK = digitalRead(CLK);
    if (currentCLK != localLastCLK && currentCLK == HIGH) {
      if (digitalRead(DT) != currentCLK) {
        if (charIndex + 1 < (int)KB_CHARSET.length()) charIndex++;
      } else {
        if (charIndex - 1 >= 0) charIndex--;
      }
      needsRedraw = true;
    }
    localLastCLK = currentCLK;

    bool cooldownOver = (millis() - lastActionTime > actionCooldown);

    if (digitalRead(SW) == LOW) {
      if (!swWasLow && cooldownOver) {
        swWasLow = true;
        lastActionTime = millis();
        typed += KB_CHARSET[charIndex];
        needsRedraw = true;
      }
    } else {
      swWasLow = false;
    }

    if (digitalRead(buttonPin) == HIGH && cooldownOver) {
      lastActionTime = millis();
      if (typed.length() > 0) typed.remove(typed.length() - 1);
      needsRedraw = true;
    }

    if (digitalRead(buttonPin2) == HIGH && cooldownOver) {
      lastActionTime = millis();
      return typed;
    }
  }
}

// ============================================================================
// WIFI - SAVED NETWORK STORAGE (flash / NVS via Preferences)
// ============================================================================
void loadSavedNetworks() {
  prefs.begin("wificreds", true); // read-only
  savedCount = prefs.getInt("count", 0);
  if (savedCount > MAX_NETWORKS) savedCount = MAX_NETWORKS;
  for (int i = 0; i < savedCount; i++) {
    savedNetworks[i].ssid = prefs.getString(("ssid" + String(i)).c_str(), "");
    savedNetworks[i].pass = prefs.getString(("pass" + String(i)).c_str(), "");
  }
  prefs.end();
}

void persistSavedNetworks() {
  prefs.begin("wificreds", false); // read-write
  prefs.putInt("count", savedCount);
  for (int i = 0; i < savedCount; i++) {
    prefs.putString(("ssid" + String(i)).c_str(), savedNetworks[i].ssid);
    prefs.putString(("pass" + String(i)).c_str(), savedNetworks[i].pass);
  }
  prefs.end();
}

// Adds a network, or updates the password if that SSID is already saved.
// If storage is full, overwrites the oldest (index 0) entry.
void addOrUpdateNetwork(String newSsid, String newPass) {
  for (int i = 0; i < savedCount; i++) {
    if (savedNetworks[i].ssid == newSsid) {
      savedNetworks[i].pass = newPass;
      persistSavedNetworks();
      return;
    }
  }
  if (savedCount < MAX_NETWORKS) {
    savedNetworks[savedCount].ssid = newSsid;
    savedNetworks[savedCount].pass = newPass;
    savedCount++;
  } else {
    // shift everything down, drop oldest, add new at the end
    for (int i = 0; i < MAX_NETWORKS - 1; i++) {
      savedNetworks[i] = savedNetworks[i + 1];
    }
    savedNetworks[MAX_NETWORKS - 1].ssid = newSsid;
    savedNetworks[MAX_NETWORKS - 1].pass = newPass;
  }
  persistSavedNetworks();
}

// Tries each saved network in order, ~6 seconds per attempt, stops at first success
bool autoConnectWifi() {
  for (int i = 0; i < savedCount; i++) {
    if (tryConnect(savedNetworks[i].ssid, savedNetworks[i].pass, 6000)) {
      return true;
    }
  }
  return false;
}

// Blocking connect attempt with a timeout (ms). Returns true on success.
bool tryConnect(String netSsid, String netPass, unsigned long timeoutMs) {
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_STA);
  if (netPass.length() == 0) {
    WiFi.begin(netSsid.c_str());
  } else {
    WiFi.begin(netSsid.c_str(), netPass.c_str());
  }

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(250);
  }
  return WiFi.status() == WL_CONNECTED;
}

// ============================================================================
// WIFI SUBMENU SCREENS (wifiMenu itself is defined earlier, next to
// settingsMenu/gamesMenu, since it's just another runMenu() call)
// ============================================================================

void wifiScanAndConnect() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Scanning...", 20, 100);

  int n = WiFi.scanNetworks();
  if (n <= 0) {
    tft.fillScreen(TFT_BLACK);
    tft.drawString("No networks found", 20, 100);
    tft.setTextSize(1);
    tft.drawString("Hold right button to go back", 20, 140);
    waitForBack();
    return;
  }
  if (n > 15) n = 15; // keep list manageable

  String items[16];
  for (int i = 0; i < n; i++) {
    items[i] = WiFi.SSID(i) + "  (" + String(WiFi.RSSI(i)) + "dBm)";
  }
  items[n] = "Back";

  int choice = selectFromList("Select network", items, n + 1);
  if (choice == -1 || choice == n) return;

  String chosenSsid = WiFi.SSID(choice);
  String pass = "";
  bool isOpen = (WiFi.encryptionType(choice) == WIFI_AUTH_OPEN);
  if (!isOpen) {
    pass = onScreenKeyboard("Password for " + chosenSsid);
  }

  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.drawString("Connecting...", 20, 100);

  bool ok = tryConnect(chosenSsid, pass, 10000);

  tft.fillScreen(TFT_BLACK);
  if (ok) {
    tft.drawString("Connected!", 20, 80);
    tft.setTextSize(1);
    tft.drawString(WiFi.localIP().toString(), 20, 120);
    addOrUpdateNetwork(chosenSsid, pass);
    tft.drawString("Saved for auto-connect", 20, 140);
  } else {
    tft.drawString("Connect failed", 20, 80);
  }
  tft.setTextSize(1);
  tft.drawString("Hold right button to go back", 20, 200);
  waitForBack();
}

void wifiSavedNetworksMenu() {
  if (savedCount == 0) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString("No saved networks", 20, 100);
    tft.setTextSize(1);
    tft.drawString("Hold right button to go back", 20, 140);
    waitForBack();
    return;
  }

  String items[MAX_NETWORKS + 1];
  for (int i = 0; i < savedCount; i++) items[i] = savedNetworks[i].ssid;
  items[savedCount] = "Back";

  int choice = selectFromList("Saved networks", items, savedCount + 1);
  if (choice == -1 || choice == savedCount) return;

  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.drawString("Connecting...", 20, 100);

  bool ok = tryConnect(savedNetworks[choice].ssid, savedNetworks[choice].pass, 10000);

  tft.fillScreen(TFT_BLACK);
  if (ok) {
    tft.drawString("Connected!", 20, 80);
    tft.setTextSize(1);
    tft.drawString(WiFi.localIP().toString(), 20, 120);
  } else {
    tft.drawString("Connect failed", 20, 80);
  }
  tft.setTextSize(1);
  tft.drawString("Hold right button to go back", 20, 200);
  waitForBack();
}

void wifiAddNetworkManually() {
  String netSsid = onScreenKeyboard("Enter SSID");
  if (netSsid.length() == 0) return;
  String netPass = onScreenKeyboard("Enter password");

  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.drawString("Connecting...", 20, 100);

  bool ok = tryConnect(netSsid, netPass, 10000);

  tft.fillScreen(TFT_BLACK);
  if (ok) {
    tft.drawString("Connected!", 20, 80);
    addOrUpdateNetwork(netSsid, netPass);
    tft.setTextSize(1);
    tft.drawString("Saved for auto-connect", 20, 120);
  } else {
    tft.drawString("Connect failed", 20, 80);
    tft.setTextSize(1);
    tft.drawString("Save anyway? Click=yes Left btn=no", 20, 120);
    bool swWasLow = false;
    while (true) {
      if (digitalRead(SW) == LOW && !swWasLow) {
        addOrUpdateNetwork(netSsid, netPass);
        tft.drawString("Saved.", 20, 150);
        delay(500);
        break;
      }
      if (digitalRead(buttonPin) == HIGH) break;
      delay(15);
    }
  }
  tft.setTextSize(1);
  tft.drawString("Hold right button to go back", 20, 200);
  waitForBack();
}
//============================================================================
//IOS SPAM
//============================================================================
//
void iosspam() {

  // First generate fake random MAC
  esp_bd_addr_t dummy_addr = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  for (int i = 0; i < 6; i++){
    dummy_addr[i] = random(256);


    if (i == 0){
      dummy_addr[i] |= 0xF0;
    }
  }

  BLEAdvertisementData oAdvertisementData = BLEAdvertisementData();


  int device_choice = random(2);
  if (device_choice == 0){
    int index = random(17);
    #ifdef ESP_ARDUINO_VERSION_MAJOR
      #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
          oAdvertisementData.addData(String((char*)DEVICES[index], 31));
      #else
          oAdvertisementData.addData(std::string((char*)DEVICES[index], 31));
      #endif
    #endif
  } else {
    int index = random(13);
    #ifdef ESP_ARDUINO_VERSION_MAJOR
      #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
          oAdvertisementData.addData(String((char*)SHORT_DEVICES[index], 23));
      #else
          oAdvertisementData.addData(std::string((char*)SHORT_DEVICES[index], 23));
      #endif
    #endif
  }

  int adv_type_choice = random(3);
  if (adv_type_choice == 0){
    pAdvertising->setAdvertisementType(ADV_TYPE_IND);
  } else if (adv_type_choice == 1){
    pAdvertising->setAdvertisementType(ADV_TYPE_SCAN_IND);
  } else {
    pAdvertising->setAdvertisementType(ADV_TYPE_NONCONN_IND);
  }

  // Set the device address, advertisement data
  pAdvertising->setDeviceAddress(dummy_addr, BLE_ADDR_TYPE_RANDOM);
  pAdvertising->setAdvertisementData(oAdvertisementData);

  Serial.println("Sending Advertisement...");
  pAdvertising->start();
  delay(delayMilliseconds); // delay for delayMilliseconds ms
  pAdvertising->stop();

  // Random signal strength increases the difficulty of tracking the signal
  int rand_val = random(100);  // Generate a random number between 0 and 99
  if (rand_val < 70) {  // 70% probability
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, MAX_TX_POWER);
  } else if (rand_val < 85) {  // 15% probability
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, (esp_power_level_t)(MAX_TX_POWER - 1));
  } else if (rand_val < 95) {  // 10% probability
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, (esp_power_level_t)(MAX_TX_POWER - 2));
  } else if (rand_val < 99) {  // 4% probability
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, (esp_power_level_t)(MAX_TX_POWER - 3));
  } else {  // 1% probability
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, (esp_power_level_t)(MAX_TX_POWER - 4));
  }
}
// ============================================================================
// TETRIS
// ============================================================================
// Playfield is drawn inside the same box as the menu: box spans roughly
// x:10-470, y:70-310 on screen. We use a grid of 12 columns x 20 rows.
#define T_COLS 12
#define T_ROWS 20
uint8_t tetrisGrid[T_ROWS][T_COLS]; // 0 = empty, 1-7 = piece color id

int tetrisBoxX = 20;
int tetrisBoxY = 75;
int tetrisCell = 18;

uint16_t tetrisColors[8] = {
  TFT_BLACK, TFT_CYAN, TFT_YELLOW, TFT_MAGENTA,
  TFT_GREEN, TFT_RED, TFT_BLUE, TFT_ORANGE
};

// 7 tetrominoes, each with 4 rotation states, each state is a 4x4 grid (16 bits)
const uint16_t TETROMINOES[7][4] = {
  // I
  {0x0F00, 0x2222, 0x00F0, 0x4444},
  // O
  {0x6600, 0x6600, 0x6600, 0x6600},
  // T
  {0x4E00, 0x4C40, 0x0E40, 0x4640},
  // S
  {0x6C00, 0x4620, 0x06C0, 0x8C40},
  // Z
  {0xC600, 0x2640, 0x0C60, 0x4C80},
  // J
  {0x8E00, 0x6440, 0x0E20, 0x44C0},
  // L
  {0x2E00, 0x4460, 0x0E80, 0xC440}
};

int curPiece, curRot, curX, curY;
unsigned long lastFall;
int fallInterval = 600;
long tetrisScore = 0;

bool tetrisCellFilled(int piece, int rot, int px, int py) {
  int bit = py * 4 + px;
  return (TETROMINOES[piece][rot] >> (15 - bit)) & 1;
}

bool tetrisCollides(int piece, int rot, int atX, int atY) {
  for (int py = 0; py < 4; py++) {
    for (int px = 0; px < 4; px++) {
      if (tetrisCellFilled(piece, rot, px, py)) {
        int gx = atX + px;
        int gy = atY + py;
        if (gx < 0 || gx >= T_COLS || gy >= T_ROWS) return true;
        if (gy >= 0 && tetrisGrid[gy][gx] != 0) return true;
      }
    }
  }
  return false;
}

void tetrisSpawn() {
  curPiece = random(0, 7);
  curRot = 0;
  curX = T_COLS / 2 - 2;
  curY = -2;
}

void tetrisLockPiece() {
  for (int py = 0; py < 4; py++) {
    for (int px = 0; px < 4; px++) {
      if (tetrisCellFilled(curPiece, curRot, px, py)) {
        int gx = curX + px;
        int gy = curY + py;
        if (gy >= 0 && gy < T_ROWS && gx >= 0 && gx < T_COLS) {
          tetrisGrid[gy][gx] = curPiece + 1;
        }
      }
    }
  }
  // clear full lines
  for (int row = T_ROWS - 1; row >= 0; row--) {
    bool full = true;
    for (int c = 0; c < T_COLS; c++) {
      if (tetrisGrid[row][c] == 0) { full = false; break; }
    }
    if (full) {
      for (int r2 = row; r2 > 0; r2--) {
        for (int c = 0; c < T_COLS; c++) tetrisGrid[r2][c] = tetrisGrid[r2 - 1][c];
      }
      for (int c = 0; c < T_COLS; c++) tetrisGrid[0][c] = 0;
      tetrisScore += 100;
      row++; // recheck same row index after shift
    }
  }
}

void tetrisDrawGrid() {
  tft.fillRect(tetrisBoxX - 5, tetrisBoxY - 5, T_COLS * tetrisCell + 10, T_ROWS * tetrisCell + 10, TFT_BLACK);
  for (int r = 0; r < T_ROWS; r++) {
    for (int c = 0; c < T_COLS; c++) {
      if (tetrisGrid[r][c] != 0) {
        int x = tetrisBoxX + c * tetrisCell;
        int y = tetrisBoxY + r * tetrisCell;
        tft.fillRect(x, y, tetrisCell - 1, tetrisCell - 1, tetrisColors[tetrisGrid[r][c]]);
      }
    }
  }
  for (int py = 0; py < 4; py++) {
    for (int px = 0; px < 4; px++) {
      if (tetrisCellFilled(curPiece, curRot, px, py)) {
        int gx = curX + px;
        int gy = curY + py;
        if (gy >= 0) {
          int x = tetrisBoxX + gx * tetrisCell;
          int y = tetrisBoxY + gy * tetrisCell;
          tft.fillRect(x, y, tetrisCell - 1, tetrisCell - 1, tetrisColors[curPiece + 1]);
        }
      }
    }
  }
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Score: " + String(tetrisScore), tetrisBoxX + T_COLS * tetrisCell + 20, tetrisBoxY);
}

void tetrisGame() {
  for (int r = 0; r < T_ROWS; r++)
    for (int c = 0; c < T_COLS; c++)
      tetrisGrid[r][c] = 0;
  tetrisScore = 0;
  fallInterval = 600;
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Rotate:move  Click:rotate  Left:drop  Hold Right:exit", 20, 20);
  randomSeed(millis());
  tetrisSpawn();
  lastFall = millis();

  int localLastCLK = digitalRead(CLK);
  bool swWasLow = false;
  unsigned long btn2HoldStart = 0;
  bool btn2WasHigh = false;

  while (true) {
    // exit on long-hold of buttonPin2
    if (digitalRead(buttonPin2) == HIGH) {
      if (!btn2WasHigh) {
        btn2HoldStart = millis();
        btn2WasHigh = true;
      } else if (millis() - btn2HoldStart > 500) {
        tft.setRotation(1);
        return; // exit game
      }
    } else {
      btn2WasHigh = false;
    }

    int currentCLK = digitalRead(CLK);
    if (currentCLK != localLastCLK && currentCLK == HIGH) {
      int dir = (digitalRead(DT) != currentCLK) ? 1 : -1;
      if (!tetrisCollides(curPiece, curRot, curX + dir, curY)) curX += dir;
    }
    localLastCLK = currentCLK;

    if (digitalRead(SW) == LOW) {
      if (!swWasLow) {
        swWasLow = true;
        int newRot = (curRot + 1) % 4;
        if (!tetrisCollides(curPiece, newRot, curX, curY)) curRot = newRot;
      }
    } else {
      swWasLow = false;
    }

    // soft drop while left button held
    unsigned long effectiveInterval = fallInterval;
    if (digitalRead(buttonPin) == HIGH) effectiveInterval = 60;

    if (millis() - lastFall > effectiveInterval) {
      lastFall = millis();
      if (!tetrisCollides(curPiece, curRot, curX, curY + 1)) {
        curY++;
      } else {
        tetrisLockPiece();
        tetrisSpawn();
        if (tetrisCollides(curPiece, curRot, curX, curY)) {
          // game over
          tft.fillScreen(TFT_BLACK);
          tft.setTextSize(2);
          tft.drawString("GAME OVER", 60, 100);
          tft.setTextSize(1);
          tft.drawString("Score: " + String(tetrisScore), 60, 140);
          tft.drawString("Hold right button to go back", 60, 170);
          waitForBack();
          return;
        }
        if (fallInterval > 150) fallInterval -= 5; // gentle speed-up
      }
    }

    tetrisDrawGrid();
    delay(10);
  }
}

// ============================================================================
// PONG
// ============================================================================
int pongAreaX = 20, pongAreaY = 80, pongAreaW = 420, pongAreaH = 210;
float ballX, ballY, ballVX, ballVY;
int paddleLeftY, paddleRightY;
int paddleH = 50, paddleW = 8;
int scoreLeft, scoreRight;

void pongResetBall(int dir) {
  ballX = pongAreaX + pongAreaW / 2;
  ballY = pongAreaY + pongAreaH / 2;
  ballVX = 4 * dir;
  ballVY = (random(0, 2) == 0) ? 3 : -3;
}

void pongGame() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Rotate: move paddle   Hold Right button: exit", 20, 20);
  tft.drawRect(pongAreaX, pongAreaY, pongAreaW, pongAreaH, TFT_WHITE);

  paddleLeftY = pongAreaY + pongAreaH / 2 - paddleH / 2;
  paddleRightY = pongAreaY + pongAreaH / 2 - paddleH / 2;
  scoreLeft = 0;
  scoreRight = 0;
  randomSeed(millis());
  pongResetBall(1);

  int localLastCLK = digitalRead(CLK);
  unsigned long btn2HoldStart = 0;
  bool btn2WasHigh = false;
  unsigned long lastFrame = millis();

  while (true) {
    if (digitalRead(buttonPin2) == HIGH) {
      if (!btn2WasHigh) {
        btn2HoldStart = millis();
        btn2WasHigh = true;
      } else if (millis() - btn2HoldStart > 500) {
        return; // exit
      }
    } else {
      btn2WasHigh = false;
    }

    int currentCLK = digitalRead(CLK);
    if (currentCLK != localLastCLK && currentCLK == HIGH) {
      int dir = (digitalRead(DT) != currentCLK) ? 1 : -1;
      paddleLeftY += dir * 10;
      if (paddleLeftY < pongAreaY) paddleLeftY = pongAreaY;
      if (paddleLeftY + paddleH > pongAreaY + pongAreaH) paddleLeftY = pongAreaY + pongAreaH - paddleH;
    }
    localLastCLK = currentCLK;

    if (millis() - lastFrame > 20) {
      lastFrame = millis();

      // simple AI for right paddle - tracks ball with limited speed
      int paddleCenter = paddleRightY + paddleH / 2;
      if (paddleCenter < ballY - 5) paddleRightY += 3;
      else if (paddleCenter > ballY + 5) paddleRightY -= 3;
      if (paddleRightY < pongAreaY) paddleRightY = pongAreaY;
      if (paddleRightY + paddleH > pongAreaY + pongAreaH) paddleRightY = pongAreaY + pongAreaH - paddleH;

      ballX += ballVX;
      ballY += ballVY;

      if (ballY <= pongAreaY || ballY >= pongAreaY + pongAreaH) ballVY = -ballVY;

      // left paddle collision
      if (ballX <= pongAreaX + paddleW + 4 && ballY >= paddleLeftY && ballY <= paddleLeftY + paddleH && ballVX < 0) {
        ballVX = -ballVX;
      }
      // right paddle collision
      if (ballX >= pongAreaX + pongAreaW - paddleW - 4 && ballY >= paddleRightY && ballY <= paddleRightY + paddleH && ballVX > 0) {
        ballVX = -ballVX;
      }

      if (ballX < pongAreaX) {
        scoreRight++;
        pongResetBall(1);
      }
      if (ballX > pongAreaX + pongAreaW) {
        scoreLeft++;
        pongResetBall(-1);
      }

      pongDraw();
    }

    delay(5);
  }
}

void pongDraw() {
  tft.fillRect(pongAreaX + 1, pongAreaY + 1, pongAreaW - 2, pongAreaH - 2, TFT_BLACK);
  tft.fillRect(pongAreaX + 2, paddleLeftY, paddleW, paddleH, TFT_WHITE);
  tft.fillRect(pongAreaX + pongAreaW - paddleW - 2, paddleRightY, paddleW, paddleH, TFT_WHITE);
  tft.fillCircle((int)ballX, (int)ballY, 5, TFT_WHITE);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String(scoreLeft) + " - " + String(scoreRight), pongAreaX + pongAreaW / 2 - 20, pongAreaY - 40);
}
