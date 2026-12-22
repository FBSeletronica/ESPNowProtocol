/*
 * Tests for ESPNowProtocol that run on a PC, with ESP-NOW and the clock
 * replaced by the mocks in this folder. Run them with ./run.sh
 */

#include <array>
#include <cstdio>
#include <functional>
#include <set>
#include <vector>

#include "ESPNowProtocol.h"

// --------------------------------------------------
// Simulated radio and clock
// --------------------------------------------------

typedef std::array<uint8_t, 6> Mac;

struct SentFrame {
  Mac mac;
  enp_packet_t packet;
};

int criticalDepth = 0;
MockWiFi WiFi;

static unsigned long now;
static std::vector<SentFrame> sent;
static std::set<Mac> espNowPeers;
static esp_now_recv_cb_t receiveCb;
static std::function<void(const enp_packet_t &)> onTransmit;

static Mac toMac(const uint8_t *mac)
{
  Mac result;
  memcpy(result.data(), mac, 6);
  return result;
}

static void checkNotCritical() { if (criticalDepth != 0) abort(); }

unsigned long millis() { return now; }
uint32_t esp_random() { return 250; }

esp_err_t esp_now_init() { return ESP_OK; }
esp_err_t esp_now_register_recv_cb(esp_now_recv_cb_t cb) { receiveCb = cb; return ESP_OK; }

esp_err_t esp_now_add_peer(const esp_now_peer_info_t *peer)
{
  checkNotCritical();
  if (espNowPeers.size() >= 20) return ESP_FAIL;
  espNowPeers.insert(toMac(peer->peer_addr));
  return ESP_OK;
}

esp_err_t esp_now_del_peer(const uint8_t *mac)
{
  checkNotCritical();
  return espNowPeers.erase(toMac(mac)) ? ESP_OK : ESP_FAIL;
}

bool esp_now_is_peer_exist(const uint8_t *mac) { return espNowPeers.count(toMac(mac)) > 0; }

esp_err_t esp_now_send(const uint8_t *mac, const uint8_t *data, int len)
{
  checkNotCritical();
  if (!esp_now_is_peer_exist(mac) || len != (int)sizeof(enp_packet_t)) return ESP_FAIL;

  SentFrame frame;
  frame.mac = toMac(mac);
  memcpy(&frame.packet, data, sizeof(frame.packet));
  sent.push_back(frame);

  if (onTransmit) onTransmit(frame.packet);
  return ESP_OK;
}

// --------------------------------------------------
// Test helpers
// --------------------------------------------------

static const uint8_t SELF = 1;
static const uint8_t PEER = 2;
static const uint8_t BROADCAST = 255;
static const uint8_t DATA[4] = {1, 2, 3, 4};

static int failures = 0;
static int received;
static int collisions;

#define CHECK(condition)                                               \
  do {                                                                 \
    if (!(condition)) {                                                \
      printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);  \
      failures++;                                                      \
    }                                                                  \
  } while (0)

static void onData(uint8_t, uint8_t, const uint8_t *, uint8_t, int8_t)
{
  checkNotCritical();
  received++;
}

struct Delivery {
  uint8_t dest;
  uint8_t id;
  std::vector<uint8_t> data;
  bool delivered;
};

static std::vector<Delivery> deliveries;
static std::function<void(const Delivery &)> afterDelivery;

static void onDelivery(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len, bool delivered)
{
  checkNotCritical();
  deliveries.push_back(Delivery{dest, id, std::vector<uint8_t>(data, data + len), delivered});
  if (afterDelivery) afterDelivery(Delivery(deliveries.back()));
}

struct Status {
  uint8_t id;
  Mac mac;
  bool online;
};

static std::vector<Status> statuses;
static std::function<void(const Status &)> afterStatus;

static void onPeerStatus(uint8_t id, const uint8_t *mac, bool online)
{
  checkNotCritical();
  statuses.push_back(Status{id, toMac(mac), online});
  if (afterStatus) afterStatus(Status(statuses.back()));
}

static void onCollision(uint8_t, const uint8_t *, const uint8_t *)
{
  checkNotCritical();
  collisions++;
}

// Every simulated node has a MAC address derived from its node id.
static Mac macOf(uint8_t id) { return Mac{id, 1, 1, 1, 1, 1}; }

