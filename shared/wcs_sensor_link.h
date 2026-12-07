#pragma once
// =============================================================================================
// Sensor-side ESP-NOW link to the master (protocol v2, see wcs_protocol.h).
// Used by every sensor node: feet, pelvis, thorax (via wcs_imu_node.h) and the hand unit.
//
//   wcsLinkBegin(id)        WiFi STA + ESP-NOW, 6 Mbit/s, callbacks, broadcast peer
//   wcsScanForMaster()      HELLO on channel 1..13 → learns master MAC + channel (blocks ≤ ~4 s)
//   wcsSendToMaster(p, n)   unicast to the master; throttled to one probe per 500 ms while lost
//   wcsMasterConnected()    a packet was delivered (MAC-level ACK) within the last 3 s
//   wcsShouldRescan()       lost (or never found) and the last search is ≥ 10 s ago
//   wcsTakeTareRequest()    the master asked this node to tare (hand unit)
//
// Header-only: each firmware is a single translation unit (main.cpp).
// =============================================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "wcs_protocol.h"

// PHY rate for ESP-NOW frames sent by the sensors. Default would be 1 Mbit/s (802.11b, ~0.8 ms per
// packet incl. preamble). 6 Mbit/s OFDM needs ~0.15 ms and still has a large margin for 3–5 m at
// 11 dBm. Only the sensors change their rate; the master receives any rate.
#define WCS_ESPNOW_RATE WIFI_PHY_RATE_6M

namespace wcs_link {
  static const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  static uint8_t  sensorId = 0;
  static uint8_t  masterMac[6] = {0};
  static volatile bool haveMaster = false;  // master MAC known (set once found, kept across losses)
  static uint8_t  channel = 1;              // channel we are on / the master was found on
  static uint16_t seq = 0;
  static uint32_t lastProbeMs = 0;
  static uint32_t lastScanMs = 0;

  // Written by the ESP-NOW callbacks (WiFi task)
  static volatile bool     helloAck = false;
  static volatile uint8_t  helloAckChannel = 0;
  static uint8_t           helloAckMac[6] = {0};
  static volatile uint32_t lastDeliveredMs = 0;
  static volatile bool     tareRequested = false;

  static void setChannel(uint8_t ch) {
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
  }

  static void addPeer(const uint8_t *mac) {
    if (esp_now_is_peer_exist(mac)) return;
    esp_now_peer_info_t peer;
    memset(&peer, 0, sizeof(peer));
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = 0;          // 0 = whatever channel the radio is on → survives channel hops
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
  }

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    const uint8_t *mac = info->src_addr;
#else
  static void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
    WcsHeader h;
    if (!wcsParseHeader(data, len, h) || h.sensor_id != sensorId) return;
    if (h.type == WCS_MSG_HELLO_ACK && len >= (int)sizeof(WcsHelloAck)) {
      memcpy(helloAckMac, mac, 6);
      helloAckChannel = data[sizeof(WcsHeader)];
      helloAck = true;
    } else if (h.type == WCS_MSG_TARE) {
      tareRequested = true;
    }
  }

  // Unicast frames report SUCCESS only when the master's radio acknowledged them.
  static void onSent(const uint8_t *mac, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS && haveMaster && memcmp(mac, masterMac, 6) == 0) {
      lastDeliveredMs = millis();
    }
  }
}  // namespace wcs_link

inline bool wcsLinkBegin(uint8_t sensorId) {
  using namespace wcs_link;
  wcs_link::sensorId = sensorId;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_11dBm);  // 3–5 m to the master is enough; saves battery
  if (esp_now_init() != ESP_OK) return false;
  esp_wifi_config_espnow_rate(WIFI_IF_STA, WCS_ESPNOW_RATE);  // must follow esp_wifi_start() (WiFi.mode)
  esp_now_register_recv_cb(onRecv);
  esp_now_register_send_cb(onSent);
  addPeer(BROADCAST);
  return true;
}

inline uint8_t wcsLinkChannel() { return wcs_link::channel; }

// Signed difference: the send callback may stamp lastDeliveredMs a moment after millis() was read
// here — unsigned, that would wrap and report the link as lost.
inline bool wcsMasterConnected() {
  return wcs_link::haveMaster &&
         (int32_t)(millis() - wcs_link::lastDeliveredMs) < (int32_t)WCS_LINK_TIMEOUT_MS;
}

inline bool wcsShouldRescan() {
  return !wcsMasterConnected() && (millis() - wcs_link::lastScanMs) >= WCS_RESCAN_INTERVAL_MS;
}

// Search channels for the master (current channel first). Returns the channel, or 0 if not found
// (the radio then goes back to the previous channel and keeps probing the known master there).
inline uint8_t wcsScanForMaster() {
  using namespace wcs_link;
  lastScanMs = millis();
  WcsHello hello;
  wcsFillHeader(hello.h, WCS_MSG_HELLO, sensorId);

  uint8_t found = 0;
  for (uint8_t i = 0; i < 13 && !found; i++) {
    // i = 0 → current channel; i = 1..12 → channels 1..13 without the current one
    uint8_t ch = (i == 0) ? channel : (uint8_t)(i < channel ? i : i + 1);
    setChannel(ch);
    delay(15);  // let the radio settle on the new channel
    for (int attempt = 0; attempt < 5 && !found; attempt++) {
      helloAck = false;
      esp_now_send(BROADCAST, (const uint8_t *)&hello, sizeof(hello));
      uint32_t start = millis();
      while (millis() - start < 50) {
        if (helloAck) { found = helloAckChannel ? helloAckChannel : ch; break; }
        delay(1);
      }
      if (!found) delay(5);
    }
  }

  if (found) {
    if (haveMaster && memcmp(masterMac, helloAckMac, 6) != 0) esp_now_del_peer(masterMac);  // another master
    memcpy(masterMac, helloAckMac, 6);
    addPeer(masterMac);
    channel = found;
    haveMaster = true;
    lastDeliveredMs = millis();  // count as connected right away
  }
  setChannel(channel);
  lastScanMs = millis();
  return found;
}

// Unicast `len` bytes to the master. Returns true if the packet was queued for sending.
inline bool wcsSendToMaster(const void *pkt, size_t len) {
  using namespace wcs_link;
  if (!haveMaster) return false;
  if (!wcsMasterConnected()) {
    if (millis() - lastProbeMs < WCS_PROBE_INTERVAL_MS) return false;
    lastProbeMs = millis();
  }
  return esp_now_send(masterMac, (const uint8_t *)pkt, len) == ESP_OK;
}

inline uint16_t wcsNextSeq() { return wcs_link::seq++; }

inline bool wcsTakeTareRequest() {
  if (!wcs_link::tareRequested) return false;
  wcs_link::tareRequested = false;
  return true;
}
