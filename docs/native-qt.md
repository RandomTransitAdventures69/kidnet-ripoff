# Native app behavior (C17/GTK 4)

The primary KidNet interface is the native C17 + GTK 4 desktop application.

## Run

```sh
make
./build/kidnet
```

Useful options:

- `--windowed` — open a normal window instead of full screen
- `--data-dir PATH` — use a specific local data directory
- `--content-dir PATH` — load lesson templates from a specific directory

## UI behavior

- First run shows onboarding and creates a local learner profile.
- Navigation is available through sidebar buttons and keyboard focus.
- Escape/Back returns to Home (or to Lessons when viewing a quiz).
- Large-text and reduced-motion preferences are supported.
- Local audio playback is opt-in and uses system audio players.

## Tests

```sh
make test
make test-sanitizer
make test-ui-smoke
```

The UI smoke test is automated and uses a temporary data directory.
