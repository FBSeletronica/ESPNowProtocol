#pragma once

#include <Arduino.h>

#define ENP_MSG_DATA      1
#define ENP_MSG_ACK       2
#define ENP_MSG_HELLO     3
#define ENP_MSG_HEARTBEAT 4
#define ENP_MSG_DATA_LARGE 5

// Largest payload that every version of the library can receive.
#define ENP_MAX_PAYLOAD 32

// Largest payload that fits in one ESP-NOW frame (250 bytes). Payloads above
// ENP_MAX_PAYLOAD need enableLargeMessages(true) on the receiver.
#define ENP_MAX_LARGE_PAYLOAD 244

// Frame used for everything except large messages. Its layout must not change:
// boards running older versions depend on it.
typedef struct {
  uint8_t type;
  uint8_t src;
  uint8_t dest;
  uint8_t id;
  uint8_t len;
  uint8_t payload[ENP_MAX_PAYLOAD];
  uint8_t seq;
} enp_packet_t;

// Frame of a large message (type ENP_MSG_DATA_LARGE), which older versions
// ignore. Only the used part of the payload is transmitted.
typedef struct {
  uint8_t type;
  uint8_t src;
  uint8_t dest;
  uint8_t id;
  uint8_t len;
  uint8_t seq;
  uint8_t payload[ENP_MAX_LARGE_PAYLOAD];
} enp_large_packet_t;
