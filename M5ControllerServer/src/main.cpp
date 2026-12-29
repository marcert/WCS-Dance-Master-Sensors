#include <M5Unified.h>
#include <stdarg.h>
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

// Dashboards (web/: index.html + index.js, solo.html + solo.js, common.js), gzipped at build time by embed_web.py
#include "web_assets.h"

// Sensor radio protocol v2 (packet layouts, IDs, handshake) — shared with every sensor firmware
#include "wcs_protocol.h"
// Smoothed battery percentage (one reading per second, averaged) — same helper as the sensors
#include "wcs_battery.h"

// --- THRESHOLDS FOR ERROR ALARM (FEET) ---
const float GYRO_MIN  = 80.0f;   // Degrees/second (minimum roll-off)
const float ACCEL_MAX = 1.5f;    // g-force (maximum impact)

// --- IMU NODES: values per node in JSON key order ---
// Each node contributes 5 values, stored in wire units (gyro 0.1 °/s, accel mg) in the order of its
// JSON keys. Feet send the IMU frame (pitch rate, az, ay, roll rate, ax); pelvis and thorax send the
// body frame (sagittal pitch rate, vertical, sagittal, yaw rate, lateral) — see wcs_protocol.h.
enum ImuNode { N_LEFT = 0, N_RIGHT, N_PELVIC, N_THORAX, N_COUNT };
const int IMU_VALUES = 5;
const char *const IMU_KEYS[N_COUNT][IMU_VALUES] = {
  {"lG", "lA", "lAy", "lGr",  "lAx"},
  {"rG", "rA", "rAy", "rGr",  "rAx"},
  {"pG", "pA", "pAy", "pYaw", "pAx"},
  {"tG", "tA", "tAy", "tYaw", "tAx"},
};
const bool IMU_IS_GYRO[IMU_VALUES] = {true, false, false, true, false};
// Value of an offline node: all 0, except the thorax's vertical accel = 1 g (as before)
const int16_t IMU_OFFLINE[N_COUNT][IMU_VALUES] = {{0}, {0}, {0}, {0, 1000, 0, 0, 0}};
typedef int16_t ImuValues[N_COUNT][IMU_VALUES];

// Live values = those of the newest 100 Hz frame (written by loop() only)
ImuValues imuLive = {{0}};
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

// Hand jerk (lead smoothness), computed per unit of time from consecutive hand packets.
// The hand unit sends only with a new HX711 value (10 SPS) and only when a value moved, so a change
// after a quiet spell happened within the last HX711 period: the interval is capped at that period.
float prevHandWeight = 0;
float prevHandAx = 0, prevHandAy = 0, prevHandAz = 1.0;
uint32_t prevHandTms = 0;                    // sensor millis() of the previous hand packet
const uint32_t HAND_JERK_DT_MIN_MS = 10;
const uint32_t HAND_JERK_DT_MAX_MS = 100;    // one HX711 sample at 10 SPS
// Alarm when forceRate/HAND_FORCE_RATE_FULL + motionRate/HAND_MOTION_RATE_FULL > 1. Keep both values
// equal to the ones in web/index.js: the top of the yellow graph line is this alarm limit.
const float HAND_FORCE_RATE_FULL  = 8000.0f; // grams per second
const float HAND_MOTION_RATE_FULL = 8.0f;    // g per second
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
// sends no request (e.g. a browser pre-connect). Now the master pushes a snapshot every
// PUSH_INTERVAL_MS over one persistent WebSocket per dashboard (async server: several clients, no
// per-request TCP handshake). /data stays available as a polling fallback and for quick checks.
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
const uint32_t PUSH_INTERVAL_MS = 20;  // 50 pushes/s, each carrying the 100 Hz frames since the last one
uint32_t pushSeq = 0;                  // snapshot counter sent as "seq": gaps = snapshots a client missed

