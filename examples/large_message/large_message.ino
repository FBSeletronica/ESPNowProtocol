/*
 * Example: large_message
 *
 * Sends 60 sensor samples (128 bytes) in a single message and checks them on
 * arrival. Upload it to two boards, with NODE_ID 1 on one and 2 on the other.
 * Both boards need a library version that has enableLargeMessages().
 */

#include <ESPNowProtocol.h>

// Use 1 on one board and 2 on the other.
#define NODE_ID 1
#define OTHER_ID (NODE_ID == 1 ? 2 : 1)

#define SAMPLE_COUNT 60

struct SampleBlock {
  uint32_t number;
  int16_t samples[SAMPLE_COUNT];
  uint32_t sum;
};

// Stops the compilation if the message does not fit in one packet.
static_assert(sizeof(SampleBlock) <= ENP_MAX_LARGE_PAYLOAD, "SampleBlock is too large");

ESPNowProtocol protocol;

// Last block received, handed over from onData() to loop().
SampleBlock receivedBlock;
volatile bool blockReady = false;

uint32_t sumOf(const SampleBlock &block)
{
  uint32_t sum = 0;
  for (int i = 0; i < SAMPLE_COUNT; i++) sum += (uint16_t)block.samples[i];
  return sum;
}

// Runs in the Wi-Fi task: only copy the data and let loop() print it.
void onData(uint8_t src, uint8_t id, const uint8_t *data, uint8_t len, int8_t rssi)
{
  // Always check the size before copying.
  if (len != sizeof(SampleBlock) || blockReady) return;

  memcpy(&receivedBlock, data, sizeof(receivedBlock));
  blockReady = true;
}

void onDelivery(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len, bool delivered)
{
  Serial.print("[TX] ");
  Serial.print(len);
  Serial.println(delivered ? " bytes delivered" : " bytes NOT delivered");
}

void setup()
{
  Serial.begin(115200);

  protocol.begin();
  protocol.setNodeId(NODE_ID);

  // Without this call, messages larger than 32 bytes are ignored.
  protocol.enableLargeMessages(true);

  protocol.onReceive(onData);
  protocol.onDelivery(onDelivery);

  // The two boards find each other, so no MAC address is needed.
  protocol.enableAutoDiscovery(true);
}

unsigned long lastSend = 0;
uint32_t blockNumber = 0;

void loop()
{
  // Keep the protocol state machine running.
  protocol.loop();

  if (blockReady)
  {
    Serial.print("[RX] Block ");
    Serial.print(receivedBlock.number);
    Serial.println(sumOf(receivedBlock) == receivedBlock.sum ? " OK" : " CORRUPTED");
    blockReady = false;
  }

  // Send once every 2 seconds without blocking protocol.loop().
  if (millis() - lastSend > 2000)
  {
    lastSend = millis();

    SampleBlock block;
    block.number = ++blockNumber;
    for (int i = 0; i < SAMPLE_COUNT; i++) block.samples[i] = random(-1000, 1000);
    block.sum = sumOf(block);

    if (!protocol.sendReliable(OTHER_ID, 1, (uint8_t*)&block, sizeof(block)))
    {
      Serial.println("[TX] Not sent: the other node is offline or the queue is full");
    }
  }
}
