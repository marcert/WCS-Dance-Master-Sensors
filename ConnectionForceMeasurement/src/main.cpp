// Hand unit (M5StickC Plus2 + Unit Weight / HX711): push/pull force of the connection plus the
// hand's acceleration, sent to the master over ESP-NOW (protocol v2, ../shared/wcs_protocol.h).
#include <M5GFX.h>
#include <M5Unified.h>
#include "HX711.h"  // load cell (Unit Weight)
#include "wcs_sensor_link.h"

// --- LOAD CELL PINS (UNIT WEIGHT) ---
#define HX711_DOUT_PIN 33
#define HX711_SCK_PIN  32

// Calibrated scale factor
#define SCALE_FACTOR 129.1f

// Send at least every 500 ms even when nothing changes. The link state on this unit is "a packet
// was delivered within the last 3 s" (wcsMasterConnected), so the heartbeat must stay well below
// that — also across the ~2 s a button tare blocks.
const uint32_t HEARTBEAT_MS = 500;

HX711 scale;
WcsHandPacket pkt;
uint8_t battery = 0;
bool shownConnected = false;

// Change detection: send only when a value moved (or on the heartbeat)
float lastSentWeight = -9999.0f;
float lastSentAx = 0.0f, lastSentAy = 0.0f, lastSentAz = 0.0f;
uint32_t lastSendTime = 0;
uint32_t lastBatCheck = 0;

// Small connection dot (8×8 px, top centre): green = connected, red = lost, blue = searching
void drawConnectionStatus(bool scanning = false) {
  uint16_t dotColor = scanning ? BLUE : (wcsMasterConnected() ? GREEN : RED);
  M5.Display.fillRect(150, 5, 8, 8, dotColor);
}

void clearStatusLine() { M5.Display.fillRect(0, 0, 145, 25, BLACK); }

// Zero the load cell. From the button: wait 1.5 s so the hand can let go of the unit first.
void tare(bool fromButton) {
  M5.Display.setTextColor(WHITE, BLACK);
  if (fromButton) {
    clearStatusLine();
    M5.Display.drawString("RELEASE...", 10, 5);
    delay(1500);
  }
  clearStatusLine();
  M5.Display.drawString("TARE...", 10, 5);

  if (scale.is_ready()) scale.read();  // discard two readings taken under load
  if (scale.is_ready()) scale.read();
  long zero_offset = scale.read_average(5);
  scale.set_offset(zero_offset);
  lastSentWeight = -9999.0f;  // force a packet with the new zero

  clearStatusLine();
  M5.Display.drawString("TARE OK!", 10, 5);
  delay(500);
  clearStatusLine();
}

void updateBattery() {
  lastBatCheck = millis();
  int batLevel = M5.Power.getBatteryLevel();
  // getBatteryLevel() may return -1 while no value is available → estimate from the voltage
  if (batLevel > 0 && batLevel <= 100) {
    battery = (uint8_t)batLevel;
  } else if (batLevel < 0) {
    float v = M5.Power.getBatteryVoltage() / 1000.0f;
    int estLevel = (int)((v - 3.3f) / (4.2f - 3.3f) * 100.0f);
    battery = (uint8_t)constrain(estLevel, 1, 100);
  }
  // batLevel == 0: keep the previous value

  uint16_t batColor = GREEN;
  if (battery < 20)      batColor = RED;
  else if (battery < 50) batColor = YELLOW;
  M5.Display.setTextColor(batColor, BLACK);
  M5.Display.setTextSize(2);
  M5.Display.setCursor(170, 5);
  M5.Display.printf("%3d%%", (int)battery);
  drawConnectionStatus();
}

