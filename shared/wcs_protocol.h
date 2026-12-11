#pragma once
// =============================================================================================
// WCS sensor radio protocol, version 2 (ESP-NOW) — shared by the master and every sensor node.
// Included via `build_flags = -I$PROJECT_DIR/../shared` in each platformio.ini.
//
// WHY VERSION 2
// Version 1: every sensor BROADCAST each reading (~100/s) and the master answered every single
// packet with an ESP-NOW ACK, all at the default 1 Mbit/s. Measured on hardware (2026-12-07,
// feet + pelvis + thorax, home WiFi): ~360 sensor packets + ~360 ACKs per second ≈ half of the
// channel's airtime, 30 % of the master's ACK sends failed for lack of TX buffers, and the master
// received the sensor data in bursts (all four sensors frozen for 20–50 ms, 15 % of snapshots).
//
// Version 2:
//   * Sensor → master data is UNICAST to the master's MAC. The WiFi MAC acknowledges and retries
//     unicast frames by itself, so the master sends nothing back per packet.
//   * IMU nodes sample at a fixed 100 Hz and pack 2 samples per packet → 50 packets/s per node.
//   * Sensors transmit at 6 Mbit/s OFDM (WCS_ESPNOW_RATE in wcs_sensor_link.h) instead of 1 Mbit/s.
//   Together: ~200 short frames/s for four IMU nodes, a few percent of airtime instead of ~50 %.
//   * Every data packet carries a 16-bit sequence number; the master counts the gaps (lost packets)
//     and reports them per sensor as lsL/lsR/lsP/lsT/lsH (packets/s) next to rxL… (received/s).
//
// HANDSHAKE / CHANNEL SEARCH
//   sensor  → broadcast HELLO on channel 1..13 (current channel first), 5 tries × 50 ms each
//   master  → unicast HELLO_ACK {channel} to the sender
//   sensor  → remembers the master MAC + channel and sends data unicast from then on.
//   Link state on the sensor = MAC-level delivery success reported by the ESP-NOW send callback;
//   on the master = time of the last packet (SENSOR_TIMEOUT_MS).
//
// Old (v1) firmware is NOT compatible: flash the master and all sensors together.
// =============================================================================================
#include <stdint.h>
#include <math.h>

#define WCS_MAGIC          0x57  // 'W' — first byte of every v2 packet (v1 packets began with the sensor ID 1–5)
#define WCS_PROTO_VERSION  2

// Sensor IDs (unchanged from v1)
enum : uint8_t {
  WCS_ID_LEFT   = 1,
  WCS_ID_RIGHT  = 2,
  WCS_ID_HAND   = 3,
  WCS_ID_PELVIS = 4,
  WCS_ID_THORAX = 5,
};

// Message types
enum : uint8_t {
  WCS_MSG_HELLO     = 1,  // sensor → broadcast  (channel search)
  WCS_MSG_HELLO_ACK = 2,  // master → sensor     (unicast reply, carries the channel)
  WCS_MSG_IMU       = 3,  // IMU node → master   (feet, pelvis, thorax)
  WCS_MSG_HAND      = 4,  // hand unit → master  (force + accel)
  WCS_MSG_TARE      = 5,  // master → hand unit  (zero the load cell)
};

// Timing
#define WCS_IMU_PERIOD_MS           10     // 100 Hz sampling. The BMI270 accel runs at its reset ODR of 100 Hz
                                           // (M5Unified does not touch ACC_CONF); the gyro at 200 Hz.
#define WCS_IMU_SAMPLES_PER_PACKET  2      // → one packet every 20 ms, matching the master's 50 Hz push
#define WCS_LINK_TIMEOUT_MS         3000   // sensor: master counts as lost after 3 s without a delivered packet
#define WCS_PROBE_INTERVAL_MS       500    // sensor: while lost, send only one packet per 500 ms (saves battery/airtime)
#define WCS_RESCAN_INTERVAL_MS      10000  // sensor: while lost, search all channels every 10 s

// ---------------------------------------------------------------------------------------------
// Packets (packed, little-endian — both ends are ESP32)
// ---------------------------------------------------------------------------------------------
struct __attribute__((packed)) WcsHeader {
  uint8_t magic;      // WCS_MAGIC
  uint8_t version;    // WCS_PROTO_VERSION
  uint8_t type;       // WCS_MSG_*
  uint8_t sensor_id;  // sender for sensor → master; addressee for master → sensor
};

