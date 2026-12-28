# KidNet native Qt application

The primary KidNet interface is a native PySide6/Qt Widgets application. Its big-screen navigation is paired with original early-2000s CD-software color: glossy orange, aqua, lime, and purple controls, playful framing, and original sky/disc artwork. The MiddleTV project is used only as a broad interaction reference; no source files, logos, or artwork are loaded from it.

## Run

From the repository root:

```sh
python3 -m pip install -r requirements.txt
python3 main.py
```

The app opens full screen by default. Use `python3 main.py --windowed` for a desktop window. `--data-dir PATH` selects the local data directory and `--content-dir PATH` selects JSON lesson templates. Without overrides, data uses the existing XDG data path and lesson templates come from `content_samples/`.

The first run displays setup and creates a local learner profile. Profiles, per-profile settings, lesson attempts, and parent-control records use the existing backend SQLite services; system settings remain in the existing JSON settings file.

## Current native screens

- **Home:** learner greeting, original sky artwork, navigation tiles, and completed-lesson count.
- **Lessons:** filters by grade band and subject; each lesson is loaded from the existing validated JSON templates. Quiz scores, explanations, attempts, and completion persist through `ProgressTracker`.
- **Profiles:** create, select, update, and delete local learner profiles.
- **Grown-ups:** configure daily screen-time policy and view coarse activity events.
- **Games:** reports registered metadata; no game implementation is included in the repository.
- **Settings:** persist global and learner-specific display preferences and play a user-selected local audio file through Qt Multimedia. No music or sound effects are bundled.

Navigation works with focusable controls, Tab/Enter, directional keys, and Escape/Back. Qt Multimedia audio is opt-in. The existing static web app, its assets, and its content files remain in the repository as a separate retained frontend.

## Tests

Run the backend and native UI tests without using the default application data directory:

```sh
PYTHONDONTWRITEBYTECODE=1 QT_QPA_PLATFORM=offscreen python3 -m unittest discover -s tests -v
```

The Qt integration tests use temporary data directories and do not start a server or install system services.
