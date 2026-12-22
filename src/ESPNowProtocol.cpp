/*
 * ESPNowProtocol.cpp
 *
 * Implementation of a lightweight ESP-NOW communication layer for ESP32.
 * This module handles peer tracking, broadcast discovery, ACK-based retries,
 * packet queueing, and delivery of received payloads to the user callback.
 *
 * Author: Fabio Souza
 * License: MIT
 */

#include "ESPNowProtocol.h"

// Single active instance used by the static ESP-NOW receive callback.
static ESPNowProtocol* instance = nullptr;

// ESP-NOW broadcast address used for discovery and heartbeat frames.
static const uint8_t broadcastMac[] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

// --------------------------------------------------

bool ESPNowProtocol::isQueueEmpty()
{
  return (!queueFull && (queueHead == queueTail));
}

void ESPNowProtocol::pushQueue(const enp_packet_t &pkt)
{
  // Overwrite the oldest entry when the queue is already full.
  queue[queueHead] = pkt;

  if (queueFull)
  {
    queueTail = (queueTail + 1) % QUEUE_SIZE;
  }

  queueHead = (queueHead + 1) % QUEUE_SIZE;
  queueFull = (queueHead == queueTail);
}

bool ESPNowProtocol::popQueue(enp_packet_t &pkt)
{
  if (isQueueEmpty()) return false;

  pkt = queue[queueTail];
  queueFull = false;

  queueTail = (queueTail + 1) % QUEUE_SIZE;

  return true;
}

// --------------------------------------------------

const uint8_t* ESPNowProtocol::findPeerMac(uint8_t id)
{
  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].id == id && peers[i].active)
    {
      return peers[i].mac;
    }
  }
  return nullptr;
}

// --------------------------------------------------

int8_t ESPNowProtocol::getPeerRSSI(uint8_t id)
{
  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].id == id)
    {
      return peers[i].rssi;
    }
  }
  return 0;
}

// --------------------------------------------------

uint8_t ESPNowProtocol::getLinkQuality(uint8_t id)
{
  int8_t rssi = getPeerRSSI(id);

  // 0 means no RSSI is known for this peer yet (or the core cannot report it).
  if (rssi == 0) return 0;

  if (rssi >= -50) return 100;
  if (rssi >= -60) return 80;
  if (rssi >= -70) return 60;
  if (rssi >= -80) return 40;
  if (rssi >= -90) return 20;

  return 0;
}

// --------------------------------------------------

bool ESPNowProtocol::begin()
{
  instance = this;

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK)
  {
    return false;
  }

  // Register the broadcast peer once so broadcast transmissions are allowed.
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, broadcastMac, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (!esp_now_is_peer_exist(broadcastMac))
  {
    esp_now_add_peer(&peerInfo);
  }

  esp_now_register_recv_cb(ESPNowProtocol::onReceiveInternal);

  return true;
}

// --------------------------------------------------

void ESPNowProtocol::setNodeId(uint8_t id)
{
  nodeId = id;
}

// --------------------------------------------------

bool ESPNowProtocol::addPeer(uint8_t id, const uint8_t *mac)
{
  if (peerCount >= ENP_MAX_PEERS) return false;

  peers[peerCount] = {};
  peers[peerCount].id = id;
  memcpy(peers[peerCount].mac, mac, 6);
  peers[peerCount].lastSeen = millis();
  peers[peerCount].active = true;
  peers[peerCount].rssi = 0;

  ensureEspNowPeer(mac);

  peerCount++;

  return true;
}

// --------------------------------------------------

void ESPNowProtocol::enableAutoDiscovery(bool enable)
{
  autoDiscovery = enable;
}

// --------------------------------------------------

