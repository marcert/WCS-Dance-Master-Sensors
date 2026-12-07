#include <M5Unified.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <ESPAsyncWebServer.h>

#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #define STAMMI_SSID "DanceNet"
  #define STAMMI_PASS "12345678"
#endif

#include "index.h"
#include "solo.h"

// --- DATA STRUCTURE FOR FEET (ID 1 & 2) ---
typedef struct struct_imu_data {
  uint8_t foot_id;       // 1 = Left, 2 = Right, 4 = Pelvic
  float gyro_x;          // Pitch rotation (gy — roll-off)
  float accel_z;         // Z-acceleration (impact)
  float accel_y;         // Longitudinal acceleration (forward/backward)
  float gyro_roll;       // Lateral roll rotation (gx — pronation/supination)
  float accel_x;         // Lateral acceleration (for 3D impact magnitude)
  uint8_t battery_level; // 0–100 %; updated every ~30 s, 0 = not yet read
} struct_imu_data;

// --- DATA STRUCTURE FOR HAND/SCALE (ID 3) ---
typedef struct struct_hand_data {
  uint8_t hand_id;       // 3 = Hand / Scale
  float weight;          // Push/Pull in grams
  float accel_x;
  float accel_y;
  float accel_z;
  uint8_t battery_level; // 0–100 %; updated every ~5 s, 0 = not yet read
} struct_hand_data;

// --- DATA STRUCTURE FOR HANDSHAKE / CHANNEL CONFIRMATION ---
typedef struct struct_handshake_ack {
  uint8_t master_channel;
  uint8_t confirmed;
} struct_handshake_ack;

struct_handshake_ack ackPacket;

// --- THRESHOLDS FOR ERROR ALARM (FEET) ---
const float GYRO_MIN  = 80.0f;   // Degrees/second (minimum roll-off)
const float ACCEL_MAX = 1.5f;    // g-force (maximum impact)

// Live measurement values
float leftGyro = 0, leftAccel = 0, leftAccelY = 0, leftGyroRoll = 0, leftAccelX = 0;
float rightGyro = 0, rightAccel = 0, rightAccelY = 0, rightGyroRoll = 0, rightAccelX = 0;
float pelvicGyro = 0, pelvicAccel = 0, pelvicAccelY = 0, pelvicYaw = 0, pelvicAccelX = 0;
float thoraxGyro = 0, thoraxAccel = 0, thoraxAccelY = 0, thoraxYaw = 0, thoraxAccelX = 0;
float handWeight = 0, handAx = 0, handAy = 0, handAz = 0;
uint8_t leftBatt = 0, rightBatt = 0, pelvicBatt = 0, thoraxBatt = 0, masterBatt = 0, handBatt = 0;
String masterIP = "192.168.4.1";

// --- TIMEOUT TRACKING FOR CONNECTED SENSORS ---
uint32_t lastSeenLeft   = 0;
uint32_t lastSeenRight  = 0;
uint32_t lastSeenHand   = 0;
uint32_t lastSeenPelvic = 0;
uint32_t lastSeenThorax = 0;
const uint32_t SENSOR_TIMEOUT_MS = 3500;

// Helper variables for Jerk calculation on M5
float prevHandWeight = 0;
float prevHandAx = 0, prevHandAy = 0, prevHandAz = 1.0;
volatile bool isJerkAlert = false;
volatile uint32_t jerkAlertTime = 0;

// Warning status for visual feedback
enum ErrorState { NONE = 0, ERR_LEFT = 1, ERR_RIGHT = 2, ERR_BOTH = 3 };
volatile ErrorState currentError = NONE;
volatile uint32_t errorStartTime = 0;

// Alerts are SET in the ESP-NOW callback (Wi-Fi task, core 0) and CLEARED in loop() (core 1).
// Both sides hold this lock so a fresh alert can never be wiped by a concurrent clear.
// Each alert stays latched for ALERT_HOLD_MS so the 50 Hz WebSocket push cannot miss a one-packet event.
portMUX_TYPE alertMux = portMUX_INITIALIZER_UNLOCKED;
const uint32_t ALERT_HOLD_MS = 200;

