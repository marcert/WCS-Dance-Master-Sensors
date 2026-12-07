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

// Sensor radio protocol v2 (packet layouts, IDs, handshake) — shared with every sensor firmware
#include "wcs_protocol.h"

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
// Each alert stays latched for ALERT_HOLD_MS so the 50 Hz WebSocket push cannot miss a one-sample event.
portMUX_TYPE alertMux = portMUX_INITIALIZER_UNLOCKED;
const uint32_t ALERT_HOLD_MS = 200;

// --- DIAGNOSTICS: ESP-NOW packets received and lost per sensor ---
// Counters are only ever written by the ESP-NOW callback (single writer); loop() derives packets/s
// once per second. Exposed in /data and the push as rxL/rxR/rxP/rxT/rxH (received/s) and
// lsL/lsR/lsP/lsT/lsH (lost/s = gaps in the packets' sequence numbers). "Lost" covers packets that
// failed on air after the MAC retries AND packets a sensor never sent because it had no link —
// either way that data is missing. An IMU node sends 50 packets/s (2 samples each).
enum SensorSlot { S_LEFT = 0, S_RIGHT, S_HAND, S_PELVIC, S_THORAX, S_COUNT };
volatile uint32_t rxCount[S_COUNT] = {0};
volatile uint32_t lostCount[S_COUNT] = {0};
uint16_t rxRate[S_COUNT] = {0};
uint16_t lossRate[S_COUNT] = {0};

// Last sequence number per sensor (callback only)
bool     seqValid[S_COUNT] = {false};
uint16_t lastSeq[S_COUNT]  = {0};
const uint16_t SEQ_MAX_GAP = 500;  // larger jump = sensor restarted (or > 10 s gap): resync, do not count

// Hand unit MAC, learned from its packets, so a tare can be sent unicast (MAC-level ACK + retries)
// instead of broadcast. Written in the ESP-NOW callback, read by the web server task.
portMUX_TYPE handMacMux = portMUX_INITIALIZER_UNLOCKED;
uint8_t handMac[6] = {0};
bool handMacKnown = false;

const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};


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

