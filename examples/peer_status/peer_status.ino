/*
 * Example: peer_status
 *
 * Discovers the nodes nearby and prints a message when each one goes online or
 * offline. Upload it to two or more boards, then turn one of them off: the
 * others report it as offline after 5 seconds.
 */

#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

// Called by protocol.loop() when a known node goes online or offline.
void onPeerStatus(uint8_t id, const uint8_t *mac, bool online)
{
  Serial.print("Node ");
  Serial.print(id);
  Serial.print(" (");

  for (int i = 0; i < 6; i++)
  {
    if (mac[i] < 0x10) Serial.print('0');
    Serial.print(mac[i], HEX);
    if (i < 5) Serial.print(':');
  }

  Serial.println(online ? ") is online" : ") is offline");
}

void setup()
{
  Serial.begin(115200);
  delay(1000);

  // Start the protocol with a random id (1 to 200), so that the same sketch can
  // run on every board. Give each board a fixed id in a real project.
  uint8_t nodeId = 1 + esp_random() % 200;

  protocol.begin();
  protocol.setNodeId(nodeId);

  // Get the status changes of every known node.
  protocol.onPeerStatus(onPeerStatus);

  // Learn the nodes nearby. Nodes registered with addPeer() are reported too.
  protocol.enableAutoDiscovery(true);

  Serial.print("This is node ");
  Serial.println(nodeId);
}

void loop()
{
  // Keep the protocol state machine running. It calls onPeerStatus().
  protocol.loop();
}