// --- DIAGNOSTICS: ESP-NOW packets received per sensor ---
// Counters are only ever incremented by the ESP-NOW callback (single writer); loop() derives
// packets/s once per second. Exposed in /data as rxL/rxR/rxP/rxT/rxH (+ ackErr = failed ACK sends/s).
enum SensorSlot { S_LEFT = 0, S_RIGHT, S_HAND, S_PELVIC, S_THORAX, S_COUNT };
volatile uint32_t rxCount[S_COUNT] = {0};
volatile uint32_t ackErrCount = 0;
uint16_t rxRate[S_COUNT] = {0};
uint16_t ackErrRate = 0;


// --- WEB SERVER (port 80) + 50 Hz WEBSOCKET PUSH (/ws) ---
// The dashboards used to poll /data. Measured in the home WiFi (2026-12-07) that gave only ~4 polls/s
// (median 165 ms, p90 ~400 ms) plus ~5.5 s stalls about once a minute: the synchronous Arduino
// WebServer serves ONE client at a time and waits up to HTTP_MAX_DATA_WAIT (5 s) on a connection that
// sends no request (e.g. a browser pre-connect). The dashboard DSP assumes one sample per 20 ms, so it
// was running ~12x too slow. Now the master pushes a snapshot every PUSH_INTERVAL_MS over one persistent
// WebSocket per dashboard (async server: several clients, no per-request TCP handshake).
// /data stays available as a polling fallback and for quick checks in a browser.
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
const uint32_t PUSH_INTERVAL_MS = 20;  // 50 Hz — the dt the dashboards' DSP is written for
uint32_t pushSeq = 0;                  // snapshot counter sent as "seq": gaps = snapshots a client missed