void ESPNowProtocol::loop()
{
  // Send the next queued reliable packet when no ACK is pending.
  if (!waitingAck)
  {
    enp_packet_t pkt;

    if (popQueue(pkt))
    {
      lastPacket = pkt;

      if (pkt.dest == 255)
      {
        esp_now_send(broadcastMac, (uint8_t *)&lastPacket, sizeof(lastPacket));
      }
      else
      {
        const uint8_t *mac = findPeerMac(pkt.dest);
        if (mac)
        {
          esp_now_send(mac, (uint8_t *)&lastPacket, sizeof(lastPacket));
        }
      }

      pendingSeq = lastPacket.seq;
      waitingAck = true;
      retryCount = 0;
      ackStartTime = millis();
    }
  }

  // Retry the last reliable packet if the ACK timeout elapsed.
  if (waitingAck)
  {
    if (millis() - ackStartTime > ACK_TIMEOUT)
    {
      if (retryCount < MAX_RETRIES)
      {
        retryCount++;

        if (lastPacket.dest == 255)
        {
          esp_now_send(broadcastMac, (uint8_t *)&lastPacket, sizeof(lastPacket));
        }
        else
        {
          const uint8_t *mac = findPeerMac(lastPacket.dest);
          if (mac)
          {
            esp_now_send(mac, (uint8_t *)&lastPacket, sizeof(lastPacket));
          }
        }

        ackStartTime = millis();
      }
      else
      {
        waitingAck = false;
      }
    }
  }

  // Periodically announce this node so other devices can auto-discover it.
  if (autoDiscovery && millis() - lastHello > HELLO_INTERVAL)
  {
    enp_packet_t pkt = {};

    pkt.type = ENP_MSG_HELLO;
    pkt.src  = nodeId;
    pkt.dest = 255;
    pkt.seq  = seqCounter++;

    esp_now_send(broadcastMac, (uint8_t *)&pkt, sizeof(pkt));

    lastHello = millis();
  }

  // Broadcast a heartbeat to keep peer liveness information fresh.
  if (millis() - lastHeartbeat > HEARTBEAT_INTERVAL)
  {
    enp_packet_t pkt = {};

    pkt.type = ENP_MSG_HEARTBEAT;
    pkt.src  = nodeId;
    pkt.dest = 255;
    pkt.seq  = seqCounter++;

    esp_now_send(broadcastMac, (uint8_t *)&pkt, sizeof(pkt));

    lastHeartbeat = millis();
  }

  // Mark peers as offline if no HELLO/HEARTBEAT was seen recently.
  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].active && (millis() - peers[i].lastSeen > PEER_TIMEOUT))
    {
      peers[i].active = false;
    }
  }
}

// --------------------------------------------------

void ESPNowProtocol::send(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len)
{
  if (len > ENP_MAX_PAYLOAD) return;

  enp_packet_t pkt = {};

  pkt.type = ENP_MSG_DATA;
  pkt.src  = nodeId;
  pkt.dest = dest;
  pkt.id   = id;
  pkt.len  = len;

  memcpy(pkt.payload, data, len);

  pkt.seq = seqCounter++;

  if (dest == 255)
  {
    esp_now_send(broadcastMac, (uint8_t *)&pkt, sizeof(pkt));
  }
  else
  {
    const uint8_t *mac = findPeerMac(dest);
    if (mac)
    {
      esp_now_send(mac, (uint8_t *)&pkt, sizeof(pkt));
    }
  }
}

// --------------------------------------------------

bool ESPNowProtocol::sendReliable(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len)
{
  if (len > ENP_MAX_PAYLOAD) return false;

  enp_packet_t pkt = {};

  pkt.type = ENP_MSG_DATA;
  pkt.src  = nodeId;
  pkt.dest = dest;
  pkt.id   = id;
  pkt.len  = len;

  memcpy(pkt.payload, data, len);

  pkt.seq = seqCounter++;

  pushQueue(pkt);

  return true;
}

// --------------------------------------------------

void ESPNowProtocol::onReceive(enp_receive_cb_t cb)
{
  receiveCallback = cb;
}

// --------------------------------------------------

#if ENP_HAS_RECV_INFO
void ESPNowProtocol::onReceiveInternal(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
  if (!instance) return;
  instance->handleReceive(info->src_addr, data, len, info->rx_ctrl->rssi);
}
#else
void ESPNowProtocol::onReceiveInternal(const uint8_t *mac, const uint8_t *data, int len)
{
  // ESP-IDF 4.x does not report RSSI through the ESP-NOW receive callback.
  if (!instance) return;
  instance->handleReceive(mac, data, len, 0);
}
#endif

// --------------------------------------------------