static void receiveFrom(const Mac &mac, uint8_t type, uint8_t src, uint8_t dest, uint8_t seq,
                        uint8_t len = sizeof(DATA))
{
  enp_packet_t packet = {};
  packet.type = type;
  packet.src = src;
  packet.dest = dest;
  packet.seq = seq;
  packet.len = len;

  Mac source = mac;
#if ENP_HAS_RECV_INFO
  wifi_pkt_rx_ctrl_t control = {-40};
  esp_now_recv_info_t info = {source.data(), nullptr, &control};
  receiveCb(&info, (const uint8_t *)&packet, sizeof(packet));
#else
  receiveCb(source.data(), (const uint8_t *)&packet, sizeof(packet));
#endif
}

static void receive(uint8_t type, uint8_t src, uint8_t dest, uint8_t seq, uint8_t len = sizeof(DATA))
{
  receiveFrom(macOf(src), type, src, dest, seq, len);
}

static std::vector<enp_packet_t> sentOfType(uint8_t type)
{
  std::vector<enp_packet_t> result;
  for (const SentFrame &frame : sent)
  {
    if (frame.packet.type == type) result.push_back(frame.packet);
  }
  return result;
}

static size_t dataSent() { return sentOfType(ENP_MSG_DATA).size(); }

static void ackEverything()
{
  onTransmit = [](const enp_packet_t &packet) {
    if (packet.type == ENP_MSG_DATA) receive(ENP_MSG_ACK, packet.dest, SELF, packet.seq);
  };
}

// Runs loop() once per millisecond.
static void runFor(ESPNowProtocol &protocol, unsigned long ms)
{
  for (unsigned long i = 0; i < ms; i++)
  {
    now++;
    protocol.loop();
  }
}

static bool findPeer(ESPNowProtocol &protocol, uint8_t id, enp_peer_t &peer)
{
  for (int i = 0; protocol.getPeer(i, peer); i++)
  {
    if (peer.id == id) return true;
  }
  return false;
}

static bool knows(ESPNowProtocol &protocol, uint8_t id)
{
  enp_peer_t peer;
  return findPeer(protocol, id, peer);
}

static bool isOnline(ESPNowProtocol &protocol, uint8_t id)
{
  enp_peer_t peer;
  return findPeer(protocol, id, peer) && peer.active;
}

// Node SELF with PEER already registered.
static void start(ESPNowProtocol &protocol)
{
  now = 100000;
  sent.clear();
  espNowPeers.clear();
  onTransmit = nullptr;
  received = 0;
  collisions = 0;
  deliveries.clear();
  afterDelivery = nullptr;
  statuses.clear();
  afterStatus = nullptr;

  protocol.begin();
  protocol.setNodeId(SELF);
  protocol.onReceive(onData);
  protocol.onCollision(onCollision);
  protocol.onDelivery(onDelivery);
  protocol.onPeerStatus(onPeerStatus);
  protocol.addPeer(PEER, macOf(PEER).data());
}

// --------------------------------------------------
// Receiving
// --------------------------------------------------

static void testRetransmissionIsDeliveredOnce()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_DATA, PEER, SELF, 7);
  receive(ENP_MSG_DATA, PEER, SELF, 7);
  CHECK(received == 1);
  CHECK(sentOfType(ENP_MSG_ACK).size() == 2);

  receive(ENP_MSG_DATA, PEER, SELF, 8);
  receive(ENP_MSG_DATA, 3, SELF, 8);
  CHECK(received == 3);
}

static void testSequenceWrapLosesNothing()
{
  ESPNowProtocol protocol;
  start(protocol);

  for (int i = 0; i < 600; i++) receive(ENP_MSG_DATA, PEER, SELF, (uint8_t)i);
  CHECK(received == 600);
}

static void testMalformedFramesAreIgnored()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_DATA, PEER, SELF, 1, ENP_MAX_PAYLOAD + 1);
  receive(ENP_MSG_DATA, PEER, SELF, 2, 255);
  receive(0, PEER, SELF, 3);
  receive(9, PEER, SELF, 4);
  CHECK(received == 0);
  CHECK(sent.empty());

  receive(ENP_MSG_DATA, PEER, SELF, 5, ENP_MAX_PAYLOAD);
  CHECK(received == 1);
}

static void testFramesForOtherNodesAreIgnored()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_DATA, PEER, 77, 1);
  CHECK(received == 0);
  CHECK(sent.empty());
}

