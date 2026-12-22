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

bool ESPNowProtocol::pushQueue(const enp_large_packet_t &pkt)
{
  if (queueFull) return false;

  queue[queueHead] = pkt;

  queueHead = (queueHead + 1) % QUEUE_SIZE;
  queueFull = (queueHead == queueTail);

  return true;
}

bool ESPNowProtocol::popQueue(enp_large_packet_t &pkt)
{
  if (isQueueEmpty()) return false;

  pkt = queue[queueTail];
  queueFull = false;

  queueTail = (queueTail + 1) % QUEUE_SIZE;

  return true;
}

// --------------------------------------------------

bool ESPNowProtocol::findPeerMacLocked(uint8_t id, uint8_t *mac)
{
  if (id == 255)
  {
    memcpy(mac, broadcastMac, 6);
    return true;
  }

  int index = findPeerIndexLocked(id);
  if (index < 0 || !peers[index].active) return false;

  memcpy(mac, peers[index].mac, 6);
  return true;
}

bool ESPNowProtocol::findPeerMac(uint8_t id, uint8_t *mac)
{
  portENTER_CRITICAL(&stateMux);
  bool found = findPeerMacLocked(id, mac);
  portEXIT_CRITICAL(&stateMux);

  return found;
}

// --------------------------------------------------

int8_t ESPNowProtocol::getPeerRSSI(uint8_t id)
{
  portENTER_CRITICAL(&stateMux);
  int index = findPeerIndexLocked(id);
  int8_t rssi = (index >= 0) ? peers[index].rssi : 0;
  portEXIT_CRITICAL(&stateMux);

  return rssi;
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

  // Start from a random sequence number, so that packets sent right after a
  // reboot are not mistaken for retransmissions of the ones sent before it.
  seqCounter = (uint8_t)esp_random();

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
  unsigned long now = millis();
  uint8_t oldMac[6];
  bool releaseMac = false;
  enp_peer_t previous = {};

  portENTER_CRITICAL(&stateMux);
  int index = findPeerIndexLocked(id);
  enp_peer_t *peer = nullptr;

  if (index >= 0)
  {
    peer = &peers[index];
    memcpy(oldMac, peer->mac, 6);
    releaseMac = true;

    // Adding the same device again must not report its status again.
    if (memcmp(peer->mac, mac, 6) == 0) previous = *peer;
  }
  else
  {
    peer = allocatePeerLocked(oldMac, releaseMac);
  }

  if (peer)
  {
    *peer = {};
    peer->id = id;
    memcpy(peer->mac, mac, 6);
    peer->lastSeen = now;
    peer->active = true;
    peer->heard = previous.heard;
    peer->statusReported = previous.statusReported;
    peer->reportedOnline = previous.reportedOnline;
  }
  portEXIT_CRITICAL(&stateMux);

  if (!peer) return false;

  if (releaseMac) releaseEspNowPeer(oldMac);
  ensureEspNowPeer(mac);

  return true;
}

// --------------------------------------------------

bool ESPNowProtocol::removePeer(uint8_t id)
{
  uint8_t mac[6];

  portENTER_CRITICAL(&stateMux);
  int index = findPeerIndexLocked(id);

  if (index >= 0)
  {
    memcpy(mac, peers[index].mac, 6);

    for (int i = index; i < peerCount - 1; i++)
    {
      peers[i] = peers[i + 1];
    }
    peerCount--;
  }
  portEXIT_CRITICAL(&stateMux);

  if (index < 0) return false;

  releaseEspNowPeer(mac);

  return true;
}

// --------------------------------------------------

uint8_t ESPNowProtocol::getPeerCount()
{
  return peerCount;
}

// --------------------------------------------------

bool ESPNowProtocol::getPeer(uint8_t index, enp_peer_t &peer)
{
  portENTER_CRITICAL(&stateMux);
  bool found = index < peerCount;
  if (found) peer = peers[index];
  portEXIT_CRITICAL(&stateMux);

  return found;
}

// --------------------------------------------------

int ESPNowProtocol::findPeerIndexLocked(uint8_t id)
{
  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].id == id) return i;
  }
  return -1;
}

// --------------------------------------------------

