# ESPNowProtocol

Arduino library for ESP32: messages between boards over ESP-NOW, with node ids, ACK and
retry, peer discovery and online/offline status. The API is documented in
`src/ESPNowProtocol.h` and `README.md`.

## Commands

Run from the repository root.

```bash
# Library tests: simulated ESP-NOW, need only g++, no board
./extras/test/run.sh

# Compile one example with the code of this folder
arduino-cli compile --library . --warnings all --fqbn esp32:esp32:esp32 examples/basic_sender

# Compile all examples
for d in examples/*; do arduino-cli compile --library . --warnings all --fqbn esp32:esp32:esp32 "$d" || break; done

# Find the port, upload what was compiled, and read the serial output
arduino-cli board list
arduino-cli compile --library . --fqbn <fqbn> --upload -p <port> examples/basic_receiver
arduino-cli monitor -p <port> -c baudrate=115200

arduino-lint --compliance strict --library-manager update
```

CI compiles every example with cores 2.0.17, 3.3.12 and the latest one. Run the library
tests and compile for at least one board before each commit that changes code.

## Boards

| Board | FQBN | Node id on the test bench |
| --- | --- | --- |
| ESP32-C6 (core 3.x or later) | `esp32:esp32:esp32c6` | 2 |
| ESP32-S3 | `esp32:esp32:esp32s3` | 3 |
| ESP32 | `esp32:esp32:esp32` | 4 |
| ESP32-C3 | `esp32:esp32:esp32c3` | 5 |
| ESP32-S2 | `esp32:esp32:esp32s2` | 6 |

The node ids are the ones the maintainer's boards use in tests. The examples set their own
id: do not commit these ids to them.

- If a board uses the native USB port of the chip, add `:CDCOnBoot=cdc` to the FQBN.
  Otherwise, `Serial` prints nothing there. The S2 of the test bench has a USB converter
  and does not need it.
- Ports change when boards are reconnected. Confirm which chip is on a port before
  uploading.
- Test library changes on all the boards connected, including the classic ESP32. Focus on
  what the change can break, without repeating equivalent cases.
- On a USB hub, the classic ESP32 can restart once (brownout) when Wi-Fi starts. This
  happens with any firmware: it is not a library bug.
- The USB converter of the S2 can hang. Reconnecting the cable fixes it.
- Right after `begin()`, `WiFi.macAddress()` can return zeros. Wait before reading it, as
  `basic_receiver` does.

## Rules for the code

- **Keep the packet format compatible.** Boards with older versions must keep working. Do
  not change the layout of `enp_packet_t`. A new format needs a new message type, which
  older versions ignore, as `ENP_MSG_DATA_LARGE` does.
- **Keep existing sketches working.** Behavior that could break them must be opt-in, as
  `enableLargeMessages(true)` is.
- **Support cores 2.x, 3.x and 4.x.** The ESP-NOW receive callback is different in ESP-IDF
  4.4 and 5: see `ENP_HAS_RECV_INFO`. The tests build with both.
- **`loop()` and the ESP-NOW receive callback run in different tasks.** Protect shared
  state with `stateMux`. Never call ESP-NOW or a user callback while holding it. Methods
  ending in `Locked` expect it to be held already.
- `onReceive()` and `onCollision()` callbacks run in the ESP-NOW receive context.
  `onDelivery()` and `onPeerStatus()` callbacks run inside `loop()`.
- Never trust the length of a received frame: validate it in `parseFrame()`.
- The library never writes to `Serial`.
- Examples must keep calling `protocol.loop()`: no `delay()` inside `loop()`.

A new feature or fix comes with tests in `extras/test/test_protocol.cpp`. When the API
changes, also update the README, `keywords.txt` and the comments in `ESPNowProtocol.h`.

## Commits and pull requests

- Code, comments, documentation, commits and pull requests are in English.
- Never commit to `main`: use a branch and a pull request, filling in
  `.github/PULL_REQUEST_TEMPLATE.md`. Check a box only for what was really done.
- Use Conventional Commits (`feat:`, `fix:`, `docs:`, `chore:`), as in `CONTRIBUTING.md`.
- The only author is the person who runs the session, as set in their Git configuration.
  Do not add `Co-Authored-By`, "Generated with Claude Code", session links or any other
  AI signature to commits or pull requests.
- Do not change the version in `library.properties` in a feature or fix. Releases have
  their own pull request: follow `RELEASE_CHECKLIST.md`. A tag publishes the version to the
  Arduino Library Manager, so create one only when the maintainer asks.