// --------------------------------------------------
// Reliable delivery
// --------------------------------------------------

static void testFastAckIsNotMissed()
{
  ESPNowProtocol protocol;
  start(protocol);
  ackEverything();

  CHECK(protocol.sendReliable(PEER, 1, DATA, sizeof(DATA)));
  runFor(protocol, 1000);
  CHECK(dataSent() == 1);
}

static void testRetriesThenGivesUp()
{
  ESPNowProtocol protocol;
  start(protocol);

  CHECK(protocol.sendReliable(PEER, 1, DATA, sizeof(DATA)));
  runFor(protocol, 1000);
  CHECK(dataSent() == 4);
}

static void testAckFromAnotherNodeIsIgnored()
{
  ESPNowProtocol protocol;
  start(protocol);

  protocol.sendReliable(PEER, 1, DATA, sizeof(DATA));
  runFor(protocol, 1);
  uint8_t seq = sentOfType(ENP_MSG_DATA).at(0).seq;

  receive(ENP_MSG_ACK, 9, SELF, seq);
  runFor(protocol, 150);
  CHECK(dataSent() == 2);

  receive(ENP_MSG_ACK, PEER, SELF, seq);
  runFor(protocol, 500);
  CHECK(dataSent() == 2);
}

static void testBroadcastAcceptsAckFromAnyNode()
{
  ESPNowProtocol protocol;
  start(protocol);

  CHECK(protocol.sendReliable(BROADCAST, 1, DATA, sizeof(DATA)));
  runFor(protocol, 1);
  receive(ENP_MSG_ACK, 9, SELF, sentOfType(ENP_MSG_DATA).at(0).seq);
  runFor(protocol, 500);
  CHECK(dataSent() == 1);
}

static void testFullQueueRefusesPackets()
{
  ESPNowProtocol protocol;
  start(protocol);
  ackEverything();

  int accepted = 0;
  for (int i = 0; i < 20; i++) accepted += protocol.sendReliable(PEER, i, DATA, sizeof(DATA));
  CHECK(accepted == 5);

  runFor(protocol, 10);
  std::vector<enp_packet_t> packets = sentOfType(ENP_MSG_DATA);
  CHECK(packets.size() == 5);
  for (size_t i = 0; i < packets.size(); i++) CHECK(packets[i].id == i);

  CHECK(protocol.sendReliable(PEER, 1, DATA, sizeof(DATA)));
}

static void testRefusedPacketsDoNotUseSequenceNumbers()
{
  ESPNowProtocol protocol;
  start(protocol);
  ackEverything();

  protocol.send(PEER, 1, DATA, sizeof(DATA));
  for (int i = 0; i < 100; i++) protocol.send(77, 1, DATA, sizeof(DATA));
  for (int i = 0; i < 100; i++) protocol.sendReliable(77, 1, DATA, sizeof(DATA));
  for (int i = 0; i < 100; i++) protocol.sendReliable(PEER, 1, DATA, sizeof(DATA));
  runFor(protocol, 10);

  std::vector<enp_packet_t> packets = sentOfType(ENP_MSG_DATA);
  CHECK(packets.size() == 6);
  for (size_t i = 1; i < packets.size(); i++)
  {
    // The heartbeat sent by loop() also takes one number.
    uint8_t step = packets[i].seq - packets[i - 1].seq;
    CHECK(step == 1 || step == 2);
  }
}

static void testUnreachableDestinationIsRefused()
{
  ESPNowProtocol protocol;
  start(protocol);

  CHECK(!protocol.sendReliable(77, 1, DATA, sizeof(DATA)));

  runFor(protocol, 6000);
  CHECK(!isOnline(protocol, PEER));
  CHECK(!protocol.sendReliable(PEER, 1, DATA, sizeof(DATA)));

  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
  CHECK(protocol.sendReliable(PEER, 1, DATA, sizeof(DATA)));
}

static void testRemovedPeerDoesNotHoldUpTheQueue()
{
  ESPNowProtocol protocol;
  start(protocol);

  protocol.sendReliable(PEER, 1, DATA, sizeof(DATA));
  protocol.sendReliable(BROADCAST, 2, DATA, sizeof(DATA));
  protocol.removePeer(PEER);
  runFor(protocol, 5);

  std::vector<enp_packet_t> packets = sentOfType(ENP_MSG_DATA);
  CHECK(packets.size() == 1);
  CHECK(!packets.empty() && packets[0].id == 2);
}