// --- 100 Hz FRAMES: every IMU sample reaches the dashboards ---
// The nodes sample at 100 Hz and send 2 samples per packet. The master used to keep only the newest
// value per node and push it at 50 Hz, so every second sample was dropped, and whenever packets
// arrived late (reception here stalls in bursts locked to the WiFi's 102.4 ms beacon) the snapshots
// froze and the samples in between were lost for good.
// Now every sample is stamped with the time it was TAKEN (sensor clock mapped onto the master clock,
// see ClockSync) and queued per node. On a fixed 10 ms grid of master time the master builds frames:
// frame F holds, per node, the queued sample taken closest to F. Frame F is built FRAME_DELAY_MS
// after F, so a packet that arrives up to ~FRAME_DELAY_MS − 10 ms late still makes it into its frame.
// Each push carries the frames built since the previous push ("f0" = time of the first, "f" = values).
// Cost: the dashboards see the data FRAME_DELAY_MS later than before.
const uint32_t FRAME_MS          = WCS_IMU_PERIOD_MS;  // 10 ms: one frame per sample period
const uint32_t FRAME_DELAY_MS    = 40;                 // latency budget for late packets
const int32_t  SAMPLE_WINDOW_MS  = 7;                  // sample used for frame F: taken within ±7 ms of F
                                                       // (14 ms > one period: hysteresis against
                                                       // ±1 ms timing jitter flipping between frames)
const int      MAX_FRAMES_PER_PUSH = 10;               // after a longer loop stall the oldest are skipped
const int      SAMPLE_QUEUE_LEN  = 32;                 // per node: 320 ms of samples

struct TimedSample {
  uint32_t     t;  // master millis() at which the sample was taken (estimated)
  WcsImuSample s;
};
struct SampleQueue {
  TimedSample q[SAMPLE_QUEUE_LEN];
  uint8_t head;
  uint8_t count;
};
SampleQueue sampleQueue[N_COUNT];
portMUX_TYPE queueMux = portMUX_INITIALIZER_UNLOCKED;  // callback (core 0) pushes, loop() (core 1) pops

// Sensor clock → master clock, per node (ESP-NOW callback only). offset = master millis at reception −
// sensor t_ms. The smallest offset seen belongs to the least-delayed packet, so it is tracked as a
// running minimum; it creeps up 1 ms/s so it can follow a sensor clock that runs slower than the
// master's (crystals differ by up to ~40 ppm = 0.04 ms/s), and is reset if it jumps by more than 1 s
// (sensor rebooted).
struct ClockSync {
  bool    valid;
  int32_t offset;
  uint8_t creep;
};
ClockSync clockSync[N_COUNT];

// Frame diagnostics per node, exposed per second as hdL… (frames that HELD the previous value because
// no sample was due — late or lost) and dpL… (samples DROPPED: queue overflow, or more than one
// period behind when the stream had to catch up). Both should be 0 in normal operation.
volatile uint32_t queueOverflow[N_COUNT] = {0};  // written in the callback
uint32_t heldCount[N_COUNT] = {0};                // written in loop()
uint32_t skipCount[N_COUNT] = {0};                // written in loop()
uint16_t heldRate[N_COUNT] = {0};
uint16_t dropRate[N_COUNT] = {0};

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

