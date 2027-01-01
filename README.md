# KidNet

Offline-first educational desktop app for Linux (also builds on macOS with Homebrew dependencies).

## Goals
- Low RAM usage (priority)
- Offline-first
- Linux-first
- Support VPK, Pre-K, Kindergarten, grades 1–5, and grades 6–8
- Local profiles
- Clean, friendly, accessible interface

## Native C application (primary)

KidNet is a native C17 + GTK 4 application. It opens as a kid-friendly desktop app, stores data locally in SQLite/JSON, loads lesson templates from JSON files, and runs without a network service.

### Dependencies

- C compiler with C17 support (`cc`/`clang`/`gcc`)
- GTK 4 development files (`gtk4`, GTK 4.10+ recommended for native file/alert dialogs)
- SQLite3 development files
- `pkg-config`
- `make`

macOS (Homebrew):

```sh
brew install gtk4 sqlite pkg-config
```

Debian/Ubuntu:

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libsqlite3-dev
```

### Build

```sh
make
```

This produces `build/kidnet`.

### Run

```sh
make run
# or
./build/kidnet
```

Options:

```text
--data-dir PATH     Local data directory (default: $XDG_DATA_HOME/you-support-sotoa or ~/.local/share/you-support-sotoa)
--content-dir PATH  Directory containing lesson template JSON files (default: ./content_samples)
--windowed          Open in a normal 1180x780 window instead of full screen
-h, --help          Show this help message
```

Environment overrides:

- `KIDNET_DATA_DIR`
- `KIDNET_CONTENT_DIR`
- `XDG_DATA_HOME` (used for the default data location when `KIDNET_DATA_DIR` / `--data-dir` is not set)

The first launch shows setup and asks for a learner name/grade band. Local data is stored in:

- `<data-dir>/data.sqlite3` (profiles, progress, parent controls/activity)
- `<data-dir>/settings.json` (system/app settings)

### Tests

```sh
make test
make test-sanitizer
make test-ui-smoke
```

- `make test` runs the C unit/integration tests (`build/kidnet-tests`).
- `make test-sanitizer` builds and runs core tests with AddressSanitizer + UndefinedBehaviorSanitizer.
- `make test-ui-smoke` builds and runs an automated GTK UI smoke test (opens a window briefly).

A small build helper script is also available:

```sh
./compile.py --all
```

## Feature summary

- **Home:** learner greeting, original sky/banner artwork (`frontend/assets/kidnet-cd-world.svg`) with fallback color, navigation tiles, completed-lesson count.
- **Lessons:** filter by grade band and subject, open lesson quizzes from validated JSON templates, answer checks with explanations, progress saved per learner.
- **Profiles:** create/select/edit/delete local learner profiles.
- **Grown-ups:** daily screen-time policy and recent local activity summary.
- **Games:** game registry/manager API is implemented and tested; UI shows available registered games (none registered by default in this build).
- **Settings:** local audio enable toggle, large-text/reduced-motion preferences, per-learner large-text preference, local music file selection/play/stop (system player), HTTP lesson JSON import.

## C implementation notes / differences

- Native GTK 4 UI in C (no web UI, no embedded browser).
- Networking is HTTP/1.1 GET only (no HTTPS/TLS in the built-in client). Settings URL import is synchronous by design; invalid/remote failures are reported in the UI.
- Audio playback uses external local players via `fork`/`exec` (no shell): `afplay` on macOS, `paplay`/`aplay` on Linux.
- Content loading is tolerant: invalid lesson files are skipped with a warning; valid files still load.
- Template validation enforces `filename stem == template_id`.
- Internal fixed-capacity limits are enforced for safety (profiles, attempts/activity rows, content counts, etc.).
- Timestamps are stored as UTC ISO-8601 strings (`YYYY-MM-DDTHH:MM:SS+00:00`) for consistent SQLite comparisons.

## Module map

- `src/main.c` — CLI args, path resolution, app startup.
- `src/ui.c` / `src/ui.h` — GTK 4 UI, navigation, dialogs, lesson flow.
- `src/db.c` / `src/db.h` — SQLite open/init/schema helpers.
- `src/profile.c` / `src/profile.h` — local profiles.
- `src/progress.c` / `src/progress.h` — lesson attempts/completion.
- `src/parent.c` / `src/parent.h` — screen-time policy/activity/status.
- `src/settings.c` / `src/settings.h` — JSON settings load/save.
- `src/content.c` / `src/content.h` — lesson JSON validation/loading.
- `src/net.c` / `src/net.h` — minimal HTTP GET client.
- `src/audio.c` / `src/audio.h` — local audio playback process control.
- `src/games.c` / `src/games.h` — game registry/manager.
- `src/util.c` / `src/util.h` — shared utilities, JSON/path/file helpers.
- `tests_c/test_kidnet.c` — C tests.
- `tests_c/ui_smoke.c` — automated GTK UI smoke test.

## Retained assets/content

- `content_samples/` — lesson JSON templates used by default.
- `frontend/assets/` — original artwork used by the native app.

## C17 prototype

The separate Nuklear/GLFW prototype remains under `prototypes/c17/` and is independent from the GTK app build.