// Web server Endpoint: Trigger hardware tare on scale sensor
void handleTare(AsyncWebServerRequest *request) {
    uint8_t tare_cmd = 0xA1;
    uint8_t bcast[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    esp_now_peer_info_t peerTemp;
    memset(&peerTemp, 0, sizeof(peerTemp));
    memcpy(peerTemp.peer_addr, bcast, 6);
    peerTemp.channel = WiFi.channel();
    peerTemp.encrypt = false;
    if (!esp_now_is_peer_exist(bcast)) {
        esp_now_add_peer(&peerTemp);
    }
    esp_now_send(bcast, &tare_cmd, 1);
    request->send(200, "text/plain", "OK");
}

// Snapshot of all live values as JSON — sent by the WebSocket push and by the /data endpoint.
// "ms" = master millis() when the snapshot was taken (dashboards time their samples with it),
// "seq" = pushSeq at that moment. Returns the JSON length.
size_t buildDataJson(char *buf, size_t bufSize) {
  const uint32_t now = millis();
  // Signed difference: the ESP-NOW callback may stamp lastSeen* a moment AFTER `now` was taken —
  // unsigned, that wraps to ~49 days and would report the sensor offline for one snapshot.
  auto online = [now](uint32_t lastSeen) { return (int32_t)(now - lastSeen) < (int32_t)SENSOR_TIMEOUT_MS; };
  bool leftOk   = online(lastSeenLeft);
  bool rightOk  = online(lastSeenRight);
  bool handOk   = online(lastSeenHand);
  bool pelvicOk = online(lastSeenPelvic);
  bool thoraxOk = online(lastSeenThorax);

    // Send zero/defaults if sensor is offline to prevent frozen "phantom" values on dashboard
    float sendLG   = leftOk  ? leftGyro      : 0.0f;
    float sendLA   = leftOk  ? leftAccel     : 0.0f;
    float sendLAy  = leftOk  ? leftAccelY    : 0.0f;
    float sendLGr  = leftOk  ? leftGyroRoll  : 0.0f;
    float sendLAx  = leftOk  ? leftAccelX    : 0.0f;
    float sendRG   = rightOk ? rightGyro     : 0.0f;
    float sendRA   = rightOk ? rightAccel    : 0.0f;
    float sendRAy  = rightOk ? rightAccelY   : 0.0f;
    float sendRGr  = rightOk ? rightGyroRoll : 0.0f;
    float sendRAx  = rightOk ? rightAccelX   : 0.0f;
    float sendPG   = pelvicOk ? pelvicGyro   : 0.0f;
    float sendPA   = pelvicOk ? pelvicAccel  : 0.0f;
    float sendPAy  = pelvicOk ? pelvicAccelY : 0.0f;
    float sendPYaw = pelvicOk ? pelvicYaw    : 0.0f;
    float sendPAx  = pelvicOk ? pelvicAccelX : 0.0f;
    float sendTG   = thoraxOk ? thoraxGyro   : 0.0f;
    float sendTA   = thoraxOk ? thoraxAccel  : 1.0f;
    float sendTAy  = thoraxOk ? thoraxAccelY : 0.0f;
    float sendTYaw = thoraxOk ? thoraxYaw    : 0.0f;
    float sendTAx  = thoraxOk ? thoraxAccelX : 0.0f;
    float sendHW   = handOk  ? handWeight : 0.0f;
    float sendAx   = handOk  ? handAx     : 0.0f;
    float sendAy   = handOk  ? handAy     : 0.0f;
    float sendAz   = handOk  ? handAz     : 1.0f;

    int n = snprintf(buf, bufSize,
      "{\"lG\":%.1f,\"lA\":%.2f,\"lAy\":%.2f,\"lGr\":%.1f,\"lAx\":%.2f,\"rG\":%.1f,\"rA\":%.2f,\"rAy\":%.2f,\"rGr\":%.1f,\"rAx\":%.2f,\"pG\":%.1f,\"pA\":%.2f,\"pAy\":%.2f,\"pYaw\":%.1f,\"pAx\":%.2f,\"tG\":%.1f,\"tA\":%.2f,\"tAy\":%.2f,\"tYaw\":%.1f,\"tAx\":%.2f,\"hW\":%.1f,\"hAx\":%.2f,\"hAy\":%.2f,\"hAz\":%.2f,\"lOk\":%s,\"rOk\":%s,\"pOk\":%s,\"tOk\":%s,\"hOk\":%s,\"err\":%d,\"jerk\":%s,\"lBatt\":%d,\"rBatt\":%d,\"pBatt\":%d,\"tBatt\":%d,\"mBatt\":%d,\"hBatt\":%d,\"rxL\":%u,\"rxR\":%u,\"rxP\":%u,\"rxT\":%u,\"rxH\":%u,\"ackErr\":%u,\"ms\":%lu,\"seq\":%lu}",
      sendLG, sendLA, sendLAy, sendLGr, sendLAx, sendRG, sendRA, sendRAy, sendRGr, sendRAx,
      sendPG, sendPA, sendPAy, sendPYaw, sendPAx, sendTG, sendTA, sendTAy, sendTYaw, sendTAx,
      sendHW, sendAx, sendAy, sendAz,
      leftOk ? "true" : "false", rightOk ? "true" : "false",
      pelvicOk ? "true" : "false", thoraxOk ? "true" : "false", handOk ? "true" : "false",
      (int)currentError, isJerkAlert ? "true" : "false",
      (int)leftBatt, (int)rightBatt, (int)pelvicBatt, (int)thoraxBatt, (int)masterBatt, (int)handBatt,
      (unsigned)rxRate[S_LEFT], (unsigned)rxRate[S_RIGHT], (unsigned)rxRate[S_PELVIC],
      (unsigned)rxRate[S_THORAX], (unsigned)rxRate[S_HAND], (unsigned)ackErrRate,
      (unsigned long)now, (unsigned long)pushSeq
    );
    if (n < 0) return 0;
    return (size_t)n < bufSize ? (size_t)n : bufSize - 1;
}

// Web server Endpoint: one JSON snapshot (polling fallback; the dashboards use the /ws push)
void handleData(AsyncWebServerRequest *request) {
  char buf[1024];
  buildDataJson(buf, sizeof(buf));
  request->send(200, "application/json", buf);
}

void onWsEvent(AsyncWebSocket *wsServer, AsyncWebSocketClient *client, AwsEventType type,
               void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    // Drop snapshots for a client that cannot keep up (e.g. phone tab in the background) instead
    // of disconnecting it — the dashboard sees a "seq" gap and simply continues.
    client->setCloseClientOnQueueFull(false);
    // Send each ~700-byte snapshot immediately. With Nagle on, small frames wait for the phone's
    // delayed ACK (up to ~200 ms) and arrive in bursts.
    if (client->client()) client->client()->setNoDelay(true);
  }
}

// ESP-NOW Receive Callback with automatic acknowledgement
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
  const uint8_t *src_mac = recv_info->src_addr;