enp_peer_t *ESPNowProtocol::allocatePeerLocked(uint8_t *evictedMac, bool &evicted)
{
  if (peerCount < ENP_MAX_PEERS) return &peers[peerCount++];

  unsigned long now = millis();
  enp_peer_t *oldest = nullptr;

  for (int i = 0; i < peerCount; i++)
  {
    if (peers[i].active || !peers[i].discovered) continue;

    if (!oldest || now - peers[i].lastSeen > now - oldest->lastSeen)
    {
      oldest = &peers[i];
    }
  }

  if (oldest)
  {
    memcpy(evictedMac, oldest->mac, 6);
    evicted = true;
  }

  return oldest;
}

// --------------------------------------------------

void ESPNowProtocol::enableAutoDiscovery(bool enable)
{
  autoDiscovery = enable;
}

// --------------------------------------------------

void ESPNowProtocol::enableLargeMessages(bool enable)
{
  largeMessages = enable;
}

// --------------------------------------------------

void ESPNowProtocol::loop()
{
  // Report the last outcome first, so that the next packet can be sent below.
  notifyDelivery();

  enp_large_packet_t pending;
  bool transmit = false;
  unsigned long now = millis();

  portENTER_CRITICAL(&stateMux);
  if (!waitingAck)
  {
    // Send the next queued reliable packet when no ACK is pending. The ACK can
    // arrive before esp_now_send() returns, so start waiting for it first.
    // An outcome not reported yet still needs lastPacket.
    if (!deliveryDone && popQueue(lastPacket))
    {
      pendingSeq = lastPacket.seq;
      waitingAck = true;
      retryCount = 0;
      transmit = true;
    }
  }
  else if (now - ackStartTime > ACK_TIMEOUT)
  {
    // Retry the last reliable packet if the ACK timeout elapsed.
    if (retryCount < MAX_RETRIES)
    {
      retryCount++;
      transmit = true;
    }
    else
    {
      finishPendingLocked(false);
    }
  }

  if (transmit)
  {
    ackStartTime = now;
    pending = lastPacket;
  }
  portEXIT_CRITICAL(&stateMux);

  if (transmit) transmitPending(pending);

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

  updatePeerStatus();
}

// --------------------------------------------------

void ESPNowProtocol::updatePeerStatus()
{
  // The lock is released for each callback, which can add or remove peers. A
  // peer skipped because positions changed is handled by the next loop().
  for (int i = 0; i < ENP_MAX_PEERS; i++)
  {
    enp_peer_t peer;
    bool changed = false;

    portENTER_CRITICAL(&stateMux);
    if (i < peerCount)
    {
      enp_peer_t &entry = peers[i];

      // Mark the peer as offline if nothing was received from it recently.
      if (entry.active && millis() - entry.lastSeen > PEER_TIMEOUT)
      {
        entry.active = false;
        entry.heard = false;
      }

      // A peer just added with addPeer() has no status to report until it is
      // heard or times out.
      bool statusKnown = entry.heard || !entry.active;

      if (peerStatusCallback && statusKnown &&
          (!entry.statusReported || entry.reportedOnline != entry.active))
      {
        entry.statusReported = true;
        entry.reportedOnline = entry.active;
        peer = entry;
        changed = true;
      }
    }
    portEXIT_CRITICAL(&stateMux);

    if (changed) peerStatusCallback(peer.id, peer.mac, peer.active);
  }
}

// --------------------------------------------------

void ESPNowProtocol::transmitData(const uint8_t *mac, const enp_large_packet_t &pkt)
{
  if (pkt.type == ENP_MSG_DATA_LARGE)
  {
    size_t headerSize = sizeof(pkt) - sizeof(pkt.payload);
    esp_now_send(mac, (const uint8_t *)&pkt, headerSize + pkt.len);
    return;
  }

  enp_packet_t frame = {};

  frame.type = pkt.type;
  frame.src  = pkt.src;
  frame.dest = pkt.dest;
  frame.id   = pkt.id;
  frame.len  = pkt.len;
  frame.seq  = pkt.seq;

  memcpy(frame.payload, pkt.payload, pkt.len);

  esp_now_send(mac, (const uint8_t *)&frame, sizeof(frame));
}

// --------------------------------------------------

