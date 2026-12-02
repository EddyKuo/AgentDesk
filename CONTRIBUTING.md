# Contributing to AgentDesk

AgentDesk is a C++20 desktop app for Windows 11 x64 and macOS (Apple Silicon). This page is for people who want to build it, change it or send a pull request. Most design documents, records and test reports are written in Traditional Chinese; code, comments, commit messages and this page are in English.

## What to read first

1. [README.md](README.md): what AgentDesk is, install, build, repository layout.
2. [docs/design/design-concept.md](docs/design/design-concept.md): the design concept, written for new developers.
3. [docs/design/AgentDesk_Design.md](docs/design/AgentDesk_Design.md): **the single authoritative design**. Architecture, protocol, host, UI, platform differences, acceptance matrix, decisions (ADR-NN, chapter 11) and open questions (12.3). If code and design disagree, raise it; design changes go into this file with a row in its version table.
4. [contracts/approved/PRD.md](contracts/approved/PRD.md): requirements and acceptance criteria. Requirement changes bump its version.
5. [docs/research/herdr-app/code-map.md](docs/research/herdr-app/code-map.md): the interface and behaviour are ported from [herdr-app](https://github.com/herdrdev/herdr-app). This map says which herdr-app source each part of AgentDesk follows. When behaviour is unclear, check the herdr-app source.

Also useful: [docs/design/platform-abstraction.md](docs/design/platform-abstraction.md) (the platform layer), [docs/design/i18n-plan.md](docs/design/i18n-plan.md) (interface languages), [docs/mods.md](docs/mods.md) (the mod API).

## Building

### Windows

Tools: Visual Studio 2022 Build Tools (MSVC, Windows SDK 10.0.26100.0), CMake 3.25 or later, Ninja, vcpkg in manifest mode (triplet `x64-windows-static-md`) and Git for Windows. The checked-in configuration expects vcpkg at `C:\vcpkg`.

`scripts\build.cmd` enters the VS 2022 x64 environment, sets `VCPKG_ROOT` and English compiler messages, then runs the CMake presets:

```bat
scripts\build.cmd msvc-x64-debug all          :: configure + build + ctest
scripts\build.cmd msvc-x64-debug build        :: build only (preset already configured)
scripts\build.cmd msvc-x64-release configure  :: a new preset needs configure first
```

A fresh clone needs the bundled ConPTY: build once, run `build\msvc-x64-debug\tools\fetch_conpty.exe` (it downloads a pinned version and checks its hashes), then configure again. Without it Claude Code reports no status, because the ConPTY built into Windows drops the status reply.

Before building, `build.cmd` ends any `agent-ui` and `agent-host` started from that build folder (they lock the executables and `conpty.dll`; their terminals end too). Set `AGENTDESK_KEEP_HOST=1` to skip this.

### macOS

Tools: Xcode Command Line Tools, CMake 3.25 or later, Ninja, and vcpkg cloned to `~/vcpkg` and bootstrapped. The presets use the overlay triplet `cmake/triplets/arm64-osx-agentdesk.cmake` (minimum macOS 13).

```sh
scripts/build.sh clang-macos-arm64-debug all     # configure + build + ctest
scripts/build.sh clang-macos-arm64-debug build
scripts/package_macos.sh                         # Release build, AgentDesk.app and dist/*.zip
```

## Tests

GoogleTest through ctest. Labels: `unit` (both platforms), `windows_integration` (Windows), `posix_integration` (macOS).

```sh
ctest --test-dir build/<preset> -L unit
build/<preset>/tests/unit_tests --gtest_filter='VtEngine.*'
build\msvc-x64-debug\tests\win_integration_tests.exe --gtest_filter=Session.*
```

- Fixtures in `tests/fixtures/bytes` are raw byte files, regenerated with `build\<preset>\tools\make_fixtures.exe` (Windows).
- Bug fixes come with a test that fails without the fix.
- When you run the tests inside an AgentDesk terminal, unset `AGENTDESK_SESSION_ID`, `AGENTDESK_PIPE` and `AGENTDESK_CTL` first; otherwise host tests treat that session as their parent.
- Don't script repeated starts and forced kills of a real Claude Code: it takes that as a renderer failure and turns its full-screen mode off. Check rendering with `vt_probe` or a shell instead.

## Developer tools

In `build/<preset>/tools/` (most are Windows only; `vt_probe` builds on both):

| Tool | Use |
|---|---|
| `vt_probe query\|report\|echo\|flood\|counter\|size\|crash` | A fake agent for tests (reports state with OSC 7501) |
| `pty_run [--send-after MS TEXT]... -- <program>` | Runs a program under the bundled ConPTY without UI; prints the screen and the OSC 7501 timeline as JSON |
| `session_bench --probe <vt_probe>` | Throughput, latency and lifecycle leak measurements (meaningful in Release) |
| `soak --probe <vt_probe> --host <agent-host> [--minutes N]` | Long-running host stability (handles, threads, memory) |
| `qa\*.exe`, `qa\screenshot_ui.exe`, `qa\smoke_zip.exe` | QA scenarios, rendering screenshots, release zip smoke test |
| `agentdesk_package.exe` | Builds the release zip (after a Release build) |

`agent-ui` takes `--pipe NAME`, `--start "<profile>"`, `--exit-after-ms N` and `--report file.json` for automated checks; on macOS also `--screenshot out.png`. `AGENTDESK_DATA_DIR` points it at an isolated data folder.

## Architecture rules

Three programs: `agent-ui`, `agent-host` (background) and `agentctl` (CLI). The UI and the CLI are both clients of the host over a local channel (Named Pipe on Windows, Unix socket on macOS). Before changing a feature, decide whether it belongs to the host or the UI. The full list is in the design document; the ones that are easy to break:

- **The host owns all running state**: pty, child processes, terminal engine, history. The UI only draws snapshots and updates; `ui::TerminalSource` is the seam.
- The host parses every byte from the terminal, in order. Only screen updates sent to the UI may be merged or dropped (then `needs_snapshot` is set).
- Process state and agent state are separate fields. Running is not Working, silence is not Done; without a trusted source the agent state is Unknown.
- Agent state comes only from structured reports: OSC 7501, or `agentctl report-state` / `agentctl hook`. Never infer it from screen text.
- The host answers `OSC 7501 ; ?` before the DA1 reply.
- A new host marks old Running records as Lost; it never adopts a process by an old PID.
- Attach takes the snapshot at seq S and subscribes in the session actor, then sends only updates after S.
- One input controller per session; only it sets the terminal size.
- Executable and argv are stored separately; prompts are never pasted into a shell string.
- Terminal output never triggers commands or writes the clipboard (no OSC 52 handler).

Session threading (`libs/host/src/session.cpp`): a reader thread, an actor thread (the only one that touches the terminal engine) and a writer thread. Past 8 MiB of queued output the reader pauses (back-pressure, nothing dropped).

## Cross-platform rules

- One source tree serves both platforms, separated at build time. Shared `.cpp` files have no `#ifdef _WIN32` or other platform `#if`.
- What differs sits behind a small internal interface (`*_os.hpp`, for example `libs/host/src/host_os.hpp`, `apps/desktop/desktop_os.hpp`), implemented in `*_win.cpp` / `win/` and `*_posix.cpp` / `macos/`. Each folder's CMakeLists picks the files.
- System services (pty, processes, local streams, folders, hashing, dynamic libraries, text conversion) go through `libs/platform/include`.
- The `PlatformBoundaries` ctest fails when a shared file includes a system header or tests the platform with `#if`.
- A path that may belong to another machine (remote hosts) goes through `ui::path_text`; don't swap `/` and `\` yourself.
- If you only have one platform, CI builds and tests the other on your pull request.

## Code style

- C++20. Formatting and static analysis follow `.clang-format` and `.clang-tidy`: functions, methods and variables `snake_case`, types `CamelCase`, private members end in `_`, constants start with `k`.
- Warnings are errors: `/W4 /permissive- /WX` on MSVC, `-Wall -Wextra -Wpedantic -Werror` on clang.
- Comments are in English and explain why: reasons, non-obvious limits, units. Don't restate the code or cite herdr-app line numbers (the code map does that).
- Files that port herdr-app code start with `// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.` This line is a license requirement; keep it.
- New UI uses the shared design tokens (`tok::` in `apps/desktop/ui_tokens.hpp`) for spacing, type sizes, shadows and motion, not hand-written pixel numbers.
- New dependencies come from vcpkg or as vendored source under `third_party/` with a `README.agentdesk.md` (source, version, hash, license). The license must be compatible with MIT.

## Interface text (i18n)

Every UI string goes through `tr()` (or `trl`, `trf`, `trn`) with a key in `libs/ui/i18n/strings.csv`, with all four languages filled in: `en`, `zh-TW`, `zh-CN`, `ja`.

- Write keys as literals in the source; never build a key at run time. The `I18nKeys` ctest checks that every key used exists and every key in the table is used.
- Reuse the existing key when the English text is the same (`I18nTable.EnglishTextIsNotRepeated`).
- `zh-TW` uses Taiwan usage and full-width punctuation.

## Git workflow

- Don't develop on `main`. Branch as `feature/sprint-N/<topic>` (or `fix/<topic>`, `docs/<topic>`) and open a pull request.
- Commit messages follow [Conventional Commits](https://www.conventionalcommits.org/): `feat(ui): ...`, `fix(host): ...`, `docs: ...`.
- CI (`.github/workflows/ci.yml`) builds and tests Debug and Release on Windows and macOS. It must pass before merging.

## Documentation

When behaviour changes, update the documents that describe it in the same pull request:

- [docs/manual/README.md](docs/manual/README.md) and [docs/user-guide.md](docs/user-guide.md) for anything a user sees.
- [docs/design/AgentDesk_Design.md](docs/design/AgentDesk_Design.md), with a row in its version table.
- [docs/release.md](docs/release.md) when the release process changes; [docs/compatibility.md](docs/compatibility.md) for every release.
- [docs/mods.md](docs/mods.md) and [docs/integrations/agent-hooks.md](docs/integrations/agent-hooks.md) when the mod API or `agentctl hook` changes.

Chinese documents use Traditional Chinese with Taiwan usage and full-width punctuation. Requirements that are unclear go into the design document's open questions (12.3) instead of being decided in code.

## Releases

See [docs/release.md](docs/release.md): versioning, packaging on both platforms, the release workflow and update manifests.

## License

AgentDesk is MIT-licensed ([LICENSE](LICENSE)); contributions are accepted under the same license. The interface and behaviour are ported from herdr-app (Apache-2.0): its license is in [third_party/herdr/LICENSE](third_party/herdr/LICENSE), and the release's `THIRD_PARTY_NOTICES.md` lists it with every other bundled component. Keep that attribution when you port more of it.