#else
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *data, int len) {
  const uint8_t *src_mac = mac_addr;
#endif

      // --- DATA PROCESSING — dispatch by sensor ID (first byte) ---
  if (len >= 1 && data[0] == 3) {
    // Hand/Scale sensor (ID 3)
    struct_hand_data handData;
    memset(&handData, 0, sizeof(handData));
    memcpy(&handData, data, std::min((size_t)len, sizeof(handData)));

    handWeight   = handData.weight;
    handAx       = handData.accel_x;
    handAy       = handData.accel_y;
    handAz       = handData.accel_z;
    if (handData.battery_level > 0) handBatt = handData.battery_level;
    lastSeenHand = millis();
    rxCount[S_HAND]++;

    // --- CALCULATE LEAD SMOOTHNESS / JERK FOR THE HAND ---
    float dWeight = fabsf(handWeight - prevHandWeight);
    prevHandWeight = handWeight;

    float dAx = handAx - prevHandAx;
    float dAy = handAy - prevHandAy;
    float dAz = handAz - prevHandAz;

    prevHandAx = handAx;
    prevHandAy = handAy;
    prevHandAz = handAz;

    float accelJerk = sqrtf(dAx*dAx + dAy*dAy + dAz*dAz);
    float fuehrungshaerteRaw = (dWeight / 50.0f) + (accelJerk * 15.0f);

    // Latch (cleared in loop() after ALERT_HOLD_MS) — a one-packet spike must survive until the next poll.
    if (fuehrungshaerteRaw > 12.0f) {
      uint32_t t = millis();
      portENTER_CRITICAL(&alertMux);
      isJerkAlert   = true;
      jerkAlertTime = t;
      portEXIT_CRITICAL(&alertMux);
    }
  } else if (len >= 12) {
    struct_imu_data footData;
    memset(&footData, 0, sizeof(footData));
    memcpy(&footData, data, std::min((size_t)len, sizeof(footData)));

    bool isLeft = (footData.foot_id == 1);
    float gyroVal  = fabsf(footData.gyro_x);
    float accelVal = fabsf(footData.accel_z);

    if (isLeft) {
      leftGyro     = footData.gyro_x;
      leftAccel    = footData.accel_z;
      leftAccelY   = footData.accel_y;
      leftGyroRoll = footData.gyro_roll;
      leftAccelX   = footData.accel_x;
      if (footData.battery_level > 0) leftBatt = footData.battery_level;
      lastSeenLeft = millis();
      rxCount[S_LEFT]++;
    } else if (footData.foot_id == 4) {
      pelvicGyro   = footData.gyro_roll;
      pelvicAccel  = footData.accel_z;
      pelvicAccelY = footData.accel_y;
      pelvicYaw    = footData.gyro_x;
      pelvicAccelX = footData.accel_x;
      if (footData.battery_level > 0) pelvicBatt = footData.battery_level;
      lastSeenPelvic = millis();
      rxCount[S_PELVIC]++;
    } else if (footData.foot_id == 5) {
      // Thorax (upper trunk) — same axis mapping as pelvis (identical hardware & mounting)
      thoraxGyro   = footData.gyro_roll;
      thoraxAccel  = footData.accel_z;
      thoraxAccelY = footData.accel_y;
      thoraxYaw    = footData.gyro_x;
      thoraxAccelX = footData.accel_x;
      if (footData.battery_level > 0) thoraxBatt = footData.battery_level;
      lastSeenThorax = millis();
      rxCount[S_THORAX]++;
    } else if (footData.foot_id == 2) {
      rightGyro     = footData.gyro_x;
      rightAccel    = footData.accel_z;
      rightAccelY   = footData.accel_y;
      rightGyroRoll = footData.gyro_roll;
      rightAccelX   = footData.accel_x;
      if (footData.battery_level > 0) rightBatt = footData.battery_level;
      lastSeenRight = millis();
      rxCount[S_RIGHT]++;
    } else {
      return; // unknown sensor ID — previously landed in the right-foot slot; ignore and do not ACK
    }

    if (footData.foot_id != 4 && footData.foot_id != 5 && accelVal > ACCEL_MAX && gyroVal < GYRO_MIN) {
      uint32_t t = millis();
      portENTER_CRITICAL(&alertMux);
      if (isLeft) {
        currentError = (currentError == ERR_RIGHT) ? ERR_BOTH : ERR_LEFT;
      } else {
        currentError = (currentError == ERR_LEFT) ? ERR_BOTH : ERR_RIGHT;
      }
      errorStartTime = t;
      portEXIT_CRITICAL(&alertMux);
    }
  } else {
    return; // too short for any known packet type — ignore and do not ACK
  }

  // --- HANDSHAKE / SEND ACKNOWLEDGEMENT BACK ---
  esp_now_peer_info_t peerTemp;
  memset(&peerTemp, 0, sizeof(peerTemp));
  memcpy(peerTemp.peer_addr, src_mac, 6);
  peerTemp.channel = WiFi.channel();
  peerTemp.encrypt = false;

  if (!esp_now_is_peer_exist(src_mac)) {
    esp_now_add_peer(&peerTemp);
  }

  ackPacket.master_channel = WiFi.channel();
  ackPacket.confirmed = 1;
  if (esp_now_send(src_mac, (uint8_t *)&ackPacket, sizeof(ackPacket)) != ESP_OK) {
    ackErrCount++; // typically ESP_ERR_ESPNOW_NO_MEM: TX queue full → radio channel saturated
  }
}