struct __attribute__((packed)) WcsHello {
  WcsHeader h;
};

struct __attribute__((packed)) WcsHelloAck {
  WcsHeader h;
  uint8_t   channel;  // the master's WiFi channel
};

struct __attribute__((packed)) WcsTare {
  WcsHeader h;
};

// One IMU sample. Gyro in 0.1 °/s, accel in mg (int16: ±3276 °/s, ±32 g — the BMI270 runs at
// ±2000 °/s and ±8 g). Field meaning per node — the master maps it to the JSON keys:
//   feet (foot frame):    gyro_x = pitch rate (+ = toes up)   gyro_roll = roll rate
//                         accel_y = toward the toes, accel_z = out of the instep, accel_x = lateral
//                                                             → lG lGr lAx lAy lA  (r… for right)
//                         (sensor on the laces; the dashboards take out the instep tilt with ZERO)
//   pelvis/thorax (body): gyro_x = yaw rate                   gyro_roll = sagittal pitch rate
//                         accel_z = vertical, accel_y = sagittal, accel_x = lateral
//                                                             → pYaw pG pA pAy pAx  (t… for thorax)
struct __attribute__((packed)) WcsImuSample {
  int16_t gyro_x;
  int16_t gyro_roll;
  int16_t accel_x;
  int16_t accel_y;
  int16_t accel_z;
};

struct __attribute__((packed)) WcsImuPacket {
  WcsHeader    h;
  uint8_t      battery;  // 0–100 %, 0 = not read yet
  uint8_t      n;        // valid samples in s[] (1..WCS_IMU_SAMPLES_PER_PACKET), oldest first
  uint16_t     seq;      // +1 per packet; gaps at the master = lost packets
  uint32_t     t_ms;     // sensor millis() of the newest sample (for later time alignment)
  WcsImuSample s[WCS_IMU_SAMPLES_PER_PACKET];
};
#define WCS_IMU_PACKET_HEADER_BYTES (sizeof(WcsImuPacket) - WCS_IMU_SAMPLES_PER_PACKET * sizeof(WcsImuSample))

struct __attribute__((packed)) WcsHandPacket {
  WcsHeader h;
  uint8_t   battery;   // 0–100 %, 0 = not read yet
  uint8_t   reserved;
  uint16_t  seq;       // +1 per packet
  uint32_t  t_ms;      // sensor millis() of the reading
  float     weight;    // grams, + = push, − = pull
  int16_t   accel_x;   // mg
  int16_t   accel_y;   // mg
  int16_t   accel_z;   // mg
};

static_assert(sizeof(WcsHeader)     == 4,  "WcsHeader layout");
static_assert(sizeof(WcsImuSample)  == 10, "WcsImuSample layout");
static_assert(sizeof(WcsImuPacket)  == 12 + 10 * WCS_IMU_SAMPLES_PER_PACKET, "WcsImuPacket layout");
static_assert(sizeof(WcsHandPacket) == 22, "WcsHandPacket layout");

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------
inline void wcsFillHeader(WcsHeader &h, uint8_t type, uint8_t sensorId) {
  h.magic = WCS_MAGIC;
  h.version = WCS_PROTO_VERSION;
  h.type = type;
  h.sensor_id = sensorId;
}

// True if `data` starts with a v2 header. Fills `h` (copied — the buffer may be unaligned).
inline bool wcsParseHeader(const uint8_t *data, int len, WcsHeader &h) {
  if (len < (int)sizeof(WcsHeader)) return false;
  h.magic = data[0]; h.version = data[1]; h.type = data[2]; h.sensor_id = data[3];
  return h.magic == WCS_MAGIC && h.version == WCS_PROTO_VERSION;
}

inline int16_t wcsToWire(float v, float scale) {
  float x = roundf(v * scale);
  if (x >  32767.0f) x =  32767.0f;
  if (x < -32767.0f) x = -32767.0f;
  return (int16_t)x;
}
inline int16_t wcsGyroToWire(float dps) { return wcsToWire(dps, 10.0f); }   // 0.1 °/s
inline int16_t wcsAccelToWire(float g)  { return wcsToWire(g, 1000.0f); }   // mg
inline float wcsGyroFromWire(int16_t v) { return v * 0.1f; }
inline float wcsAccelFromWire(int16_t v) { return v * 0.001f; }