// Register an ESP-NOW peer (needed only for sending). Channel 0 = the radio's current channel, so
// the peer stays valid if the home WiFi moves the master to another channel.
void addEspNowPeer(const uint8_t *mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t peer;
  memset(&peer, 0, sizeof(peer));
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

// Web server Endpoint: Trigger hardware tare on scale sensor
void handleTare(AsyncWebServerRequest *request) {
  WcsTare tare;
  wcsFillHeader(tare.h, WCS_MSG_TARE, WCS_ID_HAND);

  uint8_t mac[6];
  bool known;
  portENTER_CRITICAL(&handMacMux);
  known = handMacKnown;
  memcpy(mac, handMac, 6);
  portEXIT_CRITICAL(&handMacMux);

  if (known) {
    addEspNowPeer(mac);
    esp_now_send(mac, (const uint8_t *)&tare, sizeof(tare));  // unicast: acknowledged + retried by the MAC
  } else {
    esp_now_send(BROADCAST_MAC, (const uint8_t *)&tare, sizeof(tare));  // hand not heard yet
  }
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
      "{\"lG\":%.1f,\"lA\":%.2f,\"lAy\":%.2f,\"lGr\":%.1f,\"lAx\":%.2f,\"rG\":%.1f,\"rA\":%.2f,\"rAy\":%.2f,\"rGr\":%.1f,\"rAx\":%.2f,\"pG\":%.1f,\"pA\":%.2f,\"pAy\":%.2f,\"pYaw\":%.1f,\"pAx\":%.2f,\"tG\":%.1f,\"tA\":%.2f,\"tAy\":%.2f,\"tYaw\":%.1f,\"tAx\":%.2f,\"hW\":%.1f,\"hAx\":%.2f,\"hAy\":%.2f,\"hAz\":%.2f,\"lOk\":%s,\"rOk\":%s,\"pOk\":%s,\"tOk\":%s,\"hOk\":%s,\"err\":%d,\"jerk\":%s,\"lBatt\":%d,\"rBatt\":%d,\"pBatt\":%d,\"tBatt\":%d,\"mBatt\":%d,\"hBatt\":%d,\"rxL\":%u,\"rxR\":%u,\"rxP\":%u,\"rxT\":%u,\"rxH\":%u,\"lsL\":%u,\"lsR\":%u,\"lsP\":%u,\"lsT\":%u,\"lsH\":%u,\"ms\":%lu,\"seq\":%lu}",
      sendLG, sendLA, sendLAy, sendLGr, sendLAx, sendRG, sendRA, sendRAy, sendRGr, sendRAx,
      sendPG, sendPA, sendPAy, sendPYaw, sendPAx, sendTG, sendTA, sendTAy, sendTYaw, sendTAx,
      sendHW, sendAx, sendAy, sendAz,
      leftOk ? "true" : "false", rightOk ? "true" : "false",
      pelvicOk ? "true" : "false", thoraxOk ? "true" : "false", handOk ? "true" : "false",
      (int)currentError, isJerkAlert ? "true" : "false",
      (int)leftBatt, (int)rightBatt, (int)pelvicBatt, (int)thoraxBatt, (int)masterBatt, (int)handBatt,
      (unsigned)rxRate[S_LEFT], (unsigned)rxRate[S_RIGHT], (unsigned)rxRate[S_PELVIC],
      (unsigned)rxRate[S_THORAX], (unsigned)rxRate[S_HAND],
      (unsigned)lossRate[S_LEFT], (unsigned)lossRate[S_RIGHT], (unsigned)lossRate[S_PELVIC],
      (unsigned)lossRate[S_THORAX], (unsigned)lossRate[S_HAND],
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

// Sensor ID → diagnostics slot (-1 = unknown ID)
int slotForSensor(uint8_t id) {
  switch (id) {
    case WCS_ID_LEFT:   return S_LEFT;
    case WCS_ID_RIGHT:  return S_RIGHT;
    case WCS_ID_HAND:   return S_HAND;
    case WCS_ID_PELVIS: return S_PELVIC;
    case WCS_ID_THORAX: return S_THORAX;
    default:            return -1;
  }
}

// Sequence check for one data packet. Counts the gap since the previous packet as lost.
// Returns false for a duplicate (same seq again), which must not be applied twice.
bool acceptSeq(int slot, uint16_t seq) {
  if (seqValid[slot]) {
    uint16_t gap = (uint16_t)(seq - lastSeq[slot]);
    if (gap == 0) return false;
    if (gap <= SEQ_MAX_GAP) lostCount[slot] += gap - 1;
  }
  seqValid[slot] = true;
  lastSeq[slot] = seq;
  return true;
}

// One IMU sample → live values (newest sample wins) + foot impact alert (checked on every sample,
// so a peak in the older sample of a packet is not missed).
void applyImuSample(uint8_t id, const WcsImuSample &s) {
  const float g  = wcsGyroFromWire(s.gyro_x);
  const float gr = wcsGyroFromWire(s.gyro_roll);
  const float ax = wcsAccelFromWire(s.accel_x);
  const float ay = wcsAccelFromWire(s.accel_y);
  const float az = wcsAccelFromWire(s.accel_z);

  switch (id) {
    case WCS_ID_LEFT:
      leftGyro = g;  leftAccel = az;  leftAccelY = ay;  leftGyroRoll = gr;  leftAccelX = ax;
      break;
    case WCS_ID_RIGHT:
      rightGyro = g; rightAccel = az; rightAccelY = ay; rightGyroRoll = gr; rightAccelX = ax;
      break;
    case WCS_ID_PELVIS:  // body frame: gyro_x = yaw, gyro_roll = sagittal pitch rate
      pelvicGyro = gr; pelvicAccel = az; pelvicAccelY = ay; pelvicYaw = g; pelvicAccelX = ax;
      return;
    case WCS_ID_THORAX:  // same mapping as the pelvis (identical hardware & mounting)
      thoraxGyro = gr; thoraxAccel = az; thoraxAccelY = ay; thoraxYaw = g; thoraxAccelX = ax;
      return;
    default:
      return;
  }

  // Feet only: hard landing (high vertical impact) without roll-off
  if (fabsf(az) > ACCEL_MAX && fabsf(g) < GYRO_MIN) {
    const bool isLeft = (id == WCS_ID_LEFT);
    uint32_t t = millis();
    portENTER_CRITICAL(&alertMux);
    if (isLeft) currentError = (currentError == ERR_RIGHT) ? ERR_BOTH : ERR_LEFT;
    else        currentError = (currentError == ERR_LEFT)  ? ERR_BOTH : ERR_RIGHT;
    errorStartTime = t;
    portEXIT_CRITICAL(&alertMux);
  }
}

void handleImuPacket(int slot, const uint8_t *data, int len) {
  if (len < (int)WCS_IMU_PACKET_HEADER_BYTES) return;
  WcsImuPacket p;
  memset(&p, 0, sizeof(p));
  memcpy(&p, data, std::min((size_t)len, sizeof(p)));  // copy: the radio buffer may be unaligned
  if (p.n < 1 || p.n > WCS_IMU_SAMPLES_PER_PACKET ||
      len < (int)(WCS_IMU_PACKET_HEADER_BYTES + p.n * sizeof(WcsImuSample))) return;
  if (!acceptSeq(slot, p.seq)) return;

  for (uint8_t i = 0; i < p.n; i++) applyImuSample(p.h.sensor_id, p.s[i]);  // oldest first

  if (p.battery > 0) {
    switch (p.h.sensor_id) {
      case WCS_ID_LEFT:   leftBatt   = p.battery; break;
      case WCS_ID_RIGHT:  rightBatt  = p.battery; break;
      case WCS_ID_PELVIS: pelvicBatt = p.battery; break;
      case WCS_ID_THORAX: thoraxBatt = p.battery; break;
    }
  }
  const uint32_t t = millis();
  switch (p.h.sensor_id) {
    case WCS_ID_LEFT:   lastSeenLeft   = t; break;
    case WCS_ID_RIGHT:  lastSeenRight  = t; break;
    case WCS_ID_PELVIS: lastSeenPelvic = t; break;
    case WCS_ID_THORAX: lastSeenThorax = t; break;
  }
  rxCount[slot]++;
}

void handleHandPacket(const uint8_t *mac, const uint8_t *data, int len) {
  if (len < (int)sizeof(WcsHandPacket)) return;
  WcsHandPacket p;
  memcpy(&p, data, sizeof(p));
  if (!acceptSeq(S_HAND, p.seq)) return;

  handWeight = p.weight;
  handAx     = wcsAccelFromWire(p.accel_x);
  handAy     = wcsAccelFromWire(p.accel_y);
  handAz     = wcsAccelFromWire(p.accel_z);
  if (p.battery > 0) handBatt = p.battery;
  lastSeenHand = millis();
  rxCount[S_HAND]++;

  portENTER_CRITICAL(&handMacMux);
  memcpy(handMac, mac, 6);
  handMacKnown = true;
  portEXIT_CRITICAL(&handMacMux);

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

  // Latch (cleared in loop() after ALERT_HOLD_MS) — a one-packet spike must survive until the next push.
  if (fuehrungshaerteRaw > 12.0f) {
    uint32_t t = millis();
    portENTER_CRITICAL(&alertMux);
    isJerkAlert   = true;
    jerkAlertTime = t;
    portEXIT_CRITICAL(&alertMux);
  }
}

// ESP-NOW receive callback (Wi-Fi task). Protocol v2: data packets are unicast and acknowledged by
// the WiFi MAC itself — the master only answers a sensor's HELLO (channel search).
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
  const uint8_t *src_mac = recv_info->src_addr;
#else
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *data, int len) {
  const uint8_t *src_mac = mac_addr;
#endif
  WcsHeader h;
  if (!wcsParseHeader(data, len, h)) return;  // not protocol v2 (e.g. a sensor with old firmware)
  const int slot = slotForSensor(h.sensor_id);
  if (slot < 0) return;

  switch (h.type) {
    case WCS_MSG_HELLO: {
      // Unicast reply with our channel; the sensor learns our MAC from it and sends data unicast
      addEspNowPeer(src_mac);
      WcsHelloAck ack;
      wcsFillHeader(ack.h, WCS_MSG_HELLO_ACK, h.sensor_id);
      ack.channel = WiFi.channel();
      esp_now_send(src_mac, (const uint8_t *)&ack, sizeof(ack));
      break;
    }
    case WCS_MSG_IMU:
      if (slot != S_HAND) handleImuPacket(slot, data, len);
      break;
    case WCS_MSG_HAND:
      if (slot == S_HAND) handleHandPacket(src_mac, data, len);
      break;
    default:
      break;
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
  addEspNowPeer(BROADCAST_MAC);  // tare fallback while the hand unit's MAC is not known yet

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

  // Packets/s received and lost per sensor — once per second from the callback's cumulative counters
  {
    static uint32_t lastRateCalc = 0;
    static uint32_t prevRx[S_COUNT] = {0};
    static uint32_t prevLost[S_COUNT] = {0};
    uint32_t elapsed = now - lastRateCalc;
    if (elapsed >= 1000) {
      lastRateCalc = now;
      for (int i = 0; i < S_COUNT; i++) {
        uint32_t c = rxCount[i];
        rxRate[i] = (uint16_t)((c - prevRx[i]) * 1000UL / elapsed);
        prevRx[i] = c;
        uint32_t l = lostCount[i];
        lossRate[i] = (uint16_t)((l - prevLost[i]) * 1000UL / elapsed);
        prevLost[i] = l;
      }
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