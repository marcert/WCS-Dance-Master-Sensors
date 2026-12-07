#pragma once
// =============================================================================================
// Complete firmware of an IMU sensor node (left/right foot, pelvis, thorax) on an M5StickS3.
// Each node's main.cpp only supplies a WcsImuNodeConfig: ID, display title/colour and the mapping
// from the IMU frame to the wire fields — everything else (display, buttons, battery, radio link,
// fixed-rate sampling) lives here so the four nodes cannot drift apart.
//
// Sampling: every WCS_IMU_PERIOD_MS (100 Hz) on a fixed schedule (vTaskDelayUntil); every
// WCS_IMU_SAMPLES_PER_PACKET samples (2) go to the master in one unicast packet (50 packets/s).
// =============================================================================================
#include <M5Unified.h>
#include "wcs_sensor_link.h"

using WcsImuData = m5::IMU_Class::imu_data_t;  // accel in g, gyro in °/s (IMU frame)

struct WcsImuNodeConfig {
  uint8_t     sensorId;   // WCS_ID_LEFT / _RIGHT / _PELVIS / _THORAX
  const char *title;      // display headline, e.g. "FOOT: LEFT"
  int         bgColour;   // display background
  // IMU frame (M5Unified, g and °/s) → wire sample (see WcsImuSample for the field meaning)
  void (*mapAxes)(const WcsImuData &imu, WcsImuSample &out);
};

namespace wcs_imu_node {
  static const uint32_t DISPLAY_TIMEOUT_MS    = 30000;  // display stays on 30 s after start / button A
  static const uint32_t BATT_DISPLAY_EVERY_MS = 2000;   // battery redraw while the display is on
  static const uint32_t BATT_READ_EVERY_MS    = 30000;  // battery read for the packets otherwise

  static const WcsImuNodeConfig *cfg = nullptr;
  static bool     displayOn = true;
  static bool     shownConnected = false;
  static uint32_t displayOnSince = 0;
  static uint32_t lastBattDisplay = 0;
  static uint32_t lastBattRead = 0;
  static uint8_t  battery = 0;
  static WcsImuPacket pkt;
  static uint8_t  nSamples = 0;
  static TickType_t lastWake = 0;

  static void readBattery() {
    int level = M5.Power.getBatteryLevel();
    if (level > 0 && level <= 100) battery = (uint8_t)level;
    lastBattRead = millis();
  }

  static void drawTitle() {
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(WHITE, cfg->bgColour);
    M5.Display.drawString(cfg->title, M5.Display.width() / 2, 25);
  }

  static void drawStatusLine(const char *text) {
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(WHITE, cfg->bgColour);
    M5.Display.fillRect(0, 45, M5.Display.width(), 30, cfg->bgColour);
    M5.Display.drawString(text, M5.Display.width() / 2, 60);
  }

  static void drawChannel() {
    if (wcsMasterConnected()) {
      char buf[32];
      snprintf(buf, sizeof(buf), "Ch: %d", wcsLinkChannel());
      drawStatusLine(buf);
    } else {
      drawStatusLine("No Master");
    }
  }

  static void drawBattery() {
    readBattery();
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(WHITE, cfg->bgColour);
    char buf[16];
    snprintf(buf, sizeof(buf), "BATT: %d%% ", (int)battery);
    M5.Display.drawString(buf, M5.Display.width() / 2, 95);
    lastBattDisplay = millis();
  }

  static void scan() {
    if (displayOn) drawStatusLine("Scanning...");
    wcsScanForMaster();
    shownConnected = wcsMasterConnected();
    if (displayOn) drawChannel();
    nSamples = 0;                    // drop a half-filled packet from before the scan
    lastWake = xTaskGetTickCount();  // restart the sampling schedule (no catch-up burst)
  }
}  // namespace wcs_imu_node

