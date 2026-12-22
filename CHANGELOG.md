# Changelog

## [1.5.0](https://github.com/FBSeletronica/ESPNowProtocol/compare/v1.4.0...v1.5.0) (2026-12-22)

Existing sketches keep working without changes. Messages of up to 32 bytes use the same packet format as before: boards running 1.5.0 still talk to boards running 1.4.0, 1.3.0 and 1.2.1.


### Behavior Changes

* `sendReliable()` queues messages of 33 to 244 bytes, instead of returning `false`. A receiver that does not accept them never acknowledges them, so `onDelivery()` reports them as failed ([#20](https://github.com/FBSeletronica/ESPNowProtocol/pull/20))
* the `ESPNowProtocol` object takes about 0.9 KB more RAM ([#20](https://github.com/FBSeletronica/ESPNowProtocol/pull/20))


### Features

* send messages of up to 244 bytes. Above 32 bytes, the receiver must run 1.5.0 or later and call `enableLargeMessages(true)`: see the `large_message` example ([#20](https://github.com/FBSeletronica/ESPNowProtocol/pull/20))


## [1.4.0](https://github.com/FBSeletronica/ESPNowProtocol/compare/v1.3.0...v1.4.0) (2026-12-22)

Existing sketches keep working without changes. The packet format did not change: boards running 1.4.0 still talk to boards running 1.3.0 and 1.2.1.


### Features

* know whether each packet queued by `sendReliable()` was delivered or failed: `onDelivery()` and the `delivery_status` example ([#17](https://github.com/FBSeletronica/ESPNowProtocol/pull/17))
* know when a peer goes online or offline: `onPeerStatus()` and the `peer_status` example ([#18](https://github.com/FBSeletronica/ESPNowProtocol/pull/18))
* color the library's names in the Arduino IDE ([#16](https://github.com/FBSeletronica/ESPNowProtocol/pull/16))


### Bug Fixes

* `basic_sender`, `addressing` and `broadcast` examples no longer block `loop()` with `delay()`, which delayed retries and heartbeats ([#16](https://github.com/FBSeletronica/ESPNowProtocol/pull/16))


## [1.3.0](https://github.com/FBSeletronica/ESPNowProtocol/compare/v1.2.1...v1.3.0) (2026-12-22)

The packet format did not change: boards running 1.3.0 still talk to boards running 1.2.1.


### Behavior Changes

* nodes that do not call `enableAutoDiscovery(true)` no longer learn unknown nodes from heartbeats: enable auto discovery or register them with `addPeer()` ([#11](https://github.com/FBSeletronica/ESPNowProtocol/pull/11))
* `sendReliable()` returns `false` when the queue is full, instead of dropping the oldest packet, and when the destination is not a known online peer ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* `addPeer()` with a known id updates its MAC address instead of adding a duplicate ([#13](https://github.com/FBSeletronica/ESPNowProtocol/pull/13))
* `getLinkQuality()` returns 0 instead of 100 when no RSSI is known for the peer ([#11](https://github.com/FBSeletronica/ESPNowProtocol/pull/11))


### Features

* detect two devices using the same node id: `onCollision()`, `hasCollision()`, `hasPeerCollision()`, `hasNodeIdCollision()` and `clearCollisions()` ([#10](https://github.com/FBSeletronica/ESPNowProtocol/issues/10))
* list and remove peers: `getPeerCount()`, `getPeer()` and `removePeer()` ([#13](https://github.com/FBSeletronica/ESPNowProtocol/pull/13))
* when the peer table is full, a new node takes the place of the discovered peer that has been offline the longest ([#13](https://github.com/FBSeletronica/ESPNowProtocol/pull/13))


### Bug Fixes

* compile with Arduino-ESP32 core 2.x, where RSSI is not available and reads 0 ([#8](https://github.com/FBSeletronica/ESPNowProtocol/issues/8))
* `enableAutoDiscovery()` now really turns discovery on and off ([#9](https://github.com/FBSeletronica/ESPNowProtocol/issues/9))
* a lost ACK no longer delivers the same packet to `onReceive()` twice ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* ignore malformed frames, whose payload length could overflow a buffer in the sketch ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* accept an ACK only from the node the packet was sent to, and no longer miss a fast one ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* protect the state shared by `loop()` and the Wi-Fi task ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* a packet to an offline node no longer holds up the queue ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* any frame received from a known peer keeps it online ([#12](https://github.com/FBSeletronica/ESPNowProtocol/pull/12))
* `network_monitor` example lists every known peer, not only ids 0 to 9 ([#13](https://github.com/FBSeletronica/ESPNowProtocol/pull/13))


## [1.2.1](https://github.com/FBSeletronica/ESPNowProtocol/compare/v1.2.0...v1.2.1) (2026-05-13)


### Bug Fixes

* remove Serial output from library internals — libraries must not write to Serial directly
* `begin()`, `addPeer()` and `sendReliable()` now return `bool` so callers can detect failures
* fix hardcoded peer limit in `network_monitor` example to use `ENP_MAX_PEERS`
* fix Arduino Lint CI to use `--library-manager update` flag


## [1.2.0](https://github.com/FBSeletronica/ESPNowProtocol/compare/v1.1.0...v1.2.0) (2026-04-14)


### Features

* add CI workflow for Arduino and update README badge ([38f9387](https://github.com/FBSeletronica/ESPNowProtocol/commit/38f93872f104a74816c78444bcc763a761f5824d))
* add GitHub Actions workflow for Arduino Lint ([8d6247e](https://github.com/FBSeletronica/ESPNowProtocol/commit/8d6247e1b879fbff6d336aab4918a583543e44c0))
* add release workflow and configuration for automated versioning ([7a58e5b](https://github.com/FBSeletronica/ESPNowProtocol/commit/7a58e5bc1a3b9c0b03d5eb742302a8171da5de0e))
* enhance examples with RSSI and link quality metrics; update documentation and comments for clarity ([8279f1c](https://github.com/FBSeletronica/ESPNowProtocol/commit/8279f1cd4697496c07980e3be91056bee1311e45))
* test release pipeline again ([23809e0](https://github.com/FBSeletronica/ESPNowProtocol/commit/23809e080987e301b4a1458d54b0fad6019d0229))
* update CI workflow for Arduino and add badge to README ([4089f9a](https://github.com/FBSeletronica/ESPNowProtocol/commit/4089f9a46dfeb4694935f884ad6b0eb3a6b96179))


### Bug Fixes

* update library.properties to include correct URL for the repository ([4e49114](https://github.com/FBSeletronica/ESPNowProtocol/commit/4e491147417f4f224f643ddb7338309e74ff0e3a))
