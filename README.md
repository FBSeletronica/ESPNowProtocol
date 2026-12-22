# ESPNowProtocol

## ⭐ Star this project

If this library helped you, consider giving it a star!

![CI](https://github.com/FBSeletronica/ESPNowProtocol/actions/workflows/ci.yml/badge.svg)
![License](https://img.shields.io/badge/license-MIT-blue.svg)
![GitHub release](https://img.shields.io/github/v/release/FBSeletronica/ESPNowProtocol)
[![Arduino Library Manager](https://www.ardu-badge.com/badge/ESPNowProtocol.svg)](https://www.ardu-badge.com/ESPNowProtocol)

ESPNowProtocol is a lightweight and scalable communication layer built on top of ESP-NOW for ESP32.

🚀 Designed for reliable, scalable communication between multiple ESP32 devices using ESP-NOW.

It provides a complete solution for device-to-device communication, including:
- Generic payload messaging
- Reliable delivery (ACK + retry)
- Message queue (non-blocking)
- Multi-device networking
- Automatic peer discovery
- Device lifecycle management (online/offline)
- Link diagnostics (RSSI + quality)

---

## 🚀 Quick Start

### 1. Install the Library

Install via Arduino Library Manager:

- Open Arduino IDE
- Go to **Sketch → Include Library → Manage Libraries...**
- Search for **ESPNowProtocol**
- Click **Install**

---

### 2. Select Your Board

- ESP32
- ESP32-S2
- ESP32-S3
- ESP32-C3
- ESP32-C6

💡 Requires two boards (sender + receiver)

---

### 3. Upload Sender

Open:

```
File → Examples → ESPNowProtocol → basic_sender
```

Upload to your first board.

---

### 4. Upload Receiver

Open:

```
File → Examples → ESPNowProtocol → basic_receiver
```

Upload to another board.

---

### 5. Open Serial Monitor

Set baud rate to:

```
115200
```

---

### 6. Done!

Your devices should now be communicating via ESP-NOW 🎉

---

💡 Tip: Start with `basic_sender` and `basic_receiver` before trying advanced features.

---

## 📦 Use Cases

- Wireless sensor networks (ESP32 clusters)
- Remote control systems (low latency)
- IoT device communication
- Real-time data exchange

## 📡 How it works

ESP32 (Sender) → ESP-NOW → ESP32 (Receiver)

Low-latency, connectionless communication without Wi-Fi infrastructure.

## ✨ Features

- Generic payload (no fixed protocol)
- Messages of up to 244 bytes
- Reliable communication with ACK and retry
- Delivery callback (delivered or failed)
- Internal message queue (non-blocking)
- Addressing system (src/dest)
- Multi-peer support
- Broadcast messaging
- Auto discovery (HELLO)
- Heartbeat system
- Peer timeout detection (offline detection)
- Peer status callback (online or offline)
- RSSI measurement per peer
- Link quality estimation
- Node id collision detection

---

## Supported SoCs

| SoC       | Status       |
|----------|-------------|
| ESP32     | ✅ Tested     |
| ESP32-S2  | ✅ Tested     |
| ESP32-C3  | ✅ Tested     |
| ESP32-S3  | ✅ Tested     |
| ESP32-C6  | ✅ Tested     |

---

## Installation

### Arduino Library Manager (recommended)

- Open Arduino IDE  
- Go to **Sketch → Include Library → Manage Libraries...**  
- Search for **ESPNowProtocol**  
- Click **Install**

---

### Manual Installation (alternative)

1. Copy the library to your Arduino libraries folder:  
   ~/Arduino/libraries/ESPNowProtocol  
2. Restart Arduino IDE

---

## Basic Usage

### Sender

```cpp
#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

uint8_t peer[] = {0x10,0x52,0x1C,0x68,0x15,0x28};

void setup()
{
  Serial.begin(115200);

  protocol.begin();
  protocol.setNodeId(1);

  protocol.addPeer(2, peer);
}

unsigned long lastSend = 0;

void loop()
{
  protocol.loop();

  if (millis() - lastSend > 1000)
  {
    lastSend = millis();

    int value = 42;
    protocol.sendReliable(2, 1, (uint8_t*)&value, sizeof(value));
  }
}
```
### Receiver
```cpp
#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

void onData(uint8_t src, uint8_t id, const uint8_t *data, uint8_t len, int8_t rssi)
{
  int value;
  memcpy(&value, data, sizeof(value));

  Serial.print("From: ");
  Serial.print(src);
  Serial.print(" | RSSI: ");
  Serial.println(rssi);

  Serial.println(value);
}

void setup()
{
  Serial.begin(115200);

  protocol.begin();
  protocol.setNodeId(2);

  protocol.onReceive(onData);
}

void loop()
{
  protocol.loop();
}
```
## Addressing Model

Each device has a logical ID:
```
src → sender ID  
dest → target ID (255 = broadcast)
```

## Message Format
Each packet contains:

- type → DATA / ACK / HELLO / HEARTBEAT / DATA_LARGE
- src → sender ID
- dest → destination ID
- id → user-defined message ID
- len → payload size
- payload → raw data (max 32 bytes, or 244 in a [large message](#large-messages))
- seq → sequence number (reliability)

## Large Messages

`send()` and `sendReliable()` accept up to 244 bytes (`ENP_MAX_LARGE_PAYLOAD`).
To receive messages larger than 32 bytes, the receiver has to enable them:

```cpp
void onData(uint8_t src, uint8_t id, const uint8_t *data, uint8_t len, int8_t rssi)
{
  uint8_t buffer[ENP_MAX_LARGE_PAYLOAD];
  memcpy(buffer, data, len);
}

protocol.enableLargeMessages(true);
protocol.onReceive(onData);
```

They are ignored by default, because a sketch written for 32 bytes may copy them
into a buffer that is too small. Before enabling them, check the size of the
buffers used in your `onReceive()` callback. The sender needs no extra call.

| Payload | Who can receive it |
| ------- | ------------------ |
| Up to 32 bytes | Every node, including the ones running older versions |
| 33 to 244 bytes | Nodes with a version that has `enableLargeMessages()`, after enabling it |

A node that does not accept large messages ignores them and sends no ACK, so
`sendReliable()` retries and `onDelivery()` reports the message as failed.

A message is never split into several packets: 244 bytes is what fits in one
ESP-NOW frame.

## Reliable Delivery

`sendReliable()` queues a packet, and `loop()` sends it and retries up to 3 times
until the destination acknowledges it. The receiver delivers each packet to
`onReceive()` only once, even when a lost ACK causes a retry.

`sendReliable()` returns `false`, and does not queue the packet, when:

- the payload is larger than 244 bytes
- the queue already holds 5 packets
- the destination is not a known online peer

```cpp
if (!protocol.sendReliable(2, 1, (uint8_t*)&value, sizeof(value)))
{
  // Not queued: try again later.
}
```

`true` means the packet was queued, not that it was delivered. To know what
happened to it, register a delivery callback:

```cpp
void onDelivery(uint8_t dest, uint8_t id, const uint8_t *data, uint8_t len, bool delivered)
{
  Serial.print("Message ");
  Serial.print(id);
  Serial.println(delivered ? " delivered" : " failed");
}

protocol.onDelivery(onDelivery);
```

The callback runs once for each queued packet, in the order they were queued:

- `delivered` is `true` when the destination acknowledged the packet. A broadcast
  is considered acknowledged when the first node replies.
- `delivered` is `false` when all retries went unanswered or the peer went
  offline, and for a message over 32 bytes that the peer does not accept. In rare cases the packet did arrive, but every ACK was lost.

`dest`, `id`, `data` and `len` are the ones passed to `sendReliable()`, so a failed
packet can be sent again. The callback runs inside `protocol.loop()`, not in the
Wi-Fi task, so it can use `Serial` and call `sendReliable()`. It is not called for
`send()`, nor when `sendReliable()` returns `false`.

A packet sent again goes to the end of the queue, so it can arrive after newer
ones. Check the result of `sendReliable()` in the callback too: it returns `false`
once the peer is offline, and the packet is then lost unless you keep a copy.

## Auto Discovery

Devices automatically discover each other using HELLO messages:
```cpp
protocol.enableAutoDiscovery(true);
```

With auto discovery enabled, a node broadcasts HELLO frames and adds unknown
nodes that announce themselves with HELLO. With auto discovery disabled
(the default), the node sends no HELLO and never adds unknown nodes: only peers
registered with `addPeer()` are tracked. Heartbeats are always sent, but they
only keep already known peers online; they never create new peers.

## Node ID Collision Detection

Each logical node id should belong to a single device. If two devices are seen
using the same id (for example two "Car" boards paired with one remote, or two
random ids that happen to match), the library flags a collision:
```cpp
void onCollision(uint8_t id, const uint8_t *knownMac, const uint8_t *otherMac)
{
  // Warn the user: more than one device is using this id.
}

protocol.onCollision(onCollision);

if (protocol.hasCollision()) { /* any collision */ }
if (protocol.hasPeerCollision(2)) { /* two devices use id 2 */ }
if (protocol.hasNodeIdCollision()) { /* another device uses my own id */ }

protocol.clearCollisions();
```
While both devices are online, frames from the conflicting MAC are ignored and
the MAC learned first is kept. If the known device goes offline (peer timeout),
the id is reassigned to the new MAC.

## Arduino-ESP32 Core Compatibility

The library compiles with Arduino-ESP32 core 2.x (ESP-IDF 4.4), 3.x
(ESP-IDF 5.x) and 4.x. On core 2.x, ESP-NOW does not report RSSI, so RSSI
values are 0 and link quality reads 0%.

## Lifecycle Management

The library tracks up to 10 peers and marks each one as online or offline. A
peer goes offline when nothing is received from it for 5 seconds, and comes back
online with the next frame it sends.

To list the known peers:
```cpp
enp_peer_t peer;

for (int i = 0; protocol.getPeer(i, peer); i++)
{
  Serial.print(peer.id);
  Serial.println(peer.active ? " online" : " offline");
}
```

To be told when a peer goes online or offline, register a status callback:
```cpp
void onPeerStatus(uint8_t id, const uint8_t *mac, bool online)
{
  Serial.print("Node ");
  Serial.print(id);
  Serial.println(online ? " online" : " offline");
}

protocol.onPeerStatus(onPeerStatus);
```

- `online` is `true` when the first frame arrives from a peer that was new or
  offline.
- `online` is `false` when nothing was received from the peer for 5 seconds. A
  peer registered with `addPeer()` that never answers is reported as offline once.

The callback runs inside `protocol.loop()`, not in the Wi-Fi task, so it can use
`Serial` and call `sendReliable()`. It is not called when you remove a peer with
`removePeer()`, nor when a node restarts in less than 5 seconds, because it was
never considered offline.

Until its first frame or timeout, a peer registered with `addPeer()` is listed as
online by `getPeer()`, so that you can send to it right away. The callback waits
until the status is really known.

`getPeerCount()` returns how many peers are known, and `removePeer(id)` forgets
one of them.

When the table is full, a newly discovered node takes the place of the
discovered peer that has been offline the longest. Peers registered with
`addPeer()` are never replaced automatically. Calling `addPeer()` again with the
same id updates its MAC address.

## Link Diagnostics

Each received packet includes RSSI:
```cpp
int8_t rssi;
```

You can also query:
```cpp
protocol.getPeerRSSI(id);
protocol.getLinkQuality(id);
```

## RSSI Reference

| RSSI (dBm) | Quality   |
| ---------- | --------- |
| -30        | Excellent |
| -50        | Very good |
| -70        | Good      |
| -85        | Weak      |
| -95        | Poor      |


## Examples

The library includes several examples:
```
examples/
├── basic_sender
├── basic_receiver
├── delivery_status
├── large_message
├── peer_status
├── addressing
├── broadcast
├── auto_discovery
└── network_monitor
```

## Recommended starting points
- `basic_sender` / `basic_receiver` → minimal usage
- `delivery_status` → know if each message was delivered or failed
- `large_message` → send more than 32 bytes at once
- `peer_status` → know when a node goes online or offline
- `auto_discovery` → automatic network formation
- `network_monitor` → full diagnostics (RSSI + peers)

## Important Notes
- ⚠️ `protocol.loop()` must run continuously
- Do not use `delay()` in `loop()`: it delays retries and heartbeats. Use `millis()`, as the examples do
- Maximum payload size: 244 bytes. Above 32 bytes, the receiver must call `enableLargeMessages(true)`
- `onReceive()` and `onCollision()` callbacks run in the Wi-Fi task: keep them short
- Each device must have a unique nodeId


## Example Payload
```cpp
struct MotorCommand {
  int speed;
  int direction;
};

MotorCommand cmd = {100, 1};

protocol.sendReliable(2, 1, (uint8_t*)&cmd, sizeof(cmd));
```

## Roadmap
- Link metrics (packet loss, latency)
- Automatic best-peer selection
- Mesh routing (multi-hop)

## Contributing

See [CONTRIBUTING.md](./CONTRIBUTING.md) for details.

## Releases

See the [Release Checklist](./RELEASE_CHECKLIST.md) for the full release process.

## License

MIT License