void setup() {
  // Reduce CPU from 240 MHz default — 160 MHz is sufficient for WiFi AP+STA + ESP-NOW + HTTP
  setCpuFrequencyMhz(160);

  auto cfg = M5.config();
  M5.begin(cfg);

  M5.Speaker.begin();
  M5.Speaker.setVolume(128);

  M5.Display.setRotation(1);
  M5.Display.fillScreen(BLACK);
  M5.Display.setTextSize(2);
  M5.Display.setBrightness(64); // ~25% brightness, enough to read in a studio

  // --- WIFI SETUP (AP + STA) ---
  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(STAMMI_SSID, STAMMI_PASS);
  
  M5.Display.setCursor(10, 10);
  M5.Display.setTextColor(WHITE, BLACK);
  M5.Display.println("WiFi Connecting...");

  int timeout = 0;
  while (WiFi.status() != WL_CONNECTED && timeout < 20) {
    delay(250);
    timeout++;
  }

  uint8_t currentChannel = 1;

    M5.Display.fillScreen(BLACK);
  if (WiFi.status() == WL_CONNECTED) {
    currentChannel = WiFi.channel();
    masterIP = WiFi.localIP().toString();
    // Home WiFi active: leave TX power at default — router may be in another room.

    M5.Display.setCursor(10, 10);
    M5.Display.setTextColor(GREEN, BLACK);
    M5.Display.println("HOME-WIFI OK");

    M5.Display.setCursor(10, 35);
    M5.Display.setTextColor(YELLOW, BLACK);
    M5.Display.printf("Channel: %d", currentChannel);

    M5.Display.setCursor(10, 60);
    M5.Display.setTextColor(WHITE, BLACK);
    M5.Display.printf("IP: %s", WiFi.localIP().toString().c_str());
  } else {
    WiFi.disconnect();
    currentChannel = 1;
    // AP-only mode: sensors and phone are all within 2-3 m — 11 dBm is sufficient.
    WiFi.setTxPower(WIFI_POWER_11dBm);

    M5.Display.setCursor(10, 10);
    M5.Display.setTextColor(ORANGE, BLACK);
    M5.Display.println("AP MODE ONLY");

    M5.Display.setCursor(10, 35);
    M5.Display.setTextColor(YELLOW, BLACK);
    M5.Display.drawString("Channel: 1", 10, 35);

    M5.Display.setCursor(10, 60);
    M5.Display.setTextColor(WHITE, BLACK);
    M5.Display.drawString("IP: 192.168.4.1", 10, 60);
  }

  WiFi.softAP("M5-Dance-Master", "12345678", currentChannel);

  if (esp_now_init() != ESP_OK) {
    M5.Display.fillScreen(BLACK);
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(RED, BLACK);
    M5.Display.drawString("ESP-NOW ERR", 10, 25);
    return;
  }

  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  esp_now_register_recv_cb(OnDataRecv);

  delay(500);

    // The (uint8_t*, len) overload streams the pages straight from flash in chunks. Sending them as
    // const char* would first copy the whole page into a heap String (142 KB for /solo).
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
      r->send(200, "text/html", (const uint8_t *)HTML_PAGE, sizeof(HTML_PAGE) - 1);
    });
    server.on("/solo", HTTP_GET, [](AsyncWebServerRequest *r) {
      r->send(200, "text/html", (const uint8_t *)HTML_SOLO_PAGE, sizeof(HTML_SOLO_PAGE) - 1);
    });
    server.on("/data", HTTP_GET, handleData);
    server.on("/tare", HTTP_GET, handleTare);
    ws.onEvent(onWsEvent);
    server.addHandler(&ws);
    server.begin();
  
  M5.Display.fillScreen(BLACK);
  // IP permanent in der letzten Zeile anzeigen — wird nie überschrieben
  M5.Display.setTextSize(2);
  M5.Display.setTextColor(WHITE, BLACK);
  M5.Display.setCursor(5, M5.Display.height() - 18);
  M5.Display.print(masterIP);
  M5.Display.setTextSize(2);
}