// Serve a gzipped asset from flash (web_assets.h). "no-cache": the browser revalidates, so after a
// flash the pages and their scripts always come from the same build.
void sendGzipped(AsyncWebServerRequest *r, const char *type, const uint8_t *gz, size_t len) {
  AsyncWebServerResponse *resp = r->beginResponse(200, type, gz, len);
  resp->addHeader("Content-Encoding", "gzip");
  resp->addHeader("Cache-Control", "no-cache");
  r->send(resp);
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

// Signed difference: the ESP-NOW callback may stamp lastSeen* a moment AFTER `now` was taken —
// unsigned, that wraps to ~49 days and would report the sensor offline for one snapshot.
bool sensorOnline(uint32_t lastSeen, uint32_t now) {
  return (int32_t)(now - lastSeen) < (int32_t)SENSOR_TIMEOUT_MS;
}

bool imuNodeOnline(int node, uint32_t now) {
  switch (node) {
    case N_LEFT:   return sensorOnline(lastSeenLeft, now);
    case N_RIGHT:  return sensorOnline(lastSeenRight, now);
    case N_PELVIC: return sensorOnline(lastSeenPelvic, now);
    default:       return sensorOnline(lastSeenThorax, now);
  }
}

// Bounded JSON writer: appends and silently stops at the end of the buffer
struct JsonOut {
  char *p, *end;
  JsonOut(char *buf, size_t size) : p(buf), end(buf + size - 1) { *p = 0; }
  void fmt(const char *f, ...) {
    va_list ap;
    va_start(ap, f);
    int n = vsnprintf(p, end - p + 1, f, ap);
    va_end(ap);
    if (n > 0) p = (n < end - p) ? p + n : end;
  }
  // An IMU value in wire units: gyro 0.1 °/s → 1 decimal (exact), accel mg → g with 2 decimals.
  // Integer formatting: a fraction of the cost of %f, which matters at 40 values per push.
  void imu(int16_t v, bool gyro) {
    int32_t x = v;
    if (!gyro) x = (x >= 0) ? (x + 5) / 10 : -((-x + 5) / 10);  // mg → 0.01 g, rounded
    const char *sign = "";
    if (x < 0) { sign = "-"; x = -x; }
    if (gyro) fmt("%s%ld.%01ld", sign, (long)(x / 10), (long)(x % 10));
    else      fmt("%s%ld.%02ld", sign, (long)(x / 100), (long)(x % 100));
  }
};

// Snapshot of all live values as JSON — sent by the WebSocket push and by the /data endpoint.
// "ms" = master millis() when the snapshot was taken, "seq" = pushSeq at that moment. The scalar IMU
// fields (lG … tAx) are the newest frame. A push (frames != nullptr) adds the 100 Hz frames built
// since the previous push: "f0" = master time of the first frame, "f" = one array of 20 values per
// frame (10 ms apart) in the key order of IMU_KEYS — lG,lA,lAy,lGr,lAx,rG,…,tAx. Returns the length.
size_t buildDataJson(char *buf, size_t bufSize, const ImuValues *frames = nullptr, int nFrames = 0,
                     uint32_t f0 = 0) {
  const uint32_t now = millis();
  bool nodeOk[N_COUNT];
  for (int k = 0; k < N_COUNT; k++) nodeOk[k] = imuNodeOnline(k, now);
  const bool handOk = sensorOnline(lastSeenHand, now);

  JsonOut o(buf, bufSize);
  o.fmt("{");
  // Offline sensors send zero/defaults, so the dashboard shows no frozen "phantom" values
  for (int k = 0; k < N_COUNT; k++)
    for (int i = 0; i < IMU_VALUES; i++) {
      o.fmt("\"%s\":", IMU_KEYS[k][i]);
      o.imu(nodeOk[k] ? imuLive[k][i] : IMU_OFFLINE[k][i], IMU_IS_GYRO[i]);
      o.fmt(",");
    }
  o.fmt("\"hW\":%.1f,\"hAx\":%.2f,\"hAy\":%.2f,\"hAz\":%.2f,",
        handOk ? handWeight : 0.0f, handOk ? handAx : 0.0f, handOk ? handAy : 0.0f, handOk ? handAz : 1.0f);
  o.fmt("\"lOk\":%s,\"rOk\":%s,\"pOk\":%s,\"tOk\":%s,\"hOk\":%s,\"err\":%d,\"jerk\":%s,",
        nodeOk[N_LEFT] ? "true" : "false", nodeOk[N_RIGHT] ? "true" : "false",
        nodeOk[N_PELVIC] ? "true" : "false", nodeOk[N_THORAX] ? "true" : "false",
        handOk ? "true" : "false", (int)currentError, isJerkAlert ? "true" : "false");
  o.fmt("\"lBatt\":%d,\"rBatt\":%d,\"pBatt\":%d,\"tBatt\":%d,\"mBatt\":%d,\"hBatt\":%d,",
        (int)leftBatt, (int)rightBatt, (int)pelvicBatt, (int)thoraxBatt, (int)masterBatt, (int)handBatt);
  o.fmt("\"rxL\":%u,\"rxR\":%u,\"rxP\":%u,\"rxT\":%u,\"rxH\":%u,",
        (unsigned)rxRate[S_LEFT], (unsigned)rxRate[S_RIGHT], (unsigned)rxRate[S_PELVIC],
        (unsigned)rxRate[S_THORAX], (unsigned)rxRate[S_HAND]);
  o.fmt("\"lsL\":%u,\"lsR\":%u,\"lsP\":%u,\"lsT\":%u,\"lsH\":%u,",
        (unsigned)lossRate[S_LEFT], (unsigned)lossRate[S_RIGHT], (unsigned)lossRate[S_PELVIC],
        (unsigned)lossRate[S_THORAX], (unsigned)lossRate[S_HAND]);
  o.fmt("\"ms\":%lu,\"seq\":%lu,", (unsigned long)now, (unsigned long)pushSeq);
  o.fmt("\"hdL\":%u,\"hdR\":%u,\"hdP\":%u,\"hdT\":%u,\"dpL\":%u,\"dpR\":%u,\"dpP\":%u,\"dpT\":%u",
        (unsigned)heldRate[N_LEFT], (unsigned)heldRate[N_RIGHT], (unsigned)heldRate[N_PELVIC],
        (unsigned)heldRate[N_THORAX], (unsigned)dropRate[N_LEFT], (unsigned)dropRate[N_RIGHT],
        (unsigned)dropRate[N_PELVIC], (unsigned)dropRate[N_THORAX]);
  if (frames) {
    o.fmt(",\"f0\":%lu,\"f\":[", (unsigned long)f0);
    for (int j = 0; j < nFrames; j++) {
      o.fmt(j ? ",[" : "[");
      for (int k = 0; k < N_COUNT; k++)
        for (int i = 0; i < IMU_VALUES; i++) {
          if (k || i) o.fmt(",");
          o.imu(frames[j][k][i], IMU_IS_GYRO[i]);
        }
      o.fmt("]");
    }
    o.fmt("]");
  }
  o.fmt("}");
  return o.p - buf;
}

// Web server Endpoint: one JSON snapshot (polling fallback; the dashboards use the /ws push)
void handleData(AsyncWebServerRequest *request) {
  char buf[1280];
  buildDataJson(buf, sizeof(buf));
  request->send(200, "application/json", buf);
}

void onWsEvent(AsyncWebSocket *wsServer, AsyncWebSocketClient *client, AwsEventType type,
               void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    // Drop snapshots for a client that cannot keep up (e.g. phone tab in the background) instead
    // of disconnecting it — the dashboard sees a "seq" gap and simply continues.
    client->setCloseClientOnQueueFull(false);
    // Send each ~1 KB push immediately. With Nagle on, small frames wait for the phone's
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

// IMU node index (N_*) of a sensor ID, -1 for the hand unit / unknown IDs
int imuNodeForSensor(uint8_t id) {
  switch (id) {
    case WCS_ID_LEFT:   return N_LEFT;
    case WCS_ID_RIGHT:  return N_RIGHT;
    case WCS_ID_PELVIS: return N_PELVIC;
    case WCS_ID_THORAX: return N_THORAX;
    default:            return -1;
  }
}

// One sample → the node's 5 values in JSON key order (wire units)
void imuSampleToValues(int node, const WcsImuSample &s, int16_t out[IMU_VALUES]) {
  const bool body = (node == N_PELVIC || node == N_THORAX);  // body frame: gyro_x = yaw, gyro_roll = pitch
  out[0] = body ? s.gyro_roll : s.gyro_x;  // lG/rG = pitch rate (roll-off) | pG/tG = sagittal pitch rate
  out[1] = s.accel_z;                      // lA … tA  = vertical
  out[2] = s.accel_y;                      // lAy … tAy
  out[3] = body ? s.gyro_x : s.gyro_roll;  // lGr/rGr = roll rate | pYaw/tYaw = yaw rate
  out[4] = s.accel_x;                      // lAx … tAx
}

// Foot impact alert, checked on every sample (so a peak in the older sample of a packet is not
// missed): hard landing (high vertical impact) without roll-off.
void checkFootImpact(int node, const WcsImuSample &s) {
  if (node != N_LEFT && node != N_RIGHT) return;
  const float g  = wcsGyroFromWire(s.gyro_x);
  const float az = wcsAccelFromWire(s.accel_z);
  if (fabsf(az) > ACCEL_MAX && fabsf(g) < GYRO_MIN) {
    uint32_t t = millis();
    portENTER_CRITICAL(&alertMux);
    if (node == N_LEFT) currentError = (currentError == ERR_RIGHT) ? ERR_BOTH : ERR_LEFT;
    else                currentError = (currentError == ERR_LEFT)  ? ERR_BOTH : ERR_RIGHT;
    errorStartTime = t;
    portEXIT_CRITICAL(&alertMux);
  }
}

// Stamp a packet's samples with the master time they were taken and queue them for the frames.
// The packet's t_ms is the sensor millis() of its newest sample; samples are WCS_IMU_PERIOD_MS apart.
void queueImuSamples(int node, const WcsImuPacket &p, uint32_t tRx) {
  ClockSync &c = clockSync[node];
  const int32_t d = (int32_t)(tRx - p.t_ms);
  const bool reset = !c.valid || d - c.offset > 1000 || c.offset - d > 1000;
  if (reset) {
    c.valid = true; c.offset = d; c.creep = 0;
  } else if (d <= c.offset) {
    c.offset = d; c.creep = 0;               // least-delayed packet so far
  } else if (++c.creep >= 1000 / (WCS_IMU_PERIOD_MS * WCS_IMU_SAMPLES_PER_PACKET)) {
    c.offset++; c.creep = 0;                 // +1 ms per second of packets
  }
  const uint32_t tNewest = p.t_ms + (uint32_t)c.offset;

  SampleQueue &sq = sampleQueue[node];
  portENTER_CRITICAL(&queueMux);
  if (reset) sq.count = 0;  // queued samples carry times from the old offset
  for (uint8_t i = 0; i < p.n; i++) {
    if (sq.count == SAMPLE_QUEUE_LEN) {  // full (loop() stalled): drop the oldest
      sq.head = (sq.head + 1) % SAMPLE_QUEUE_LEN;
      sq.count--;
      queueOverflow[node]++;
    }
    TimedSample &ts = sq.q[(sq.head + sq.count) % SAMPLE_QUEUE_LEN];
    ts.t = tNewest - (uint32_t)(p.n - 1 - i) * WCS_IMU_PERIOD_MS;
    ts.s = p.s[i];
    sq.count++;
  }
  portEXIT_CRITICAL(&queueMux);
}

void handleImuPacket(int slot, const uint8_t *data, int len) {
  const uint32_t tRx = millis();
  if (len < (int)WCS_IMU_PACKET_HEADER_BYTES) return;
  WcsImuPacket p;
  memset(&p, 0, sizeof(p));
  memcpy(&p, data, std::min((size_t)len, sizeof(p)));  // copy: the radio buffer may be unaligned
  if (p.n < 1 || p.n > WCS_IMU_SAMPLES_PER_PACKET ||
      len < (int)(WCS_IMU_PACKET_HEADER_BYTES + p.n * sizeof(WcsImuSample))) return;
  const int node = imuNodeForSensor(p.h.sensor_id);
  if (node < 0) return;
  if (!acceptSeq(slot, p.seq)) return;

  for (uint8_t i = 0; i < p.n; i++) checkFootImpact(node, p.s[i]);
  queueImuSamples(node, p, tRx);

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

  // Rates per second over the time since the previous packet (sensor clock; a reboot of the hand
  // unit or a long gap falls under the cap). Independent of how often the hand unit sends.
  uint32_t dtMs = p.t_ms - prevHandTms;
  prevHandTms = p.t_ms;
  if (dtMs > HAND_JERK_DT_MAX_MS) dtMs = HAND_JERK_DT_MAX_MS;
  if (dtMs < HAND_JERK_DT_MIN_MS) dtMs = HAND_JERK_DT_MIN_MS;
  const float dtS        = dtMs / 1000.0f;
  const float forceRate  = dWeight / dtS;    // g (grams) per second
  const float motionRate = accelJerk / dtS;  // g (acceleration) per second
  const float handJerk   = forceRate / HAND_FORCE_RATE_FULL + motionRate / HAND_MOTION_RATE_FULL;

  // Latch (cleared in loop() after ALERT_HOLD_MS) — a one-packet spike must survive until the next push.
  if (handJerk > 1.0f) {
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

// The sample for frame time F from a node's queue (loop() only). If the stream fell behind (e.g. after
// a late burst), samples taken more than SAMPLE_WINDOW_MS before F are skipped as long as a newer one
// is also due; then the oldest queued sample taken at most SAMPLE_WINDOW_MS after F is used.
// Returns false if no sample is due (late or lost) — the frame then holds the previous value.
bool takeFrameSample(int node, uint32_t F, WcsImuSample &out) {
  SampleQueue &sq = sampleQueue[node];
  bool got = false;
  portENTER_CRITICAL(&queueMux);
  while (sq.count >= 2 &&
         (int32_t)(sq.q[(sq.head + 1) % SAMPLE_QUEUE_LEN].t - F) <= (int32_t)FRAME_MS - SAMPLE_WINDOW_MS) {
    sq.head = (sq.head + 1) % SAMPLE_QUEUE_LEN;  // head was taken > SAMPLE_WINDOW_MS before F
    sq.count--;
    skipCount[node]++;
  }
  if (sq.count >= 1 && (int32_t)(sq.q[sq.head].t - F) <= SAMPLE_WINDOW_MS) {
    out = sq.q[sq.head].s;
    sq.head = (sq.head + 1) % SAMPLE_QUEUE_LEN;
    sq.count--;
    got = true;
  }
  portEXIT_CRITICAL(&queueMux);
  return got;
}

// Build frame F (master time) into `out` and update the live values (loop() only)
void buildFrame(uint32_t F, uint32_t now, ImuValues &out) {
  for (int k = 0; k < N_COUNT; k++) {
    const bool online = imuNodeOnline(k, now);
    WcsImuSample s;
    if (takeFrameSample(k, F, s)) imuSampleToValues(k, s, imuLive[k]);
    else if (online) heldCount[k]++;
    memcpy(out[k], online ? imuLive[k] : IMU_OFFLINE[k], sizeof(out[k]));
  }
}

void setup() {
  // Reduce CPU from 240 MHz default — 160 MHz is sufficient for WiFi AP+STA + ESP-NOW + HTTP
  setCpuFrequencyMhz(160);

  auto cfg = M5.config();
  cfg.output_power = false;  // 5 V boost for the Grove/Hat port off: nothing is attached, saves battery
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
      sendGzipped(r, "text/html", WEB_INDEX_HTML_GZ, WEB_INDEX_HTML_GZ_LEN);
    });
    server.on("/solo", HTTP_GET, [](AsyncWebServerRequest *r) {
      sendGzipped(r, "text/html", WEB_SOLO_HTML_GZ, WEB_SOLO_HTML_GZ_LEN);
    });
    server.on("/common.js", HTTP_GET, [](AsyncWebServerRequest *r) {
      sendGzipped(r, "application/javascript", WEB_COMMON_JS_GZ, WEB_COMMON_JS_GZ_LEN);
    });
    server.on("/index.js", HTTP_GET, [](AsyncWebServerRequest *r) {
      sendGzipped(r, "application/javascript", WEB_INDEX_JS_GZ, WEB_INDEX_JS_GZ_LEN);
    });
    server.on("/solo.js", HTTP_GET, [](AsyncWebServerRequest *r) {
      sendGzipped(r, "application/javascript", WEB_SOLO_JS_GZ, WEB_SOLO_JS_GZ_LEN);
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
    static uint32_t prevHeld[N_COUNT] = {0};
    static uint32_t prevDrop[N_COUNT] = {0};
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
      for (int k = 0; k < N_COUNT; k++) {
        uint32_t h = heldCount[k];
        heldRate[k] = (uint16_t)((h - prevHeld[k]) * 1000UL / elapsed);
        prevHeld[k] = h;
        uint32_t d = skipCount[k] + queueOverflow[k];
        dropRate[k] = (uint16_t)((d - prevDrop[k]) * 1000UL / elapsed);
        prevDrop[k] = d;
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
  static WcsBattery masterBattery;
  static bool     masterBattShown = false;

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

  // --- MASTER BATTERY (one reading per second, smoothed; redraw only when the % changes) ---
  if (masterBattery.update() || !masterBattShown) {
    masterBattShown = true;
    masterBatt = masterBattery.level();
    M5.Display.setCursor(5, 93);
    M5.Display.setTextColor(YELLOW, BLACK);
    M5.Display.printf("BAT: %3d%%        ", (int)masterBatt);
  }

  // --- 50 Hz PUSH of the 100 Hz frames to every connected dashboard ---
  // Fixed schedule (nextPushMs += interval) rather than "20 ms after the last one", so the average
  // rate stays at 50 Hz as long as the loop is never more than 100 ms late. On hardware the loop
  // sometimes stalls for tens of ms (most likely in ws.textAll while the radio is busy) and then
  // catches up. The frames are on their own exact 10 ms grid, so this jitter only changes how many
  // frames a push carries (normally 2), not their timing.
  // Frames are built even without a client: that keeps the queues drained and /data current.
  static uint32_t nextPushMs = 0;
  static uint32_t nextFrameMs = 0;  // master time of the next frame to build (0 = not started)
  uint32_t t = millis();
  if ((int32_t)(t - nextPushMs) >= 0) {
    if ((int32_t)(t - nextPushMs) > 100) nextPushMs = t;  // fell far behind — resync instead of bursting
    nextPushMs += PUSH_INTERVAL_MS;

    const uint32_t lastDue = t - FRAME_DELAY_MS;  // frames up to this time are built now
    if (nextFrameMs == 0) nextFrameMs = lastDue - lastDue % FRAME_MS;
    int nDue = (int32_t)(lastDue - nextFrameMs) >= 0 ? (int)((lastDue - nextFrameMs) / FRAME_MS) + 1 : 0;
    if (nDue > MAX_FRAMES_PER_PUSH) {  // long stall: skip the oldest (takeFrameSample catches up)
      nextFrameMs += (uint32_t)(nDue - MAX_FRAMES_PER_PUSH) * FRAME_MS;
      nDue = MAX_FRAMES_PER_PUSH;
    }
    static ImuValues frames[MAX_FRAMES_PER_PUSH];
    const uint32_t f0 = nextFrameMs;
    for (int i = 0; i < nDue; i++, nextFrameMs += FRAME_MS) buildFrame(nextFrameMs, t, frames[i]);

    if (ws.count() > 0) {
      static char buf[4096];  // ~1 KB normally; 10 frames + scalars stay below ~2.7 KB
      pushSeq++;
      size_t len = buildDataJson(buf, sizeof(buf), frames, nDue, f0);
      ws.textAll(buf, len);
    }
  }

  // Sleep until the next push is due (the web server runs in its own AsyncTCP task).
  int32_t wait = (int32_t)(nextPushMs - millis());
  delay(wait > 0 ? (uint32_t)wait : 1);
}