static void testOversizedPayloadIsRefused()
{
  ESPNowProtocol protocol;
  start(protocol);

  uint8_t big[ENP_MAX_PAYLOAD + 1] = {};
  CHECK(!protocol.sendReliable(PEER, 1, big, sizeof(big)));
  protocol.send(PEER, 1, big, sizeof(big));
  CHECK(sent.empty());
}

// --------------------------------------------------
// Delivery callback
// --------------------------------------------------

static void testDeliveredPacketsAreReportedInOrder()
{
  ESPNowProtocol protocol;
  start(protocol);
  ackEverything();

  for (int i = 0; i < 5; i++) protocol.sendReliable(PEER, i, DATA, i);
  CHECK(deliveries.empty());
  runFor(protocol, 10);

  CHECK(deliveries.size() == 5);
  for (size_t i = 0; i < deliveries.size(); i++)
  {
    CHECK(deliveries[i].delivered);
    CHECK(deliveries[i].dest == PEER);
    CHECK(deliveries[i].id == i);
    CHECK(deliveries[i].data == std::vector<uint8_t>(DATA, DATA + i));
  }
}

static void testAckIsOnlyReportedByLoop()
{
  ESPNowProtocol protocol;
  start(protocol);

  protocol.sendReliable(PEER, 1, DATA, sizeof(DATA));
  runFor(protocol, 1);
  uint8_t seq = sentOfType(ENP_MSG_DATA).at(0).seq;

  // The ACK comes in the Wi-Fi task, where the callback must not run.
  receive(ENP_MSG_ACK, PEER, SELF, seq);
  receive(ENP_MSG_ACK, PEER, SELF, seq);
  CHECK(deliveries.empty());

  runFor(protocol, 1000);
  CHECK(deliveries.size() == 1);
  CHECK(!deliveries.empty() && deliveries[0].delivered);
}

static void testUnansweredPacketIsReportedAsFailedOnce()
{
  ESPNowProtocol protocol;
  start(protocol);

  protocol.sendReliable(PEER, 7, DATA, sizeof(DATA));
  runFor(protocol, 350);
  CHECK(dataSent() == 4);
  CHECK(deliveries.empty());

  runFor(protocol, 150);
  CHECK(deliveries.size() == 1);
  CHECK(!deliveries.empty() && !deliveries[0].delivered && deliveries[0].id == 7);

  // An ACK that comes too late changes nothing.
  receive(ENP_MSG_ACK, PEER, SELF, sentOfType(ENP_MSG_DATA).at(0).seq);
  runFor(protocol, 500);
  CHECK(deliveries.size() == 1);
}

static void testRemovedPeerIsReportedAsFailed()
{
  ESPNowProtocol protocol;
  start(protocol);

  protocol.sendReliable(PEER, 1, DATA, sizeof(DATA));
  protocol.sendReliable(PEER, 2, DATA, sizeof(DATA));
  protocol.removePeer(PEER);
  runFor(protocol, 10);

  CHECK(dataSent() == 0);
  CHECK(deliveries.size() == 2);
  for (size_t i = 0; i < deliveries.size(); i++) CHECK(!deliveries[i].delivered);
}

static void testRefusedAndUnreliablePacketsAreNotReported()
{
  ESPNowProtocol protocol;
  start(protocol);
  ackEverything();

  protocol.send(PEER, 1, DATA, sizeof(DATA));
  CHECK(!protocol.sendReliable(77, 1, DATA, sizeof(DATA)));
  runFor(protocol, 1000);
  CHECK(deliveries.empty());
}

static void testFailedPacketCanBeSentAgainFromTheCallback()
{
  ESPNowProtocol protocol;
  start(protocol);

  afterDelivery = [&](const Delivery &delivery) {
    if (delivery.delivered) return;
    ackEverything();
    CHECK(protocol.sendReliable(delivery.dest, delivery.id, delivery.data.data(), delivery.data.size()));
  };

  protocol.sendReliable(PEER, 3, DATA, sizeof(DATA));
  runFor(protocol, 1000);

  CHECK(deliveries.size() == 2);
  if (deliveries.size() != 2) return;
  CHECK(!deliveries[0].delivered);
  CHECK(deliveries[1].delivered);
  CHECK(deliveries[1].id == 3);
  CHECK(deliveries[1].data == deliveries[0].data);
}