void loop() {
  M5.update();

  if (M5.BtnB.wasHold()) {
    M5.Display.fillScreen(BLACK);
    M5.Display.setTextColor(WHITE, BLACK);
    M5.Display.setTextSize(2);
    M5.Display.drawString("OFF...", M5.Display.width() / 2, M5.Display.height() / 2);
    delay(500);
    M5.Power.powerOff();
  }

  uint32_t now = millis();

  // Release latched alerts after ALERT_HOLD_MS (see alertMux)
  portENTER_CRITICAL(&alertMux);
  if (currentError != NONE && (now - errorStartTime > ALERT_HOLD_MS)) currentError = NONE;
  if (isJerkAlert && (now - jerkAlertTime > ALERT_HOLD_MS)) isJerkAlert = false;
  portEXIT_CRITICAL(&alertMux);

  // Packets/s per sensor — once per second from the callback's cumulative counters
  {
    static uint32_t lastRateCalc = 0;
    static uint32_t prevRx[S_COUNT] = {0};
    static uint32_t prevAckErr = 0;
    uint32_t elapsed = now - lastRateCalc;
    if (elapsed >= 1000) {
      lastRateCalc = now;
      for (int i = 0; i < S_COUNT; i++) {
        uint32_t c = rxCount[i];
        rxRate[i] = (uint16_t)((c - prevRx[i]) * 1000UL / elapsed);
        prevRx[i] = c;
      }
      uint32_t e = ackErrCount;
      ackErrRate = (uint16_t)((e - prevAckErr) * 1000UL / elapsed);
      prevAckErr = e;
      ws.cleanupClients(); // free closed WebSocket connections (and cap the client count)
    }
  }
  bool leftOnline   = (now - lastSeenLeft   < SENSOR_TIMEOUT_MS);
  bool rightOnline  = (now - lastSeenRight  < SENSOR_TIMEOUT_MS);
  bool handOnline   = (now - lastSeenHand   < SENSOR_TIMEOUT_MS);
  bool pelvicOnline = (now - lastSeenPelvic < SENSOR_TIMEOUT_MS);
  bool thoraxOnline = (now - lastSeenThorax < SENSOR_TIMEOUT_MS);

  M5.Display.setTextSize(2);

  static bool     dLOn = !leftOnline, dROn = !rightOnline, dHOn = !handOnline, dPOn = !pelvicOnline, dTOn = !thoraxOnline;
  static uint8_t  dLBatt = 255, dRBatt = 255, dPBatt = 255, dHBatt = 255, dTBatt = 255;
  static uint32_t lastBatUpdate = 0;

  // --- DISPLAY FEET (both on one line: left then right; redraw on any foot status/battery change) ---
  if (leftOnline != dLOn || (leftOnline && leftBatt != dLBatt) ||
      rightOnline != dROn || (rightOnline && rightBatt != dRBatt)) {
    dLOn = leftOnline; dLBatt = leftBatt; dROn = rightOnline; dRBatt = rightBatt;
    char lbuf[8], rbuf[8];
    if (leftOnline && leftBatt > 0)  snprintf(lbuf, sizeof(lbuf), "%d%%", (int)leftBatt);
    else                             snprintf(lbuf, sizeof(lbuf), "%s", leftOnline ? "ON" : "OFF");
    if (rightOnline && rightBatt > 0) snprintf(rbuf, sizeof(rbuf), "%d%%", (int)rightBatt);
    else                              snprintf(rbuf, sizeof(rbuf), "%s", rightOnline ? "ON" : "OFF");
    M5.Display.setCursor(5, 5);
    M5.Display.setTextColor(WHITE, BLACK); M5.Display.print("F: ");
    M5.Display.setTextColor(BLUE, BLACK);  M5.Display.printf("%-5s", lbuf);
    M5.Display.setTextColor(RED, BLACK);   M5.Display.printf("%-8s", rbuf);
  }

  // --- DISPLAY PELVIS (on status change or battery change) ---
  if (pelvicOnline != dPOn || (pelvicOnline && pelvicBatt != dPBatt)) {
    dPOn = pelvicOnline; dPBatt = pelvicBatt;
    M5.Display.setCursor(5, 27);
    M5.Display.setTextColor(MAGENTA, BLACK);
    if (pelvicOnline && pelvicBatt > 0)
      M5.Display.printf("P: %3d%%          ", (int)pelvicBatt);
    else
      M5.Display.printf("P: %-14s", pelvicOnline ? "ONLINE" : "OFFLINE");
  }

  // --- DISPLAY HAND (on status change or battery change) ---
  if (handOnline != dHOn || (handOnline && handBatt != dHBatt)) {
    dHOn = handOnline; dHBatt = handBatt;
    M5.Display.setCursor(5, 49);
    M5.Display.setTextColor(GREEN, BLACK);
    if (handOnline && handBatt > 0)
      M5.Display.printf("H: %3d%%          ", (int)handBatt);
    else
      M5.Display.printf("H: %-14s", handOnline ? "ONLINE" : "OFFLINE");
  }

  // --- DISPLAY THORAX (on status change or battery change) ---
  if (thoraxOnline != dTOn || (thoraxOnline && thoraxBatt != dTBatt)) {
    dTOn = thoraxOnline; dTBatt = thoraxBatt;
    M5.Display.setCursor(5, 71);
    M5.Display.setTextColor(CYAN, BLACK);
    if (thoraxOnline && thoraxBatt > 0)
      M5.Display.printf("T: %3d%%          ", (int)thoraxBatt);
    else
      M5.Display.printf("T: %-14s", thoraxOnline ? "ONLINE" : "OFFLINE");
  }

  // --- MASTER BATTERY (every 10 s — level changes on the order of minutes) ---
  if (millis() - lastBatUpdate > 10000) {
    lastBatUpdate = millis();
    int batLevel = M5.Power.getBatteryLevel();
    masterBatt = (uint8_t)batLevel;
    M5.Display.setCursor(5, 93);
    M5.Display.setTextColor(YELLOW, BLACK);
    M5.Display.printf("BAT: %3d%%        ", batLevel);
  }

  // --- 50 Hz SNAPSHOT PUSH to every connected dashboard ---
  // Fixed schedule (nextPushMs += interval) rather than "20 ms after the last one", so the average
  // rate stays at 50 Hz as long as the loop is never more than 100 ms late. On hardware (home WiFi,
  // 4 sensors) the spacing measured 8–137 ms and the average 40 Hz: the loop sometimes stalls for
  // tens of ms (most likely in ws.textAll while the radio is busy) and then catches up. The
  // dashboards take each snapshot's time and time step from its "ms" field, so this irregular
  // spacing does not distort their filters.
  static uint32_t nextPushMs = 0;
  uint32_t t = millis();
  if ((int32_t)(t - nextPushMs) >= 0) {
    if ((int32_t)(t - nextPushMs) > 100) nextPushMs = t;  // fell far behind — resync instead of bursting
    nextPushMs += PUSH_INTERVAL_MS;
    if (ws.count() > 0) {
      static char buf[1024];
      pushSeq++;
      size_t len = buildDataJson(buf, sizeof(buf));
      ws.textAll(buf, len);
    }
  }

  // Sleep until the next push is due (the web server runs in its own AsyncTCP task).
  int32_t wait = (int32_t)(nextPushMs - millis());
  delay(wait > 0 ? (uint32_t)wait : 1);
}