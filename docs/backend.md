# Local data and content (C app)

The native C17/GTK 4 app stores data locally and does not run a server.

## Data locations

Default data directory:

- `$XDG_DATA_HOME/you-support-sotoa`, or
- `~/.local/share/you-support-sotoa` when `XDG_DATA_HOME` is not set

Overrides:

- `--data-dir PATH`
- `KIDNET_DATA_DIR`

Files:

- `data.sqlite3` — local SQLite database (profiles, progress, parent controls/activity)
- `settings.json` — local app settings

## Lesson content

Default content directory: `./content_samples`

Override with `--content-dir PATH` or `KIDNET_CONTENT_DIR`.

The loader reads `*.json` files from the content directory (non-recursive), validates them, and skips invalid files with a warning so valid lessons can still open. The JSON filename stem must match the template `template_id`.

## Lesson template JSON

Each template file has:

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

Validation rules (current C implementation): schema version 1; non-empty IDs/strings; supported grade bands; difficulty `easy|medium|hard`; answers non-empty; `correct_answer` must match one answer; unique lesson/question IDs in scope.

## Privacy / local-only behavior

- No account or cloud sync.
- No telemetry.
- Parent activity records are coarse local events (event type + duration + timestamp).
- Settings URL import accepts `http://` URLs only in the built-in client and reports errors in-app; HTTPS is rejected by the built-in client.