static void testDeliveryCallbackIsOptional()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.onDelivery(nullptr);
  ackEverything();

  for (int i = 0; i < 5; i++) protocol.sendReliable(PEER, i, DATA, sizeof(DATA));
  runFor(protocol, 10);
  CHECK(dataSent() == 5);
}

// --------------------------------------------------
// Peers and discovery
// --------------------------------------------------

static void testAnyFrameKeepsPeerOnline()
{
  ESPNowProtocol protocol;
  start(protocol);

  for (int i = 0; i < 60; i++)
  {
    runFor(protocol, 100);
    receive(ENP_MSG_DATA, PEER, SELF, i);
  }
  CHECK(isOnline(protocol, PEER));

  runFor(protocol, 5100);
  CHECK(!isOnline(protocol, PEER));
}

static void testAutoDiscoverySwitch()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_HEARTBEAT, 5, BROADCAST, 1);
  receive(ENP_MSG_HELLO, 5, BROADCAST, 2);
  runFor(protocol, 4000);
  CHECK(!knows(protocol, 5));
  CHECK(sentOfType(ENP_MSG_HELLO).empty());

  protocol.enableAutoDiscovery(true);
  receive(ENP_MSG_HEARTBEAT, 5, BROADCAST, 3);
  CHECK(!knows(protocol, 5));
  receive(ENP_MSG_HELLO, 5, BROADCAST, 4);
  CHECK(knows(protocol, 5));
  CHECK(protocol.sendReliable(5, 1, DATA, sizeof(DATA)));

  runFor(protocol, 4000);
  CHECK(!sentOfType(ENP_MSG_HELLO).empty());
}

static void testRssiAndLinkQuality()
{
  ESPNowProtocol protocol;
  start(protocol);

  CHECK(protocol.getLinkQuality(PEER) == 0);
  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
#if ENP_HAS_RECV_INFO
  CHECK(protocol.getPeerRSSI(PEER) == -40);
  CHECK(protocol.getLinkQuality(PEER) == 100);
#else
  CHECK(protocol.getPeerRSSI(PEER) == 0);
  CHECK(protocol.getLinkQuality(PEER) == 0);
#endif
}

static void testRepeatedAddPeerUpdatesMac()
{
  ESPNowProtocol protocol;
  start(protocol);

  CHECK(protocol.addPeer(PEER, macOf(9).data()));
  CHECK(protocol.getPeerCount() == 1);

  enp_peer_t peer;
  CHECK(protocol.getPeer(0, peer) && toMac(peer.mac) == macOf(9));
  CHECK(espNowPeers.count(macOf(9)) == 1);
  CHECK(espNowPeers.count(macOf(PEER)) == 0);
}

static void testRemovePeer()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.addPeer(3, macOf(3).data());

  CHECK(protocol.removePeer(PEER));
  CHECK(!protocol.removePeer(PEER));
  CHECK(protocol.getPeerCount() == 1);
  CHECK(knows(protocol, 3));
  CHECK(espNowPeers.count(macOf(PEER)) == 0);
  CHECK(espNowPeers.count(macOf(3)) == 1);
}

static void testFullTableReplacesOldestOfflineDiscoveredPeer()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.enableAutoDiscovery(true);

  for (int id = 100; id < 109; id++)
  {
    runFor(protocol, 10);
    receive(ENP_MSG_HELLO, id, BROADCAST, 1);
  }
  CHECK(protocol.getPeerCount() == ENP_MAX_PEERS);

  // Everyone is online, so there is no place for another node.
  receive(ENP_MSG_HELLO, 50, BROADCAST, 1);
  CHECK(!knows(protocol, 50));

  runFor(protocol, 6000);
  receive(ENP_MSG_HEARTBEAT, 100, BROADCAST, 2);
  receive(ENP_MSG_HELLO, 50, BROADCAST, 2);
  CHECK(knows(protocol, 50));
  CHECK(!knows(protocol, 101));
  CHECK(knows(protocol, 100));
  CHECK(knows(protocol, PEER));
  CHECK(protocol.getPeerCount() == ENP_MAX_PEERS);

  // ESP-NOW knows the same peers, plus the broadcast address.
  CHECK(espNowPeers.size() == ENP_MAX_PEERS + 1);
}

