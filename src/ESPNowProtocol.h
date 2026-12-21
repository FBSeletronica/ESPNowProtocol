/*
 * ESPNowProtocol.h
 *
 * Lightweight communication layer built on top of ESP-NOW for ESP32 devices.
 * The library provides logical node addressing, optional automatic peer
 * discovery, non-blocking reliable delivery with ACK/retry, and basic link
 * diagnostics such as RSSI and link quality estimation.
 *
 * Author: Fabio Souza
 * License: MIT
 */

#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_idf_version.h>

#include "ESPNowTypes.h"

// ESP-IDF 5.x (Arduino-ESP32 core 3.x) passes an esp_now_recv_info_t to the
// receive callback, which also carries RSSI. ESP-IDF 4.x (core 2.x) only
// passes the sender MAC address, so RSSI is not available there.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
#define ENP_HAS_RECV_INFO 1
#else
#define ENP_HAS_RECV_INFO 0
#endif

#define ENP_MAX_PEERS 10

// Runtime metadata maintained for each known peer in the network.
typedef struct {
  uint8_t id;
  uint8_t mac[6];
  unsigned long lastSeen;
  bool active;
  int8_t rssi;
  // Set when another device was seen using this node id with a different MAC.
  bool collision;
  uint8_t collisionMac[6];
} enp_peer_t;

// User callback signature for application payload reception.
typedef void (*enp_receive_cb_t)(
  uint8_t src,
  uint8_t id,
  const uint8_t *data,
  uint8_t len,
  int8_t rssi
);

// User callback invoked when two devices are seen using the same node id.
// knownMac is the MAC already associated with the id (this device's own MAC
// when the id is this node's own id) and otherMac is the conflicting one.
typedef void (*enp_collision_cb_t)(
  uint8_t id,
  const uint8_t *knownMac,
  const uint8_t *otherMac
);

class ESPNowProtocol {
public:
  // Initializes Wi-Fi in station mode and prepares ESP-NOW callbacks/peers.
  bool begin();

  // Processes retries, periodic HELLO/HEARTBEAT frames, and peer timeouts.
  void loop();

  // Sets the logical identifier used as packet source address.
  void setNodeId(uint8_t id);

  // Registers a peer using a logical node id and its ESP-NOW MAC address.
  bool addPeer(uint8_t id, const uint8_t *mac);

  // Enables or disables broadcast-based peer discovery. When enabled, this
  // node periodically announces itself with HELLO frames and learns unknown
  // nodes that announce themselves the same way. When disabled, only peers
  // registered with addPeer() (or learned earlier) are tracked; heartbeats
  // keep known peers alive but never add new ones.
  void enableAutoDiscovery(bool enable);

  // Sends a packet immediately without reliability tracking.
  void send(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len);

  // Queues a packet for ACK-based delivery with automatic retry.
  bool sendReliable(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len);

  // Registers the application callback invoked for incoming data packets.
  void onReceive(enp_receive_cb_t cb);

  // Returns the most recently observed RSSI for a peer.
  int8_t getPeerRSSI(uint8_t id);

  // Converts RSSI into a coarse percentage-based quality estimate.
  uint8_t getLinkQuality(uint8_t id);

  // Returns true if any node id collision has been detected since the last
  // clearCollisions() call, including a collision with this node's own id.
  bool hasCollision();

  // Returns true if more than one device was seen using the given peer id.
  bool hasPeerCollision(uint8_t id);

  // Returns true if another device was seen using this node's own id.
  bool hasNodeIdCollision();

  // Clears every collision flag so new collisions can be detected again.
  void clearCollisions();

  // Registers a callback invoked when a node id collision is first detected.
  // It runs in the ESP-NOW receive context, so keep it short.
  void onCollision(enp_collision_cb_t cb);

private:
  // Static trampoline used by the ESP-NOW receive callback API.
#if ENP_HAS_RECV_INFO
  static void onReceiveInternal(const esp_now_recv_info_t *info, const uint8_t *data, int len);
#else
  static void onReceiveInternal(const uint8_t *mac, const uint8_t *data, int len);
#endif

  // Shared receive handler used by both callback signatures.
  void handleReceive(const uint8_t *srcMac, const uint8_t *data, int len, int8_t rssi);

  // Flags a node id collision and notifies the user callback once.
  void reportCollision(uint8_t id, const uint8_t *knownMac, const uint8_t *otherMac);

  uint8_t nodeId = 0;
  uint8_t seqCounter = 0;

  enp_receive_cb_t receiveCallback = nullptr;
  enp_collision_cb_t collisionCallback = nullptr;

  bool nodeIdCollision = false;

  // Tracks the packet currently waiting for an ACK.
  bool waitingAck = false;
  uint8_t pendingSeq = 0;
  unsigned long ackStartTime = 0;
  uint8_t retryCount = 0;

  enp_packet_t lastPacket;

  static const uint8_t MAX_RETRIES = 3;
  static const uint16_t ACK_TIMEOUT = 100;

  static const uint8_t QUEUE_SIZE = 5;

  enp_packet_t queue[QUEUE_SIZE];

  uint8_t queueHead = 0;
  uint8_t queueTail = 0;
  bool queueFull = false;

  enp_peer_t peers[ENP_MAX_PEERS];
  uint8_t peerCount = 0;

  bool autoDiscovery = false;
  unsigned long lastHello = 0;
  static const uint16_t HELLO_INTERVAL = 3000;

  unsigned long lastHeartbeat = 0;
  static const uint16_t HEARTBEAT_INTERVAL = 2000;
  static const uint16_t PEER_TIMEOUT = 5000;

  // Ring-buffer helpers for reliable outbound traffic.
  bool isQueueEmpty();
  void pushQueue(const enp_packet_t &pkt);
  bool popQueue(enp_packet_t &pkt);

  // Looks up the ESP-NOW MAC address associated with a logical node id.
  const uint8_t* findPeerMac(uint8_t id);

  // Registers a MAC address with ESP-NOW if it is not registered yet.
  static void ensureEspNowPeer(const uint8_t *mac);
};
