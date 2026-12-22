/*
 * Example: network_monitor
 *
 * Builds a simple ESP-NOW monitor node that auto-discovers neighbors,
 * receives packets, and prints RSSI/link quality information to Serial.
 */

#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

uint8_t nodeId;

// --------------------------------------------------

void onData(uint8_t src, uint8_t id, const uint8_t *data, uint8_t len, int8_t rssi)
{
  // Print live metrics for every received packet.
  Serial.print("[RX] From ");
  Serial.print(src);
  Serial.print(" | Msg ID: ");
  Serial.print(id);

  Serial.print(" | RSSI: ");
  Serial.print(rssi);

  Serial.print(" dBm | Quality: ");
  Serial.print(protocol.getLinkQuality(src));
  Serial.println("%");
}

// --------------------------------------------------

void printMac(const uint8_t *mac)
{
  for (int i = 0; i < 6; i++)
  {
    if (mac[i] < 0x10) Serial.print('0');
    Serial.print(mac[i], HEX);
    if (i < 5) Serial.print(':');
  }
}

void onCollision(uint8_t id, const uint8_t *knownMac, const uint8_t *otherMac)
{
  // Two devices are using the same node id (random ids can still collide).
  Serial.print("[WARN] Node id collision on id ");
  Serial.print(id);
  Serial.print(": ");
  printMac(knownMac);
  Serial.print(" and ");
  printMac(otherMac);
  Serial.println();
}

// --------------------------------------------------

void setup()
{
  Serial.begin(115200);
  delay(1000);

  // Generate a demo node id so multiple monitors can coexist.
  nodeId = esp_random() % 200;

  Serial.println("=================================");
  Serial.println(" ESPNowProtocol Network Monitor");
  Serial.print(" Node ID: ");
  Serial.println(nodeId);
  Serial.println("=================================");

  // Start the protocol, enable discovery, and listen for incoming packets.
  protocol.begin();
  protocol.setNodeId(nodeId);

  protocol.enableAutoDiscovery(true);
  protocol.onReceive(onData);
  protocol.onCollision(onCollision);
}

// --------------------------------------------------

unsigned long lastSend = 0;
unsigned long lastPrint = 0;

void loop()
{
  // Keep the protocol state machine running.
  protocol.loop();

  // Send a periodic broadcast to stimulate network activity.
  if (millis() - lastSend > 3000)
  {
    const char *msg = "ping";

    protocol.sendReliable(255, 1, (uint8_t*)msg, strlen(msg));

    lastSend = millis();
  }

  // Periodically print a coarse view of the peers currently seen.
  if (millis() - lastPrint > 2000)
  {
    Serial.println("\n--- Network Status ---");

    // List every known peer, whatever its node id is.
    enp_peer_t peer;

    for (int i = 0; protocol.getPeer(i, peer); i++)
    {
      Serial.print("Peer ");
      Serial.print(peer.id);
      Serial.print(" | ");
      printMac(peer.mac);

      if (peer.active)
      {
        Serial.print(" | online | RSSI: ");
        Serial.print(peer.rssi);

        Serial.print(" dBm | Quality: ");
        Serial.print(protocol.getLinkQuality(peer.id));
        Serial.println("%");
      }
      else
      {
        Serial.print(" | offline, last seen ");
        Serial.print((millis() - peer.lastSeen) / 1000);
        Serial.println(" s ago");
      }
    }

    if (protocol.getPeerCount() == 0)
    {
      Serial.println("No peers found yet");
    }

    if (protocol.hasNodeIdCollision())
    {
      Serial.println("Another device is using this node id!");
    }

    Serial.println("----------------------");

    lastPrint = millis();
  }
}
