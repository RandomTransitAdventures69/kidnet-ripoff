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

- `frontend/` — static frontend (no build step, no heavy framework)
- `docs/` — architecture and interface notes
- `dealeristheworstawacs.py` — unrelated placeholder file present in the workspace

## Frontend

The frontend is intentionally lightweight:

- Plain HTML, CSS, and ES modules (no bundler required)
- Hash-based routing
- Screens loaded on demand (dynamic `import()`)
- Mock data isolated in `frontend/src/api/mock-data.js`
- Backend API adapter isolated in `frontend/src/api/client.js`

### Run locally

From the repository root:

```bash
cd frontend
python3 -m http.server 8000
```

Then open `http://localhost:8000`.

You can also open `frontend/index.html` directly, but module loading and service-worker behavior are more reliable when served over HTTP.

This serves the static frontend only; it uses mock data unless a compatible backend API is separately running. To run it as an optional user-level systemd service on Linux, see [`docs/systemd.md`](docs/systemd.md). No service is installed or enabled by tests.

### Backend integration

The frontend expects a local backend (implemented separately by Copilot). The API contract is documented in `docs/frontend-architecture.md` and implemented in `frontend/src/api/client.js`.

By default the UI uses mock data when the backend is unavailable. Set `localStorage.setItem('sotoa:useMock', 'false')` and configure `localStorage.setItem('sotoa:apiBase', 'http://127.0.0.1:PORT')` to use a real backend.

## Development notes

- Do not put educational business logic in the frontend.
- Do not add a separate database in the frontend.
- Keep screen modules small and lazy-loaded.
- Measure memory before adding features.
