/*
 * Example: basic_receiver
 *
 * Receives integer payloads addressed to node 2 and prints them to the
 * Serial Monitor together with the sender id and RSSI value. At startup it
 * prints the MAC address of this board, needed by the examples that send to it.
 */

#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

void onData(uint8_t src, uint8_t id, const uint8_t *data, uint8_t len, int8_t rssi)
{
  int value;

  // Always check the size before copying.
  if (len != sizeof(value)) return;
  memcpy(&value, data, sizeof(value));

  Serial.print("From ");
  Serial.print(src);
  Serial.print(" | Msg ID: ");
  Serial.print(id);
  Serial.print(" | RSSI: ");
  Serial.print(rssi);
  Serial.print(" dBm");
  Serial.print(": ");
  Serial.println(value);
}

void setup()
{
  Serial.begin(115200);

  // Initialize the protocol stack and assign this device a logical id.
  protocol.begin();
  protocol.setNodeId(2);

  // Write this address in the sketch of the sender. Right after begin(), Wi-Fi may
  // still be starting and report an address made of zeros.
  delay(100);
  Serial.print("MAC address: ");
  Serial.println(WiFi.macAddress());

  // Register the callback that will receive incoming application payloads.
  protocol.onReceive(onData);
}

void loop()
{
  // Keep the protocol state machine running.
  protocol.loop();
}
