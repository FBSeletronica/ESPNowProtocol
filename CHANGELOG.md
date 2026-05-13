# Changelog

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