void ESPNowProtocol::transmitPending(const enp_large_packet_t &pkt)
{
  uint8_t mac[6];

  if (findPeerMac(pkt.dest, mac))
  {
    transmitData(mac, pkt);
    return;
  }

  // The peer went offline: drop the packet so it does not hold up the queue.
  portENTER_CRITICAL(&stateMux);
  finishPendingLocked(false);
  portEXIT_CRITICAL(&stateMux);
}

// --------------------------------------------------

void ESPNowProtocol::finishPendingLocked(bool delivered)
{
  waitingAck = false;
  deliveryDone = true;
  deliveryResult = delivered;
}

// --------------------------------------------------

void ESPNowProtocol::notifyDelivery()
{
  enp_large_packet_t pkt;

  portENTER_CRITICAL(&stateMux);
  bool done = deliveryDone;
  bool delivered = deliveryResult;
  if (done) pkt = lastPacket;
  deliveryDone = false;
  portEXIT_CRITICAL(&stateMux);

  if (done && deliveryCallback)
  {
    deliveryCallback(pkt.dest, pkt.id, pkt.payload, pkt.len, delivered);
  }
}

// --------------------------------------------------

void ESPNowProtocol::send(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len)
{
  if (len > ENP_MAX_LARGE_PAYLOAD) return;

  enp_large_packet_t pkt = {};

  pkt.type = (len > ENP_MAX_PAYLOAD) ? ENP_MSG_DATA_LARGE : ENP_MSG_DATA;
  pkt.src  = nodeId;
  pkt.dest = dest;
  pkt.id   = id;
  pkt.len  = len;

  memcpy(pkt.payload, data, len);

  uint8_t mac[6];
  if (findPeerMac(dest, mac))
  {
    pkt.seq = seqCounter++;
    transmitData(mac, pkt);
  }
}

// --------------------------------------------------

bool ESPNowProtocol::sendReliable(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len)
{
  if (len > ENP_MAX_LARGE_PAYLOAD) return false;

  enp_large_packet_t pkt = {};

  pkt.type = (len > ENP_MAX_PAYLOAD) ? ENP_MSG_DATA_LARGE : ENP_MSG_DATA;
  pkt.src  = nodeId;
  pkt.dest = dest;
  pkt.id   = id;
  pkt.len  = len;

  memcpy(pkt.payload, data, len);

  // Only a queued packet uses up a sequence number. Otherwise, refused calls
  // could wrap the counter and make a new packet look like a retransmission.
  pkt.seq = seqCounter;

  uint8_t mac[6];

  portENTER_CRITICAL(&stateMux);
  bool queued = findPeerMacLocked(dest, mac) && pushQueue(pkt);
  if (queued) seqCounter++;
  portEXIT_CRITICAL(&stateMux);

  return queued;
}

// --------------------------------------------------

void ESPNowProtocol::onReceive(enp_receive_cb_t cb)
{
  receiveCallback = cb;
}

// --------------------------------------------------

void ESPNowProtocol::onDelivery(enp_delivery_cb_t cb)
{
  deliveryCallback = cb;
}

// --------------------------------------------------

