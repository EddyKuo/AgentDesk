# Making a release

## 1. Build and test

```bat
scripts\build.cmd msvc-x64-release all
```

A fresh clone needs the bundled ConPTY first; see "Building from source" in the README. Every test must pass. Note that `build.cmd` ends any `agent-ui` and `agent-host` running from `build\msvc-x64-release\`, together with their terminals.

## 2. Package

```bat
build\msvc-x64-release\tools\agentdesk_package.exe --version 0.4.0
```

This writes two files to `dist\`:

- `AgentDesk-<version>-win-x64.zip`: the three executables, `conpty\` (the bundled ConPTY), data folders, example mods, the mod SDK, `LICENSE`, `THIRD_PARTY_NOTICES.md` and `docs\`.
- `AgentDesk-<version>-win-x64-symbols.zip`: the PDBs. Keep it to read crash reports (`%LOCALAPPDATA%\AgentDesk\ui-crash.txt`); it does not need to be published.

Then smoke-test the zip in a clean folder, with an isolated pipe and data folder (`vt_probe` plays a fake agent that reports its state):

```bat
build\msvc-x64-release\tools\qa\smoke_zip.exe --zip dist\AgentDesk-0.4.0-win-x64.zip --probe build\msvc-x64-release\tools\vt_probe.exe
```

`--version` defaults to 0.1.0, so always pass it.

## 2b. macOS package

```sh
scripts/package_macos.sh            # Release build, then dist/AgentDesk-<version>-macos-arm64.zip
scripts/package_macos.sh --sign "Developer ID Application: <name>"   # with a Developer ID
```

The zip holds `AgentDesk-<version>-macos-arm64/AgentDesk.app` (the layout the updater unpacks): the three programs in `Contents/MacOS`, and fonts, sounds, programs, themes, example mods, the mod SDK, `LICENSE`, `THIRD_PARTY_NOTICES.md` and `docs/` in `Contents/Resources`. Without `--sign` it is signed ad hoc. Notarization (`xcrun notarytool`) needs an Apple Developer account and is not scripted yet (design doc 12.3, OQ-11). The update manifest's macOS target is `darwin-aarch64`.

Smoke-test it like the Windows zip: unzip into a clean folder and run `AgentDesk.app/Contents/MacOS/agent-ui --pipe smoke --start zsh --exit-after-ms 5000 --screenshot shot.png` with `AGENTDESK_DATA_DIR` pointing at an empty folder.

## 3. Publish on GitHub

Steps 1 and 2 are for checking a release locally; publishing is done by `.github/workflows/release.yml`:

1. Make sure `project(... VERSION x.y.z)` in `CMakeLists.txt` (and `version` in `vcpkg.json`) is the version to release; the workflow stops if the tag says otherwise.
2. Add a section for the version to `docs/compatibility.md` (design doc 10.3: every release records the environment, the agent CLI versions and the test results). Write "not verified" for anything that was not tested on this version rather than carrying an older result forward. Fill in the CI test counts once the workflow has run.
3. Tag the commit on `main` and push the tag: `git tag v<version>` and `git push origin v<version>`, for example `v0.4.0`.
4. The workflow builds and tests the Release preset on Windows and macOS, packages both zips, smoke-tests the Windows zip, and creates the GitHub Release with `AgentDesk-<version>-win-x64.zip`, `AgentDesk-<version>-macos-arm64.zip`, `latest.json` (what installed copies update from), the SHA-256 of both zips and the generated change list. The release is a regular release marked Latest, so the repository page and `releases/latest` lead to its downloads, and the notes start with direct download links. The Windows symbols zip stays in the run's artifacts (`package-windows`).

If a run fails before publishing, fix it and run the workflow again by hand (Actions, Release, "Run workflow", with the existing tag). If the release already exists, delete it first (`gh release delete v<version>`), or the last step fails.

## Code signing and SmartScreen

The executables are not signed. Windows SmartScreen therefore shows "Windows protected your PC" on first run until the download builds reputation; the README tells people how to continue. Signing removes the warning and needs a code-signing certificate (for example Azure Trusted Signing, or an OV/EV certificate from a certificate authority). When there is one, sign `agent-ui.exe`, `agent-host.exe`, `agentctl.exe` and the example `mod.dll` files with `signtool sign /fd SHA256 /tr <timestamp-url> /td SHA256` before packaging.

## How installed copies update

An unpacked zip or `AgentDesk.app` reads `https://github.com/EddyKuo/AgentDesk/releases/latest/download/latest.json` 10 seconds after it starts and then every hour, and downloads the zip it names. GitHub leads that address to the release marked Latest, so:

- the workflow must have attached `latest.json` (`scripts/release_manifest.sh` writes it); without it every check fails and nothing is updated;
- marking an older release as Latest, or publishing a pre-release, offers nobody anything: only a version newer than the running one is taken;
- to withdraw a bad release, delete it or mark it as a pre-release. Copies that already updated stay on it until a newer version is out.

Versions up to 0.4.2 don't know this address; people update to the first version after them by hand. Builds from source never update themselves. A fork sets its own address with `-DAGENTDESK_RELEASE_MANIFEST_URL=...`, or an empty one for none.

The SHA-256 comes from the same release as the zip: it catches a damaged download, not a release someone else published. Protect the GitHub account and the `v*` tags accordingly.

### Your own update server

`AGENTDESK_RELEASES_URL` replaces GitHub with a static folder, where agent-host can also be released on its own:

```
<AGENTDESK_RELEASES_URL>/app/latest.json     the newest AgentDesk
<AGENTDESK_RELEASES_URL>/core/latest.json    the newest agent-host
```

Both files have the shape of the release's `latest.json`:

```json
{
  "version": "0.3.0",
  "targets": {
    "windows-x86_64": {
      "url": "https://github.com/<owner>/AgentDesk/releases/download/v0.3.0/AgentDesk-0.4.0-win-x64.zip",
      "sha256": "<sha256 of that zip>"
    },
    "darwin-aarch64": {
      "url": "https://github.com/<owner>/AgentDesk/releases/download/v0.3.0/AgentDesk-0.3.0-macos-arm64.zip",
      "sha256": "<sha256 of that zip>"
    }
  }
}
```

People choose how updates arrive in Settings › Updates: automatic, notify only or off. A package manager that updates AgentDesk itself should set `AGENTDESK_NO_UPDATE=1` for the app, which turns checks, downloads and agent-host updates off.

When the manifest is read over https, `url` must be https too.

## Telemetry

Usage statistics are off unless `AGENTDESK_TELEMETRY_URL` is set; the public build sends nothing.