static void testManualPeersAreNeverReplaced()
{
  ESPNowProtocol protocol;
  start(protocol);

  for (int id = 100; id < 109; id++) CHECK(protocol.addPeer(id, macOf(id).data()));
  runFor(protocol, 6000);
  CHECK(!protocol.addPeer(50, macOf(50).data()));
  CHECK(knows(protocol, PEER));
}

// --------------------------------------------------
// Peer status callback
// --------------------------------------------------

static bool lastStatusIs(size_t count, uint8_t id, bool online)
{
  return statuses.size() == count && statuses.back().id == id &&
         statuses.back().mac == macOf(id) && statuses.back().online == online;
}

static void testStatusChangesAreReportedOnce()
{
  ESPNowProtocol protocol;
  start(protocol);

  // addPeer() alone does not prove that the peer is there.
  runFor(protocol, 1000);
  CHECK(statuses.empty());

  // Reported by loop(), not by the receive callback.
  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
  CHECK(statuses.empty());
  runFor(protocol, 10);
  CHECK(lastStatusIs(1, PEER, true));

  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 2);
  runFor(protocol, 4900);
  CHECK(statuses.size() == 1);

  runFor(protocol, 6000);
  CHECK(lastStatusIs(2, PEER, false));

  receive(ENP_MSG_DATA, PEER, SELF, 3);
  runFor(protocol, 10);
  CHECK(lastStatusIs(3, PEER, true));
}

static void testPeerThatNeverAnswersIsReportedOffline()
{
  ESPNowProtocol protocol;
  start(protocol);

  runFor(protocol, 12000);
  CHECK(lastStatusIs(1, PEER, false));
}

static void testDiscoveredPeerIsReportedOnline()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.enableAutoDiscovery(true);

  receive(ENP_MSG_HELLO, 5, BROADCAST, 1);
  runFor(protocol, 10);
  CHECK(lastStatusIs(1, 5, true));
}

static void testAddingTheSamePeerAgainReportsNothing()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
  runFor(protocol, 10);
  protocol.addPeer(PEER, macOf(PEER).data());
  runFor(protocol, 10);
  CHECK(lastStatusIs(1, PEER, true));

  // An offline peer is only online again when it is heard.
  runFor(protocol, 6000);
  CHECK(lastStatusIs(2, PEER, false));
  protocol.addPeer(PEER, macOf(PEER).data());
  runFor(protocol, 6000);
  CHECK(statuses.size() == 2);
  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 2);
  runFor(protocol, 10);
  CHECK(lastStatusIs(3, PEER, true));

  // Another device took over the id.
  protocol.addPeer(PEER, macOf(9).data());
  runFor(protocol, 10);
  CHECK(statuses.size() == 3);
  receiveFrom(macOf(9), ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
  runFor(protocol, 10);
  CHECK(statuses.size() == 4 && statuses.back().online && statuses.back().mac == macOf(9));
}

static void testRemovedPeerHasNoStatus()
{
  ESPNowProtocol protocol;
  start(protocol);

  receive(ENP_MSG_HEARTBEAT, PEER, BROADCAST, 1);
  runFor(protocol, 10);
  protocol.removePeer(PEER);
  runFor(protocol, 6000);
  CHECK(statuses.size() == 1);
}

static void testLateStatusCallbackGetsCurrentStatus()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.onPeerStatus(nullptr);
  protocol.addPeer(3, macOf(3).data());

  runFor(protocol, 6000);
  receive(ENP_MSG_HEARTBEAT, 3, BROADCAST, 1);
  runFor(protocol, 10);

  protocol.onPeerStatus(onPeerStatus);
  runFor(protocol, 10);
  CHECK(statuses.size() == 2);
  CHECK(statuses[0].id == PEER && !statuses[0].online);
  CHECK(statuses[1].id == 3 && statuses[1].online);
}

static void testStatusCallbackCanChangePeersAndSend()
{
  ESPNowProtocol protocol;
  start(protocol);
  protocol.addPeer(3, macOf(3).data());
  protocol.addPeer(4, macOf(4).data());

  bool queued = false;
  afterStatus = [&](const Status &status) {
    if (status.online) queued = protocol.sendReliable(status.id, 1, DATA, sizeof(DATA));
    else protocol.removePeer(status.id);
  };

  receive(ENP_MSG_HEARTBEAT, 4, BROADCAST, 1);
  runFor(protocol, 10);
  CHECK(lastStatusIs(1, 4, true));
  CHECK(queued);

  // Every peer is reported, although each report removes one from the table.
  runFor(protocol, 6000);
  CHECK(statuses.size() == 4);
  CHECK(protocol.getPeerCount() == 0);
}