void ESPNowProtocol::handleReceive(const uint8_t *srcMac, const uint8_t *data, int len, int8_t rssi)
{
  // Ignore truncated packets.
  if (len < (int)sizeof(enp_packet_t)) return;

  enp_packet_t pkt;
  memcpy(&pkt, data, sizeof(pkt));

  // Another device is using this node's own id. ESP-NOW does not deliver a
  // node's own transmissions back to it, so any such frame is a collision.
  if (pkt.src == nodeId)
  {
    uint8_t ownMac[6];
    WiFi.macAddress(ownMac);
    reportCollision(nodeId, ownMac, srcMac);
    return;
  }

  // Look up the sender and check whether its MAC matches the known one.
  int peerIndex = -1;

  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].id == pkt.src)
    {
      peerIndex = i;
      break;
    }
  }

  if (peerIndex >= 0 && memcmp(peers[peerIndex].mac, srcMac, 6) != 0)
  {
    if (peers[peerIndex].active)
    {
      // Two devices are online with the same node id. Keep the MAC already
      // known and flag the collision, but drop the conflicting frame.
      reportCollision(pkt.src, peers[peerIndex].mac, srcMac);
      return;
    }

    // The previous device went offline: accept the new MAC for this id.
    esp_now_del_peer(peers[peerIndex].mac);
    memcpy(peers[peerIndex].mac, srcMac, 6);
    ensureEspNowPeer(srcMac);
  }

  // Only process packets addressed to this node or to the broadcast address.
  if (pkt.dest != nodeId && pkt.dest != 255)
    return;

  // HELLO and HEARTBEAT frames refresh known peers. New peers are only
  // learned from HELLO frames, and only while auto discovery is enabled.
  if (pkt.type == ENP_MSG_HELLO || pkt.type == ENP_MSG_HEARTBEAT)
  {
    if (peerIndex >= 0)
    {
      peers[peerIndex].lastSeen = millis();
      peers[peerIndex].active = true;
      peers[peerIndex].rssi = rssi;
    }
    else if (pkt.type == ENP_MSG_HELLO && autoDiscovery && peerCount < ENP_MAX_PEERS)
    {
      enp_peer_t &peer = peers[peerCount];

      peer = {};
      peer.id = pkt.src;
      memcpy(peer.mac, srcMac, 6);
      peer.lastSeen = millis();
      peer.active = true;
      peer.rssi = rssi;

      ensureEspNowPeer(srcMac);

      peerCount++;
    }
  }

  // Every data packet is acknowledged with the received sequence number.
  if (pkt.type == ENP_MSG_DATA)
  {
    enp_packet_t ack = {};

    ack.type = ENP_MSG_ACK;
    ack.src  = nodeId;
    ack.dest = pkt.src;
    ack.seq  = pkt.seq;

    // The sender may not be a tracked peer (auto discovery disabled), so make
    // sure ESP-NOW accepts a unicast to it before replying.
    ensureEspNowPeer(srcMac);
    esp_now_send(srcMac, (uint8_t *)&ack, sizeof(ack));

    if (peerIndex >= 0)
    {
      peers[peerIndex].rssi = rssi;
    }
  }

  // Clear the retry state when the expected ACK arrives.
  if (pkt.type == ENP_MSG_ACK)
  {
    if (waitingAck && pkt.seq == pendingSeq)
    {
      waitingAck = false;
    }
  }

  // Forward application payloads to the registered user callback.
  if (pkt.type == ENP_MSG_DATA)
  {
    if (receiveCallback)
    {
      receiveCallback(pkt.src, pkt.id, pkt.payload, pkt.len, rssi);
    }
  }
}

// --------------------------------------------------

void ESPNowProtocol::ensureEspNowPeer(const uint8_t *mac)
{
  if (esp_now_is_peer_exist(mac)) return;

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, mac, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  esp_now_add_peer(&peerInfo);
}

// --------------------------------------------------

void ESPNowProtocol::reportCollision(uint8_t id, const uint8_t *knownMac, const uint8_t *otherMac)
{
  bool isNew = false;

  if (id == nodeId)
  {
    isNew = !nodeIdCollision;
    nodeIdCollision = true;
  }
  else
  {
    for (int i = 0; i < peerCount; i++)
    {
      if (peers[i].id == id)
      {
        isNew = !peers[i].collision || memcmp(peers[i].collisionMac, otherMac, 6) != 0;
        peers[i].collision = true;
        memcpy(peers[i].collisionMac, otherMac, 6);
        break;
      }
    }
  }

  if (isNew && collisionCallback)
  {
    collisionCallback(id, knownMac, otherMac);
  }
}

// --------------------------------------------------

bool ESPNowProtocol::hasCollision()
{
  if (nodeIdCollision) return true;

  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].collision) return true;
  }
  return false;
}

// --------------------------------------------------

bool ESPNowProtocol::hasPeerCollision(uint8_t id)
{
  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].id == id)
    {
      return peers[i].collision;
    }
  }
  return false;
}

// --------------------------------------------------

bool ESPNowProtocol::hasNodeIdCollision()
{
  return nodeIdCollision;
}

// --------------------------------------------------

void ESPNowProtocol::clearCollisions()
{
  nodeIdCollision = false;

  for (int i = 0; i < peerCount; i++)
  {
    peers[i].collision = false;
    memset(peers[i].collisionMac, 0, 6);
  }
}

// --------------------------------------------------

void ESPNowProtocol::onCollision(enp_collision_cb_t cb)
{
  collisionCallback = cb;
}
