/*
 * Example: addressing
 *
 * Demonstrates logical addressing by sending a random integer from node 1
 * directly to node 2. Upload basic_receiver to node 2 and replace the peer MAC
 * address below with the one it prints.
 */

#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

// Replace this MAC address with the ESP-NOW MAC of node 2.
uint8_t peer[] = {0x10,0x52,0x1C,0x68,0x15,0x28};

void setup()
{
  Serial.begin(115200);

  // Initialize the protocol stack and assign this device a logical id.
  protocol.begin();
  protocol.setNodeId(1);

  // Register the destination peer used for unicast delivery.
  protocol.addPeer(2, peer);
}

unsigned long lastSend = 0;

void loop()
{
  // Keep the protocol state machine running.
  protocol.loop();

  // Send every 2 seconds without blocking protocol.loop().
  if (millis() - lastSend > 2000)
  {
    lastSend = millis();

    int value = random(0, 100);

    // The logical destination is node 2, regardless of the physical MAC.
    Serial.println("Sending to node 2");
    if (!protocol.sendReliable(2, 1, (uint8_t*)&value, sizeof(value)))
    {
      Serial.println("Not sent: node 2 is offline or the queue is full");
    }
  }
}