// --------------------------------------------------
// Node id collisions
// --------------------------------------------------

static void testOwnIdCollision()
{
  ESPNowProtocol protocol;
  start(protocol);

  receiveFrom(macOf(9), ENP_MSG_HEARTBEAT, SELF, BROADCAST, 1);
  receiveFrom(macOf(9), ENP_MSG_HEARTBEAT, SELF, BROADCAST, 2);
  CHECK(collisions == 1);
  CHECK(protocol.hasCollision());
  CHECK(protocol.hasNodeIdCollision());

  protocol.clearCollisions();
  CHECK(!protocol.hasCollision());
}

static void testPeerIdCollision()
{
  ESPNowProtocol protocol;
  start(protocol);

  receiveFrom(macOf(9), ENP_MSG_DATA, PEER, SELF, 1);
  receiveFrom(macOf(9), ENP_MSG_DATA, PEER, SELF, 2);
  CHECK(collisions == 1);
  CHECK(received == 0);
  CHECK(protocol.hasPeerCollision(PEER));
  CHECK(!protocol.hasNodeIdCollision());

  // Once the known device is offline, the id moves to the new one.
  runFor(protocol, 6000);
  receiveFrom(macOf(9), ENP_MSG_DATA, PEER, SELF, 3);
  CHECK(received == 1);

  enp_peer_t peer;
  CHECK(findPeer(protocol, PEER, peer) && peer.active && toMac(peer.mac) == macOf(9));
}

// --------------------------------------------------

#define RUN(test)          \
  do {                     \
    printf("%s\n", #test); \
    test();                \
  } while (0)

int main()
{
  RUN(testRetransmissionIsDeliveredOnce);
  RUN(testSequenceWrapLosesNothing);
  RUN(testMalformedFramesAreIgnored);
  RUN(testFramesForOtherNodesAreIgnored);

  RUN(testFastAckIsNotMissed);
  RUN(testRetriesThenGivesUp);
  RUN(testAckFromAnotherNodeIsIgnored);
  RUN(testBroadcastAcceptsAckFromAnyNode);
  RUN(testFullQueueRefusesPackets);
  RUN(testRefusedPacketsDoNotUseSequenceNumbers);
  RUN(testUnreachableDestinationIsRefused);
  RUN(testRemovedPeerDoesNotHoldUpTheQueue);
  RUN(testOversizedPayloadIsRefused);

  RUN(testDeliveredPacketsAreReportedInOrder);
  RUN(testAckIsOnlyReportedByLoop);
  RUN(testUnansweredPacketIsReportedAsFailedOnce);
  RUN(testRemovedPeerIsReportedAsFailed);
  RUN(testRefusedAndUnreliablePacketsAreNotReported);
  RUN(testFailedPacketCanBeSentAgainFromTheCallback);
  RUN(testDeliveryCallbackIsOptional);

  RUN(testAnyFrameKeepsPeerOnline);
  RUN(testAutoDiscoverySwitch);
  RUN(testRssiAndLinkQuality);
  RUN(testRepeatedAddPeerUpdatesMac);
  RUN(testRemovePeer);
  RUN(testFullTableReplacesOldestOfflineDiscoveredPeer);
  RUN(testManualPeersAreNeverReplaced);

  RUN(testStatusChangesAreReportedOnce);
  RUN(testPeerThatNeverAnswersIsReportedOffline);
  RUN(testDiscoveredPeerIsReportedOnline);
  RUN(testAddingTheSamePeerAgainReportsNothing);
  RUN(testRemovedPeerHasNoStatus);
  RUN(testLateStatusCallbackGetsCurrentStatus);
  RUN(testStatusCallbackCanChangePeersAndSend);

  RUN(testOwnIdCollision);
  RUN(testPeerIdCollision);

  if (failures > 0)
  {
    printf("\n%d checks failed\n", failures);
    return 1;
  }

  printf("\nAll tests passed\n");
  return 0;
}