void ESPNowProtocol::onPeerStatus(enp_peer_status_cb_t cb)
{
  peerStatusCallback = cb;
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

bool ESPNowProtocol::parseFrame(const uint8_t *data, int len, enp_frame_t &frame)
{
  // Ignore truncated packets. A large message is always longer than this.
  if (len < (int)sizeof(enp_packet_t)) return false;

  // Ignore frames that do not come from this protocol or are malformed. The
  // length is used by applications to copy the payload, so never trust it.
  if (data[0] == ENP_MSG_DATA_LARGE)
  {
    const enp_large_packet_t *pkt = (const enp_large_packet_t *)data;
    int headerSize = sizeof(*pkt) - sizeof(pkt->payload);

    if (pkt->len <= ENP_MAX_PAYLOAD || pkt->len > ENP_MAX_LARGE_PAYLOAD) return false;
    if (len != headerSize + pkt->len) return false;

    frame = {pkt->type, pkt->src, pkt->dest, pkt->id, pkt->len, pkt->seq, pkt->payload};
    return true;
  }

  const enp_packet_t *pkt = (const enp_packet_t *)data;

  if (pkt->type < ENP_MSG_DATA || pkt->type > ENP_MSG_HEARTBEAT) return false;
  if (pkt->len > ENP_MAX_PAYLOAD) return false;

  frame = {pkt->type, pkt->src, pkt->dest, pkt->id, pkt->len, pkt->seq, pkt->payload};
  return true;
}

// --------------------------------------------------

void ESPNowProtocol::handleReceive(const uint8_t *srcMac, const uint8_t *data, int len, int8_t rssi)
{
  enp_frame_t pkt;
  if (!parseFrame(data, len, pkt)) return;

  // Without an ACK, the sender knows that a large message was not accepted.
  if (pkt.type == ENP_MSG_DATA_LARGE && !largeMessages) return;

  // Another device is using this node's own id. ESP-NOW does not deliver a
  // node's own transmissions back to it, so any such frame is a collision.
  if (pkt.src == nodeId)
  {
    reportOwnCollision(srcMac);
    return;
  }

  // Only process packets addressed to this node or to the broadcast address.
  bool forThisNode = (pkt.dest == nodeId || pkt.dest == 255);

  unsigned long now = millis();
  bool conflict = false;
  bool notifyConflict = false;
  bool registerMac = false;
  bool releaseMac = false;
  uint8_t knownMac[6];

  portENTER_CRITICAL(&stateMux);

  int peerIndex = findPeerIndexLocked(pkt.src);

  // Check whether the sender's MAC matches the known one.
  if (peerIndex >= 0 && memcmp(peers[peerIndex].mac, srcMac, 6) != 0)
  {
    enp_peer_t &peer = peers[peerIndex];

    memcpy(knownMac, peer.mac, 6);

    if (peer.active)
    {
      // Two devices are online with the same node id. Keep the MAC already
      // known and flag the collision, but drop the conflicting frame.
      conflict = true;
      notifyConflict = !peer.collision || memcmp(peer.collisionMac, srcMac, 6) != 0;
      peer.collision = true;
      memcpy(peer.collisionMac, srcMac, 6);
    }
    else
    {
      // The previous device went offline: accept the new MAC for this id.
      memcpy(peer.mac, srcMac, 6);
      releaseMac = true;
      registerMac = true;
    }
  }

  if (!conflict && forThisNode)
  {
    if (peerIndex >= 0)
    {
      // Any frame proves that a known peer is alive.
      peers[peerIndex].lastSeen = now;
      peers[peerIndex].active = true;
      peers[peerIndex].heard = true;
      peers[peerIndex].rssi = rssi;
    }
    else if (pkt.type == ENP_MSG_HELLO && autoDiscovery)
    {
      // New peers are only learned from HELLO frames, and only while auto
      // discovery is enabled.
      enp_peer_t *peer = allocatePeerLocked(knownMac, releaseMac);

      if (peer)
      {
        *peer = {};
        peer->id = pkt.src;
        memcpy(peer->mac, srcMac, 6);
        peer->lastSeen = now;
        peer->active = true;
        peer->heard = true;
        peer->rssi = rssi;
        peer->discovered = true;

        registerMac = true;
      }
    }

    // Clear the retry state when the expected ACK arrives. For a broadcast,
    // the first ACK from any node is enough.
    if (pkt.type == ENP_MSG_ACK && waitingAck && pkt.seq == pendingSeq &&
        (lastPacket.dest == pkt.src || lastPacket.dest == 255))
    {
      finishPendingLocked(true);
    }
  }

  portEXIT_CRITICAL(&stateMux);

  if (releaseMac) releaseEspNowPeer(knownMac);
  if (registerMac) ensureEspNowPeer(srcMac);

  if (conflict)
  {
    if (notifyConflict && collisionCallback)
    {
      collisionCallback(pkt.src, knownMac, srcMac);
    }
    return;
  }

  bool isData = (pkt.type == ENP_MSG_DATA || pkt.type == ENP_MSG_DATA_LARGE);
  if (!forThisNode || !isData) return;

  // Every data packet is acknowledged with the received sequence number, even
  // a repeated one, because a repetition means the previous ACK was lost.
  enp_packet_t ack = {};

  ack.type = ENP_MSG_ACK;
  ack.src  = nodeId;
  ack.dest = pkt.src;
  ack.seq  = pkt.seq;

  // The sender may not be a tracked peer (auto discovery disabled), so make
  // sure ESP-NOW accepts a unicast to it before replying.
  ensureEspNowPeer(srcMac);
  esp_now_send(srcMac, (uint8_t *)&ack, sizeof(ack));

  if (isDuplicate(srcMac, pkt)) return;

  // Forward application payloads to the registered user callback.
  if (receiveCallback)
  {
    receiveCallback(pkt.src, pkt.id, pkt.payload, pkt.len, rssi);
  }
}

// --------------------------------------------------

bool ESPNowProtocol::isDuplicate(const uint8_t *srcMac, const enp_frame_t &pkt)
{
  unsigned long now = millis();

  // FNV-1a hash of the payload.
  uint32_t payloadHash = 2166136261u;
  for (int i = 0; i < pkt.len; i++)
  {
    payloadHash = (payloadHash ^ pkt.payload[i]) * 16777619u;
  }

  // A retransmission is identical to the original frame. Comparing all of it,
  // not just the sequence number, keeps new packets safe when the 8-bit
  // sequence number wraps around.
  for (int i = 0; i < HISTORY_SIZE; i++)
  {
    enp_history_t &entry = history[i];

    if (entry.used && now - entry.time <= HISTORY_TIMEOUT &&
        memcmp(entry.mac, srcMac, 6) == 0 &&
        entry.type == pkt.type && entry.src == pkt.src &&
        entry.dest == pkt.dest && entry.id == pkt.id &&
        entry.len == pkt.len && entry.seq == pkt.seq &&
        entry.payloadHash == payloadHash)
    {
      entry.time = now;
      return true;
    }
  }

  enp_history_t &entry = history[historyNext];

  memcpy(entry.mac, srcMac, 6);
  entry.time = now;
  entry.used = true;
  entry.type = pkt.type;
  entry.src = pkt.src;
  entry.dest = pkt.dest;
  entry.id = pkt.id;
  entry.len = pkt.len;
  entry.seq = pkt.seq;
  entry.payloadHash = payloadHash;

  historyNext = (historyNext + 1) % HISTORY_SIZE;

  return false;
}

// --------------------------------------------------

void ESPNowProtocol::releaseEspNowPeer(const uint8_t *mac)
{
  bool inUse = false;

  portENTER_CRITICAL(&stateMux);
  for (int i = 0; i < peerCount; i++)
  {
    inUse = inUse || memcmp(peers[i].mac, mac, 6) == 0;
  }
  portEXIT_CRITICAL(&stateMux);

  if (!inUse) esp_now_del_peer(mac);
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

void ESPNowProtocol::reportOwnCollision(const uint8_t *otherMac)
{
  portENTER_CRITICAL(&stateMux);
  bool isNew = !nodeIdCollision;
  nodeIdCollision = true;
  portEXIT_CRITICAL(&stateMux);

  if (isNew && collisionCallback)
  {
    uint8_t ownMac[6];
    WiFi.macAddress(ownMac);
    collisionCallback(nodeId, ownMac, otherMac);
  }
}

// --------------------------------------------------

bool ESPNowProtocol::hasCollision()
{
  portENTER_CRITICAL(&stateMux);
  bool collision = nodeIdCollision;

  for (int i = 0; i < peerCount; i++)
  {
    collision = collision || peers[i].collision;
  }
  portEXIT_CRITICAL(&stateMux);

  return collision;
}

// --------------------------------------------------

bool ESPNowProtocol::hasPeerCollision(uint8_t id)
{
  portENTER_CRITICAL(&stateMux);
  int index = findPeerIndexLocked(id);
  bool collision = (index >= 0) && peers[index].collision;
  portEXIT_CRITICAL(&stateMux);

  return collision;
}

// --------------------------------------------------

bool ESPNowProtocol::hasNodeIdCollision()
{
  return nodeIdCollision;
}

// --------------------------------------------------

void ESPNowProtocol::clearCollisions()
{
  portENTER_CRITICAL(&stateMux);
  nodeIdCollision = false;

  for (int i = 0; i < peerCount; i++)
  {
    peers[i].collision = false;
    memset(peers[i].collisionMac, 0, 6);
  }
  portEXIT_CRITICAL(&stateMux);
}

// --------------------------------------------------

void ESPNowProtocol::onCollision(enp_collision_cb_t cb)
{
  collisionCallback = cb;
}
