# ESPNowProtocol

![CI](https://github.com/FBSeletronica/ESPNowProtocol/actions/workflows/ci.yml/badge.svg)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](./LICENSE)
[![GitHub release](https://img.shields.io/github/v/release/FBSeletronica/ESPNowProtocol)](https://github.com/FBSeletronica/ESPNowProtocol/releases)
[![Arduino Library Manager](https://www.ardu-badge.com/badge/ESPNowProtocol.svg)](https://www.ardu-badge.com/ESPNowProtocol)

ESPNowProtocol is an Arduino library for exchanging messages between ESP32 boards
over ESP-NOW, without a router. It adds to ESP-NOW what most projects end up
needing: node ids, confirmed delivery, peer discovery and link diagnostics.

⭐ If this library helped you, consider giving it a star!

## ✨ Features

- Messages of up to 244 bytes, with any content
- Reliable delivery with ACK, retry and a non-blocking queue
- Delivery callback (delivered or failed)
- Node ids instead of MAC addresses, and broadcast to every node
- Automatic peer discovery
- Peer status callback (online or offline)
- RSSI and link quality of each peer
- Detection of two devices using the same node id

Typical uses are sensor networks, remote controls and data exchange between boards.

## Contents

- [Quick Start](#-quick-start)
- [Supported Boards](#supported-boards)
- [Basic Usage](#basic-usage)
- [Addressing Model](#addressing-model)
- [Sending Messages](#sending-messages)
- [Reliable Delivery](#reliable-delivery)
- [Large Messages](#large-messages)
- [Auto Discovery](#auto-discovery)
- [Peers and Their Status](#peers-and-their-status)
- [Node ID Collision Detection](#node-id-collision-detection)
- [Link Diagnostics](#link-diagnostics)
- [Wi-Fi Channel](#wi-fi-channel)
- [API Reference](#api-reference)
- [Examples](#examples)
- [Important Notes](#important-notes)
- [Troubleshooting](#troubleshooting)
- [Message Format](#message-format)

## 🚀 Quick Start

You need two ESP32 boards: a receiver (node 2) and a sender (node 1).

### 1. Install the library

In the Arduino IDE, go to **Sketch → Include Library → Manage Libraries...**,
search for **ESPNowProtocol** and click **Install**.

To install it manually, copy this repository to `~/Arduino/libraries/ESPNowProtocol`
and restart the Arduino IDE.

### 2. Upload the receiver

Open **File → Examples → ESPNowProtocol → basic_receiver** and upload it to the first
board. Open the Serial Monitor at **115200** baud and press the reset button. The
board prints its MAC address:

```
MAC address: 10:52:1C:68:15:28
```

### 3. Upload the sender

Open **File → Examples → ESPNowProtocol → basic_sender**, write the MAC address of the
receiver in this line, and upload it to the second board:

```cpp
uint8_t peer[] = {0x10,0x52,0x1C,0x68,0x15,0x28};
```

### 4. Check the result

The Serial Monitor of the receiver shows one message per second:

```
From 1 | Msg ID: 1 | RSSI: -42 dBm: 42
```

If nothing arrives, see [Troubleshooting](#troubleshooting). If you prefer not to
write MAC addresses, see [Auto Discovery](#auto-discovery).

## Supported Boards

| SoC      | Status   |
| -------- | -------- |
| ESP32    | ✅ Tested |
| ESP32-S2 | ✅ Tested |
| ESP32-S3 | ✅ Tested |
| ESP32-C3 | ✅ Tested |
| ESP32-C6 | ✅ Tested |

The library compiles with Arduino-ESP32 core 2.x (ESP-IDF 4.4), 3.x (ESP-IDF 5.x)
and 4.x. The ESP32-C6 needs core 3.x or later. On core 2.x, ESP-NOW does not report
RSSI, so RSSI values are 0 and link quality reads 0%.

## Basic Usage

### Sender

```cpp
#include <ESPNowProtocol.h>

ESPNowProtocol protocol;

// MAC address of the receiver.
uint8_t peer[] = {0x10,0x52,0x1C,0x68,0x15,0x28};

unsigned long lastSend = 0;

void setup()
{
  Serial.begin(115200);

  if (!protocol.begin())
  {
    Serial.println("ESP-NOW failed to start");
  }

  protocol.setNodeId(1);
  protocol.addPeer(2, peer);
}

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

  // Always check the size before copying.
  if (len != sizeof(value)) return;
  memcpy(&value, data, sizeof(value));

  Serial.print("From: ");
  Serial.print(src);
  Serial.print(" | RSSI: ");
  Serial.print(rssi);
  Serial.print(" | Value: ");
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

The receiver does not need to register the sender to get its messages. To reply to
it, call `addPeer()` or enable [auto discovery](#auto-discovery) on the receiver too.

### Sending a struct

```cpp
struct MotorCommand {
  int32_t speed;
  int32_t direction;
};

MotorCommand cmd = {100, 1};

protocol.sendReliable(2, 1, (uint8_t*)&cmd, sizeof(cmd));
```

Declare the same struct on both boards. The message id (`1` here) is yours to
choose: use a different one for each kind of message, so that the receiver knows
which struct to expect.

## Addressing Model

Each device has a logical id, set with `setNodeId()`:

- **1 to 254**: use a different one for each device
- **0**: the id of a node that never called `setNodeId()`, so avoid it
- **255**: broadcast. Use it only as a destination, to reach every node

## Sending Messages

| | `sendReliable()` | `send()` |
| --- | --- | --- |
| When it is sent | Queued, then sent by `loop()` | Immediately |
| Retries | Up to 3 | None |
| Result | `onDelivery()` | None |
| Use it for | Commands, events | Frequent data, where the next value replaces a lost one |

Both take the destination id, a message id, the data and its size, up to 244 bytes.
Above 32 bytes, see [Large Messages](#large-messages). `send()` returns nothing: it
silently drops the message when it is too long or the destination is not a known
online peer.

## Reliable Delivery

`sendReliable()` queues a packet, and `loop()` sends it and retries up to 3 times,
100 ms apart, until the destination acknowledges it. Packets are sent one at a time,
so a packet that fails holds up the next ones for about 400 ms.

The receiver delivers each packet to `onReceive()` only once, even when a lost ACK
causes a retry.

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
  offline. This includes a message over 32 bytes that the peer does not accept. In
  rare cases the packet did arrive, but every ACK was lost.

`dest`, `id`, `data` and `len` are the ones passed to `sendReliable()`, so a failed
packet can be sent again. The callback runs inside `protocol.loop()`, not in the
Wi-Fi task, so it can use `Serial` and call `sendReliable()`. It is not called for
`send()`, nor when `sendReliable()` returns `false`.

A packet sent again goes to the end of the queue, so it can arrive after newer
ones. Check the result of `sendReliable()` in the callback too: it returns `false`
once the peer is offline, and the packet is then lost unless you keep a copy.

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
| 33 to 244 bytes | Nodes running 1.5.0 or later, after calling `enableLargeMessages(true)` |

A node that does not accept large messages ignores them and sends no ACK, so
`sendReliable()` retries and `onDelivery()` reports the message as failed.

A message is never split into several packets: 244 bytes is what fits in one
ESP-NOW frame.

## Auto Discovery

With auto discovery, nodes find each other and no MAC address is needed. Enable it on
every node:

```cpp
protocol.enableAutoDiscovery(true);
```

With auto discovery enabled, a node broadcasts a HELLO frame every 3 seconds and
adds unknown nodes that announce themselves with HELLO. With auto discovery
disabled (the default), the node sends no HELLO and never adds unknown nodes: only
peers registered with `addPeer()` are tracked.

Heartbeats are always sent, every 2 seconds, but they only keep already known peers
online; they never create new peers.

## Peers and Their Status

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

## Link Diagnostics

`onReceive()` gives the RSSI of each message. You can also query the last RSSI of a
known peer, and an estimate of the link quality:

```cpp
int8_t rssi = protocol.getPeerRSSI(2);        // dBm, or 0 if unknown
uint8_t quality = protocol.getLinkQuality(2); // 0 to 100%
```

| RSSI (dBm)       | `getLinkQuality()` |
| ---------------- | ------------------ |
| -50 or stronger  | 100%               |
| -60 to -51       | 80%                |
| -70 to -61       | 60%                |
| -80 to -71       | 40%                |
| -90 to -81       | 20%                |
| Weaker than -90  | 0%                 |
| Unknown          | 0%                 |

## Wi-Fi Channel

All nodes must be on the same Wi-Fi channel to hear each other. The library uses the
current channel of the board, which is the same on every board as long as none of them
connects to a router.

A board that connects to a router moves to the channel of the router, and stops
hearing the nodes that are on another one. In that case, put the other nodes on the
same channel, after `protocol.begin()`:

```cpp
#include <esp_wifi.h>

esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE); // 6: the channel of your router
```

## API Reference

The comments in [ESPNowProtocol.h](./src/ESPNowProtocol.h) describe each method in detail.

| Method | What it does |
| --- | --- |
| `bool begin()` | Starts Wi-Fi in station mode and ESP-NOW. `false` if ESP-NOW failed to start |
| `void loop()` | Sends, retries and updates the peers. Call it continuously |
| `void setNodeId(id)` | Sets the id of this node |
| **Messages** | |
| `void send(dest, id, data, len)` | Sends a message once, without confirmation |
| `bool sendReliable(dest, id, data, len)` | Queues a message with ACK and retry. `false` if it was not queued |
| `void onReceive(callback)` | Called for each message received |
| `void onDelivery(callback)` | Called with the outcome of each queued message |
| `void enableLargeMessages(enable)` | Accepts messages above 32 bytes. Off by default |
| **Peers** | |
| `bool addPeer(id, mac)` | Registers a peer or updates its MAC address. `false` if the table is full |
| `bool removePeer(id)` | Forgets a peer. `false` if it is not known |
| `uint8_t getPeerCount()` | How many peers are known, online or offline |
| `bool getPeer(index, peer)` | Copies one peer into an `enp_peer_t`. `false` after the last one |
| `void onPeerStatus(callback)` | Called when a peer goes online or offline |
| `void enableAutoDiscovery(enable)` | Announces this node and learns the others. Off by default |
| **Diagnostics** | |
| `int8_t getPeerRSSI(id)` | Last RSSI of a peer, or 0 if unknown |
| `uint8_t getLinkQuality(id)` | Link quality of a peer, 0 to 100 |
| **Collisions** | |
| `bool hasCollision()` | Any id collision detected |
| `bool hasPeerCollision(id)` | Two devices use this peer id |
| `bool hasNodeIdCollision()` | Another device uses the id of this node |
| `void clearCollisions()` | Clears the flags, to detect new collisions |
| `void onCollision(callback)` | Called when a collision is first detected |

| Constant | Value | Meaning |
| --- | --- | --- |
| `ENP_MAX_PAYLOAD` | 32 | Largest message that every node can receive |
| `ENP_MAX_LARGE_PAYLOAD` | 244 | Largest message, with `enableLargeMessages(true)` on the receiver |
| `ENP_MAX_PEERS` | 10 | Size of the peer table |

## Examples

| Example | What it shows | On the other board |
| --- | --- | --- |
| `basic_sender` | Send a value once per second | `basic_receiver` |
| `basic_receiver` | Receive a value and print this board's MAC address | `basic_sender` |
| `addressing` | Send to one node by its id | `basic_receiver` |
| `delivery_status` | Know if each message was delivered or failed | `basic_receiver` |
| `broadcast` | Send the same text to every node | `auto_discovery` |
| `auto_discovery` | Find other nodes without MAC addresses | `auto_discovery` |
| `peer_status` | Know when a node goes online or offline | `peer_status` |
| `large_message` | Send more than 32 bytes at once | `large_message`, with the other `NODE_ID` |
| `network_monitor` | List the peers with RSSI and link quality | `network_monitor` or `auto_discovery` |

Start with `basic_sender` and `basic_receiver`.

## Important Notes

- ⚠️ `protocol.loop()` must run continuously. Do not use `delay()` in `loop()`: it delays retries and heartbeats. Use `millis()`, as the examples do
- ⚠️ Messages are neither encrypted nor authenticated: any device in range can read them or send its own. Do not use them for passwords or for anything that must be protected
- `onReceive()` and `onCollision()` callbacks run in the Wi-Fi task: keep them short
- Check `len` in `onReceive()` before copying the data
- Each device must have a unique node id
- Create a single `ESPNowProtocol` object per sketch

## Troubleshooting

| Problem | What to check |
| --- | --- |
| Nothing in the Serial Monitor | The baud rate is 115200. On boards that use the native USB port of the chip, such as many ESP32-C3, S2, S3 and C6 boards, turn on **Tools → USB CDC On Boot** |
| `sendReliable()` returns `false` | The destination is on and has the id you are sending to, and was registered with `addPeer()` or discovered. The queue holds 5 messages: check that `protocol.loop()` runs often |
| Messages are lost after connecting to Wi-Fi | The nodes are on different channels: see [Wi-Fi Channel](#wi-fi-channel) |
| Messages above 32 bytes never arrive | The receiver runs 1.5.0 or later and calls `enableLargeMessages(true)` |
| Nodes do not discover each other | `enableAutoDiscovery(true)` is called on both, and their ids are different |
| Messages of one node are ignored | Another device uses the same id: see [Node ID Collision Detection](#node-id-collision-detection) |
| RSSI is always 0 | Arduino-ESP32 core 2.x does not report it: use core 3.x or later |

## Message Format

You do not need this to use the library. Messages of up to 32 bytes, ACK, HELLO and
HEARTBEAT use a fixed frame of 38 bytes:

| Field | Bytes | Content |
| --- | --- | --- |
| `type` | 1 | 1 DATA, 2 ACK, 3 HELLO, 4 HEARTBEAT |
| `src` | 1 | Sender id |
| `dest` | 1 | Destination id, 255 for broadcast |
| `id` | 1 | Message id, chosen by you |
| `len` | 1 | Bytes used in `payload` |
| `payload` | 32 | Data |
| `seq` | 1 | Sequence number, repeated in the ACK |

[Large messages](#large-messages) use type 5 (DATA_LARGE). In this frame, `seq` comes
before `payload`, and only the bytes used are sent: 6 bytes plus the data.

## Roadmap

- Encryption
- Link metrics (packet loss, latency)
- Automatic best-peer selection
- Mesh routing (multi-hop)

## Contributing

See [CONTRIBUTING.md](./CONTRIBUTING.md). The changes of each version are in the
[CHANGELOG](./CHANGELOG.md), and the release process is in the
[Release Checklist](./RELEASE_CHECKLIST.md).

## License

[MIT](./LICENSE)
