# Contributing

Contributions are welcome! This project follows a simple and reliable workflow to ensure code quality and consistency.

---

## Workflow Overview

1. Fork the repository
2. Create a new branch from `main`
3. Make your changes
4. Open a Pull Request

---

## Development Setup

1. Clone your fork, replacing `<your-username>`:

```
git clone https://github.com/<your-username>/ESPNowProtocol.git
cd ESPNowProtocol
```

2. Make sure you have:

* [Arduino CLI](https://arduino.github.io/arduino-cli/latest/installation/)
* [Arduino Lint](https://arduino.github.io/arduino-lint/latest/installation/)
* The ESP32 core:

```
arduino-cli core install esp32:esp32 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

---

## Testing

Before submitting a Pull Request:

* Ensure all examples compile:

```
for d in examples/*; do arduino-cli compile --library . --fqbn esp32:esp32:esp32 "$d" || break; done
```

* Run the library tests. They run on your computer with a simulated ESP-NOW and need only `g++`, no board:

```
./extras/test/run.sh
```

* Run Arduino Lint:

```
arduino-lint --compliance strict --library-manager update
```

---

## CI Behavior

This project uses GitHub Actions for validation:

* **Lint** and **Test** run on every commit
* **Build** compiles all examples for the ESP32, S2, S3, C3 and C6 with cores 2.x, 3.x and the latest one. It runs:

  * On all Pull Requests
  * On commits containing `[build]` or `[ci]`

To force a full build:

```
git commit -m "fix: adjust protocol [build]"
```

---

## Commit Convention

This project uses **Conventional Commits**:

```
feat: add new feature
fix: resolve bug
docs: update documentation
chore: maintenance tasks
```

Only `feat` and `fix` should represent changes that may affect a release.

---

## Pull Request Guidelines

* Keep PRs small and focused
* Do not include unrelated changes
* Ensure CI passes before requesting review
* Update the README, `keywords.txt` and the comments in `ESPNowProtocol.h` when the API changes

---

## Releases

Releases are managed by the project maintainer.

Contributors do **not** need to create tags or releases.

The process is described in the [Release Checklist](./RELEASE_CHECKLIST.md).

---

## Questions

If you have any questions, feel free to open an issue.

---

Thank you for contributing!
