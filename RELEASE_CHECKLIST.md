# Release Checklist

For the maintainer. The Arduino Library Manager publishes a new version when it finds
a new Git tag: no other submission is needed. The examples below use version `1.6.0`.

## 1. Check that `main` is ready

* [ ] Everything planned for this version is merged into `main`
* [ ] CI is passing (lint, test and build)
* [ ] Library changes were tested on real boards (ESP32, S3, C3 and C6; S2 if available)

## 2. Choose the version

Follow Semantic Versioning. The version must be higher than the previous one.

* **Patch** (`1.5.0 → 1.5.1`): bug fixes
* **Minor** (`1.5.0 → 1.6.0`): new features
* **Major** (`1.5.0 → 2.0.0`): changes that break existing sketches

## 3. Open the release Pull Request

* [ ] Update the version in `library.properties`:

```
version=1.6.0
```

* [ ] Add the version to `CHANGELOG.md`, with behavior changes first
* [ ] Check that the README and the examples describe the new features
* [ ] Run Arduino Lint, with no errors:

```bash
arduino-lint --compliance strict --library-manager update
```

* [ ] Commit as `chore: bump version to 1.6.0 and update CHANGELOG`
* [ ] Merge the Pull Request after CI passes

## 4. Create the tag and the GitHub release

The tag is `v` plus the version in `library.properties`. Create it on `main`, only after
the release Pull Request is merged:

```bash
git checkout main
git pull
git tag v1.6.0
git push origin v1.6.0
```

* [ ] [Create the GitHub release](https://github.com/FBSeletronica/ESPNowProtocol/releases/new) from this tag, with the title `v1.6.0` and the CHANGELOG text

You can also create the tag in the GitHub release page, instead of using the commands.

## 5. Check the Arduino Library Manager

The indexer looks for new tags every hour, and the new version can take a few hours to
appear in the Arduino IDE.

* [ ] The new version is in the [indexer log](http://downloads.arduino.cc/libraries/logs/github.com/FBSeletronica/ESPNowProtocol/), with no errors

A tag that fails the checks is not published. Fix the problem and release a new version.