void setup() {
  setCpuFrequencyMhz(80);  // 80 MHz is plenty and saves battery

  auto cfg = M5.config();
  cfg.internal_imu = true;
  M5.begin(cfg);

  // --- DISPLAY ---
  M5.Display.setRotation(3);
  M5.Display.setBrightness(64);  // ~25 %: readable, saves battery
  M5.Display.fillScreen(BLACK);
  M5.Display.setTextSize(2);
  M5.Display.setTextColor(WHITE, BLACK);
  M5.Display.drawString("INIT WEIGHT...", 10, 5);

  // --- LOAD CELL (HX711) ---
  scale.begin(HX711_DOUT_PIN, HX711_SCK_PIN);
  scale.set_scale(SCALE_FACTOR);
  delay(1000);
  scale.tare();  // zero at power-on

  // --- RADIO ---
  if (!wcsLinkBegin(WCS_ID_HAND)) {
    M5.Display.fillScreen(BLACK);
    M5.Display.drawString("ESP-NOW ERR", 10, 5);
    return;
  }
  M5.Display.fillScreen(BLACK);
  M5.Display.drawString("Search Master...", 10, 5);
  uint8_t foundChannel = wcsScanForMaster();

  M5.Display.fillScreen(BLACK);
  if (foundChannel > 0) {
    char buf[16];
    snprintf(buf, sizeof(buf), "Ch %d OK!", foundChannel);
    M5.Display.drawString(buf, 10, 5);
  } else {
    M5.Display.drawString("No Master", 10, 5);
  }
  delay(1000);

  M5.Display.fillScreen(BLACK);
  wcsFillHeader(pkt.h, WCS_MSG_HAND, WCS_ID_HAND);
  pkt.reserved = 0;
  shownConnected = wcsMasterConnected();
  updateBattery();
}

void loop() {
  M5.update();

  // --- TARE REQUESTED BY THE MASTER (dashboard button) ---
  if (wcsTakeTareRequest()) tare(false);

  // --- BUTTON B, LONG PRESS: POWER OFF ---
  if (M5.BtnB.wasHold()) {
    M5.Display.fillScreen(BLACK);
    M5.Display.setTextColor(WHITE, BLACK);
    M5.Display.drawString("OFF...", 10, 5);
    delay(500);
    M5.Power.powerOff();
  }

  // --- BUTTON A: TARE ---
  if (M5.BtnA.wasClicked()) tare(true);

  // --- BATTERY (every 30 s) ---
  if (millis() - lastBatCheck > 30000) updateBattery();

  // --- LINK STATE CHANGES (connected ↔ lost) ---
  bool connected = wcsMasterConnected();
  if (connected != shownConnected) {
    shownConnected = connected;
    drawConnectionStatus();
  }

  // --- LOST (or never found): search all channels every 10 s ---
  if (wcsShouldRescan()) {
    drawConnectionStatus(true);
    wcsScanForMaster();
    shownConnected = wcsMasterConnected();
    drawConnectionStatus();
  }

  // --- NEW LOAD-CELL READING? ---
  if (scale.is_ready()) {
    float currentWeight = roundf(scale.get_units(1));  // whole grams

    float ax, ay, az;
    M5.Imu.getAccel(&ax, &ay, &az);

    bool weightChanged = fabsf(currentWeight - lastSentWeight) >= 1.0f;
    bool accelChanged  = fabsf(ax - lastSentAx) > 0.05f || fabsf(ay - lastSentAy) > 0.05f ||
                         fabsf(az - lastSentAz) > 0.05f;
    bool heartbeat     = millis() - lastSendTime > HEARTBEAT_MS;

    if (weightChanged || accelChanged || heartbeat) {
      pkt.battery = battery;
      pkt.seq     = wcsNextSeq();
      pkt.t_ms    = millis();
      pkt.weight  = currentWeight;
      pkt.accel_x = wcsAccelToWire(ax);
      pkt.accel_y = wcsAccelToWire(ay);
      pkt.accel_z = wcsAccelToWire(az);
      wcsSendToMaster(&pkt, sizeof(pkt));

      lastSentWeight = currentWeight;
      lastSentAx     = ax;
      lastSentAy     = ay;
      lastSentAz     = az;
      lastSendTime   = millis();

      M5.Display.setCursor(10, 5);
      M5.Display.setTextColor(WHITE, BLACK);
      M5.Display.printf("G:%4.0fg", currentWeight);  // short enough to leave room for the battery
    }
  }

  // The M5Stack Weight Unit's HX711 runs at 10 SPS (measured 2026-12-07: a new value every 100 ms),
  // and packets go out only with a new HX711 value — so force AND accel reach the master at <= 10 Hz.
  // Polling every 12 ms catches each new value within ~12 ms and keeps the buttons responsive.
  delay(12);
}
