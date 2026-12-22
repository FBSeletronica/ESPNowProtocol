/*
 * Example: delivery_status
 *
 * Sends a counter from node 1 to node 2 and prints whether each message was
 * delivered or failed. Upload basic_receiver to node 2, then turn it off while
 * this example runs to see the failures.
 * Update the peer MAC address below so it matches the receiver device, which
 * prints it when running basic_receiver.
 */

#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

// Replace this MAC address with the receiver's ESP-NOW MAC address.
uint8_t peer[] = {0x10,0x52,0x1C,0x68,0x15,0x28};

// Called by protocol.loop() once for each message accepted by sendReliable().
void onDelivery(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len, bool delivered)
{
  int value;
  if (len != sizeof(value)) return;
  memcpy(&value, data, sizeof(value));

  Serial.print("Value ");
  Serial.print(value);
  Serial.print(delivered ? " delivered to node " : " NOT delivered to node ");
  Serial.println(dest);

  // To insist on a failed message, send it again here. It goes to the end of
  // the queue, and is refused if node 2 is already offline:
  // if (!delivered) protocol.sendReliable(dest, id, data, len);
}

void setup()
{
  Serial.begin(115200);

  // Initialize the protocol stack and assign this device a logical id.
  protocol.begin();
  protocol.setNodeId(1);

  // Get the outcome of every reliable message.
  protocol.onDelivery(onDelivery);

  // Register node 2 as a known peer so unicast traffic can be sent to it.
  protocol.addPeer(2, peer);
}

unsigned long lastSend = 0;
int counter = 0;

void loop()
{
  // Keep the protocol state machine running.
  protocol.loop();

  // Send once per second without blocking protocol.loop().
  if (millis() - lastSend > 1000)
  {
    lastSend = millis();
    counter++;

    // A refused message is not queued, so onDelivery() is not called for it.
    if (!protocol.sendReliable(2, 1, (uint8_t*)&counter, sizeof(counter)))
    {
      Serial.println("Not sent: node 2 is offline or the queue is full");
    }
  }
}