inline void wcsImuNodeSetup(const WcsImuNodeConfig &config) {
  using namespace wcs_imu_node;
  cfg = &config;

  setCpuFrequencyMhz(80);  // 80 MHz is plenty for 100 Hz sampling + ESP-NOW and saves battery

  auto m5cfg = M5.config();
  m5cfg.internal_imu = true;
  M5.begin(m5cfg);

  M5.Display.setRotation(1);               // landscape
  M5.Display.setTextDatum(middle_center);
  M5.Display.setBrightness(64);            // ~25 %: readable, saves battery
  M5.Display.fillScreen(cfg->bgColour);
  drawTitle();
  drawBattery();
  displayOnSince = millis();

  if (!wcsLinkBegin(cfg->sensorId)) {
    M5.Display.setTextSize(1);
    M5.Display.drawString("ESP-NOW Error!", M5.Display.width() / 2, 55);
    return;
  }

  drawStatusLine("Search Master...");
  wcsScanForMaster();
  shownConnected = wcsMasterConnected();

  M5.Display.fillScreen(cfg->bgColour);
  drawTitle();
  drawChannel();
  drawBattery();

  wcsFillHeader(pkt.h, WCS_MSG_IMU, cfg->sensorId);
  displayOnSince = millis();
  lastWake = xTaskGetTickCount();
}

inline void wcsImuNodeLoop() {
  using namespace wcs_imu_node;
  M5.update();

  // --- Button A (front): display on for 30 s ---
  if (M5.BtnA.wasPressed()) {
    displayOn = true;
    displayOnSince = millis();
    M5.Display.setBrightness(128);
    drawChannel();
    drawBattery();
  }

  // --- Button B (side), long press: power off ---
  if (M5.BtnB.wasHold()) {
    M5.Display.setBrightness(128);
    M5.Display.fillScreen(BLACK);
    M5.Display.setTextColor(WHITE, BLACK);
    M5.Display.setTextSize(2);
    M5.Display.drawString("OFF...", M5.Display.width() / 2, M5.Display.height() / 2);
    delay(500);
    M5.Power.powerOff();
  }

  // --- Display timeout ---
  if (displayOn && millis() - displayOnSince > DISPLAY_TIMEOUT_MS) {
    displayOn = false;
    M5.Display.setBrightness(0);
  }

  // --- Battery: redraw every 2 s while the display is on, otherwise read every 30 s ---
  if (displayOn && millis() - lastBattDisplay > BATT_DISPLAY_EVERY_MS) drawBattery();
  else if (millis() - lastBattRead > BATT_READ_EVERY_MS) readBattery();

  // --- Link state changes (connected ↔ lost) ---
  bool connected = wcsMasterConnected();
  if (connected != shownConnected) {
    shownConnected = connected;
    if (displayOn) drawChannel();
  }

  // --- Lost (or never found): search all channels every 10 s ---
  if (wcsShouldRescan()) scan();

  // --- Sample the IMU; send every WCS_IMU_SAMPLES_PER_PACKET samples ---
  M5.Imu.update();  // one I2C read: accel and gyro of the same instant
  WcsImuData imu;
  M5.Imu.getImuData(&imu);
  cfg->mapAxes(imu, pkt.s[nSamples++]);
  if (nSamples >= WCS_IMU_SAMPLES_PER_PACKET) {
    pkt.battery = battery;
    pkt.n = nSamples;
    pkt.seq = wcsNextSeq();
    pkt.t_ms = millis();
    wcsSendToMaster(&pkt, sizeof(pkt));
    nSamples = 0;
  }

  // --- Fixed 100 Hz schedule. After a long blocking step (display redraw, power-off message)
  //     restart the schedule instead of firing a burst of catch-up samples. ---
  const TickType_t period = pdMS_TO_TICKS(WCS_IMU_PERIOD_MS);
  if ((TickType_t)(xTaskGetTickCount() - lastWake) > 3 * period) lastWake = xTaskGetTickCount();
  vTaskDelayUntil(&lastWake, period);
}
