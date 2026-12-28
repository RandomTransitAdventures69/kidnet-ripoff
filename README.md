# KidNet

Offline-first educational platform for Linux.

## Goals
- Low RAM usage (priority)
- Offline-first
- Linux-first
- Support VPK, Pre-K, Kindergarten, grades 1–5, and grades 6–8
- Local profiles
- Clean, friendly, accessible interface

## Repository layout

- `kidnet/` — native Qt Widgets application
- `backend/` — reusable Python services and SQLite persistence
- `content_samples/` — data-driven lesson templates, also used by the native app
- `frontend/` — retained static frontend and original SVG artwork
- `docs/` — architecture and interface notes

## Native application

KidNet's primary interface is the native PySide6 application. It opens full screen by default, supports keyboard navigation, and stores local profiles, settings, and progress using the existing backend.

Install the Qt dependency and launch from the repository root:

```bash
python3 -m pip install -r requirements.txt
python3 main.py
```

For a normal desktop window, use `python3 main.py --windowed`. The first launch asks you to create a learner profile. The app reads lessons from `content_samples/` by default; `--content-dir PATH` can select another folder of schema-version-1 lesson JSON. `--data-dir PATH` selects a separate local data directory.

See [`docs/native-qt.md`](docs/native-qt.md) for native app behavior, data handling, and testing.

## C17 GUI prototype

A standalone Nuklear + GLFW graphical prototype is available separately from the main app:

```sh
make -C prototypes/c17
make -C prototypes/c17 run
```

It includes sample quizzes and in-memory progress; it does not replace the Python/Qt app. See [`prototypes/c17/README.md`](prototypes/c17/README.md) for dependencies and details.

## Retained web frontend

The existing static frontend remains available and has not been removed:

- Plain HTML, CSS, and ES modules (no bundler required)
- Hash-based routing
- Screens loaded on demand (dynamic `import()`)
- Mock data isolated in `frontend/src/api/mock-data.js`
- Backend API adapter isolated in `frontend/src/api/client.js`

### Run the web frontend locally

From the repository root:

```bash
cd frontend
python3 -m http.server 8000
```

Then open `http://localhost:8000`.

You can also open `frontend/index.html` directly, but module loading and service-worker behavior are more reliable when served over HTTP.

This serves the static frontend only; it uses mock data unless a compatible backend API is separately running. To run it as an optional user-level systemd service on Linux, see [`docs/systemd.md`](docs/systemd.md). No service is installed or enabled by tests.

### Retained web frontend integration

The retained web frontend still expects a compatible local REST API, which this repository does not currently provide. Its proposed API contract is documented in `docs/frontend-architecture.md` and its adapter is `frontend/src/api/client.js`. The native Qt app instead calls the local Python backend directly.

By default the UI uses mock data when the backend is unavailable. Set `localStorage.setItem('sotoa:useMock', 'false')` and configure `localStorage.setItem('sotoa:apiBase', 'http://127.0.0.1:PORT')` to use a real backend.

## Development notes

- Do not put educational business logic in the frontend.
- Do not add a separate database in the frontend.
- Keep screen modules small and lazy-loaded.
- Measure memory before adding features.
