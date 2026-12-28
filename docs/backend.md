# Backend

The backend is an offline-first Python package in `backend/`. It uses only the Python standard library and does not implement a GUI, REST server, or games. The existing frontend is unchanged.

## Run and test

Requires Python 3.10 or newer.

```sh
python3 -m unittest discover -s tests -v
python3 -m backend --data-dir ./local-data init
python3 -m backend --data-dir ./local-data profile add "Learner" --grade-band "Grade 1"
python3 -m backend --data-dir ./local-data profile list
python3 -m backend --data-dir ./local-data content validate content_samples/counting.json
python3 -m backend --data-dir ./local-data progress record PROFILE_ID count-to-three --score 1 --max-score 1
python3 -m backend --data-dir ./local-data progress list PROFILE_ID
python3 -m backend --data-dir ./local-data parent policy PROFILE_ID --limit-minutes 45
python3 -m backend --data-dir ./local-data parent activity PROFILE_ID lesson_completed --duration-seconds 300
python3 -m backend --data-dir ./local-data parent status PROFILE_ID
python3 -m backend --data-dir ./local-data settings system-set language '"en"'
python3 -m backend --data-dir ./local-data game list
```

The default application data directory is `$XDG_DATA_HOME/you-support-sotoa`, falling back to `~/.local/share/you-support-sotoa`. `--data-dir` must precede the subcommand. CLI errors return status 2 and write a message to stderr.

## Modules and interfaces

- `backend.core`: `AppConfig` resolves paths and log level; `Application` initializes/closes local storage and exposes its database only while started; `configure_logging` sets up standard-library logging; shared errors live in `errors.py`.
- `backend.storage`: short-lived SQLite connections with foreign-key enforcement and transactional cleanup.
- `backend.profiles.ProfileManager`: create, get, list, update, and delete local profiles with preferences and configured grade bands.
- `backend.content.templates`: `validate_template(data)` validates an in-memory JSON object; `ContentStore.load_template(template_id)` reads only the requested `<content-dir>/<template_id>.json`.
- `backend.progress.ProgressTracker`: persist attempts/scores and list completed lesson IDs for a profile.
- `backend.settings.SettingsStore`: atomic JSON-backed system settings and SQLite-backed profile-specific settings.
- `backend.dealerfuckingsucksaswacs.ParentControls`: set/get daily screen-time policies, store coarse activity events, evaluate daily time, and synchronously publish events through `EventBus`.
- `backend.games`: register metadata and optional launch adapters; `GameManager` exposes launch/close methods without providing game implementations.
- `backend.cli`: command-line entry point, also available as `python3 -m backend`.

All data is local. Parental activity events are limited to an allowlist of activity types, duration, profile ID, and timestamp; no browsing, keystroke, message, or screen content is collected. Event subscribers run synchronously in the caller and no background threads are started.

## Lesson template JSON

See `content_samples/counting.json` for a complete sample. Each template file has:

```json
{
  "schema_version": 1,
  "template_id": "counting",
  "grade_band": "VPK",
  "subject": "Mathematics",
  "title": "Early counting",
  "lessons": [
    {
      "id": "count-to-three",
      "title": "Count to three",
      "difficulty": "easy",
      "metadata": {},
      "questions": [
        {
          "id": "stars-1",
          "prompt": "How many stars are there?",
          "answers": ["2", "3"],
          "correct_answer": "3",
          "explanation": "Count each star."
        }
      ]
    }
  ]
}
```

`schema_version` must be `1`; `template_id` is restricted to letters, digits, underscores, and hyphens. Supported grade bands are `VPK`, `Pre-K`, `Kindergarten`, `Grade 1` through `Grade 5`, and `Grades 6-8`. Subject is a non-empty string. Lessons and questions must be non-empty arrays with unique IDs in their scope. Difficulty is `easy`, `medium`, or `hard`; answers require at least two non-empty strings, and the correct answer must exactly match one of them. Lesson metadata is an optional JSON object.

## Persistence

SQLite is created at `<data-dir>/data.sqlite3`. It stores profiles, profile settings, lesson attempts, screen-time policies, and activity durations. System-wide settings are stored at `<data-dir>/settings.json`. Lesson files are loaded on demand and are not imported into the database or retained in a global content cache.

The CLI and Python interfaces are local backend tools; a REST API is intentionally deferred until frontend integration requires a defined transport contract.
