# KidNet Frontend Architecture

## 1. Context / constraints

- **Backend** is implemented separately (Copilot). Frontend must not modify backend modules.
- **Low RAM usage** is a major priority.
- **Offline-first**, **Linux-first**.
- Audience/coverage: **VPK, Pre-K, Kindergarten, Grades 1–5, Grades 6–8**.
- Features needed: local profiles, clean/friendly/accessible UI, no unnecessary animations/heavy frameworks.
- Frontend must **not** implement educational business logic.
- Frontend must **not** create a separate database.

This means the frontend should be a thin UI layer over a local backend API (or local service) that owns data, profiles, progress, lesson logic, and parent controls.

## 2. Recommended approach (lightweight)

### Stack
- **Plain HTML + CSS + ES modules (vanilla JS)**.
- No build step, no bundler, no React/Vue/Svelte runtime.
- Served as static files by a tiny local server (or packaged by the backend later).

### Why this fits
- **Lowest runtime overhead**: no framework runtime, no hydration, no virtual DOM.
- **Simple to debug on Linux** and easy to package.
- **Offline-first friendly**: static assets can be cached by a service worker.
- Keeps responsibilities clear: UI rendering/state only.

### Alternatives considered (rejected for now)
- **Svelte/Preact + Vite**: small, but adds toolchain and runtime; not necessary for this scope.
- **Tauri/Electron webview shell**: packaging option later; not a frontend architecture requirement now. Electron would violate RAM goals.
- **GTK/Qt native app**: efficient but higher implementation cost and less flexible for iterative UI work; can be revisited if the product needs native packaging.

## 3. App structure

```
frontend/
  index.html                 # App shell (single HTML entry)
  sw.js                      # Optional offline cache (static assets only)
  styles/
    tokens.css               # Design tokens (colors, spacing, type)
    base.css                 # Reset/base/accessibility
    components.css           # Shared UI components
    screens.css              # Screen-specific light styles
  src/
    main.js                  # Bootstraps app, router, global state
    router.js                # Tiny hash router with lazy screen loading
    store.js                 # Small pub/sub UI state (no heavy state lib)
    api/
      client.js              # Backend API adapter (single integration point)
      mock-data.js           # Isolated mock data (temporary)
      types.js               # JSDoc typedefs (documentation only)
    components/
      app-shell.js           # Shell/header/nav rendering helpers
      ui.js                  # Small DOM helpers (no framework)
    screens/
      home.js                # Dashboard (stage 2)
      profiles.js            # Profile selection (stage 3)
      lessons.js             # Subject/lesson selection (stage 4)
      lesson-player.js       # Lesson/quiz screen (stage 5)
      parent.js              # Parent controls (stage 6)
      settings.js            # Settings (stage 7)
      not-found.js
  assets/
    icons.svg                # Inline-friendly SVG symbols (optional)
```

## 4. Rendering & navigation model

- **Single-page app shell** with a persistent header/nav and a `<main id="app-view">` content region.
- **Hash router** (`#/home`, `#/profiles`, etc.) to avoid server config requirements.
- **Lazy screen loading** using dynamic `import()`:
  - Only the active screen module is imported.
  - Screen modules export `render(container, ctx)` and optional `cleanup()`.
  - This avoids loading every screen at startup (RAM/startup win).
- **No global animation loops**. CSS transitions limited to small opacity/color changes (and respect `prefers-reduced-motion`).

## 5. State management

A tiny in-memory store (pub/sub) for UI-only state:
- `activeProfile` (selected local profile, from backend)
- `uiStatus` (loading/error/offline)
- `settings` cache (from backend)
- `useMock` flag (dev fallback)

Rules:
- Store only what the UI needs to render.
- Do not cache large lesson payloads globally; fetch on demand per screen.
- Clear screen-specific DOM/state on navigation (`cleanup()`).
- No frontend database (no IndexedDB/SQLite in frontend). Offline support is achieved by:
  1. caching static assets via service worker, and
  2. using the local backend as the source of truth for data/profiles/progress.

## 6. Backend interface (adapter boundary)

All backend communication goes through `src/api/client.js`. Screens never call `fetch` directly.

### Expected endpoints (proposed; align with Copilot backend)
- `GET /api/health`
- `GET /api/profiles`
- `POST /api/profiles/select` `{ profileId }`
- `GET /api/grades`
- `GET /api/subjects?grade=...`
- `GET /api/lessons?grade=...&subject=...`
- `GET /api/lessons/:id` (lesson + quiz payload; business logic stays backend-side)
- `POST /api/lessons/:id/answer` (submit answer; backend evaluates)
- `GET /api/parent/controls`
- `POST /api/parent/controls`
- `GET /api/settings`
- `POST /api/settings`

The exact contract can be adjusted to match Copilot's backend. Only `client.js` and `mock-data.js` should change when the API changes.

## 7. Mock data strategy

- Mock data lives only in `src/api/mock-data.js`.
- `client.js` exposes the same async functions whether using mock or real backend.
- Toggle:
  - default: try backend, fall back to mock for local UI development (or configurable).
  - explicit: `localStorage 'sotoa:useMock' = 'true'|'false'`.
- This keeps UI development unblocked without leaking mock assumptions into screens.

## 8. Accessibility & UX

- Semantic HTML landmarks (`header`, `nav`, `main`, `footer`).
- Keyboard-navigable controls, visible focus styles.
- Color contrast friendly palette; no color-only meaning.
- Large touch targets (minimum ~44px).
- `prefers-reduced-motion` respected.
- Plain language labels; friendly but not childish for older grades.
- Works at common Linux desktop sizes and small screens.

### Visual direction

- Use an original early-web look: repeating illustrated wallpaper, bright contrast, boxy framed sections, underlined links, image-like navigation, playful typography, and small animated decorations.
- Keep pages busy but legible, like a lovingly preserved educational site; use chunky tactile controls and clear navigation instead of contemporary cards or dashboard patterns.
- Keep the sky-and-flight setting as a secondary atmosphere through original clouds, aircraft, and blue skies.
- Create original illustrations and layouts; do not reproduce reference artwork, logos, or distinctive page compositions.
- Use gentle, friendly animations while respecting `prefers-reduced-motion`.
- Give each section its own accent palette and keep the interface usable at 1024×768.

## 9. RAM/performance practices

- No framework runtime.
- Lazy-load screen modules and data.
- No large image assets; use simple SVG/CSS.
- Avoid keeping detached DOM references.
- No polling/background timers by default.
- Keep lists simple (no heavy virtualization needed for expected sizes).
- Measure with browser task manager / `performance.memory` (where available) and Linux process memory.

### Measurement plan
- Record baseline memory after app load (shell only).
- Record memory after navigating to each screen.
- Check for growth after repeated navigation (leak check).
- Test on a low-RAM Linux environment (or constrained VM).

## 10. Implementation stages

1. **Main application shell and navigation** (implement now)
   - index.html, styles, router, store, API adapter boundary, nav.
2. **Home entry page** (implemented)
   - Greeting, active profile, illustrated quick links, offline/backend status.
3. **Profile selection**
   - List local profiles, select profile.
4. **Subject and lesson selection**
   - Grade/subject filters, lesson list.
5. **Lesson and quiz screens**
   - Render backend-provided lesson/quiz payload; submit answers to backend.
6. **Parent controls interface**
   - View/update controls via backend.
7. **Settings interface**
   - App preferences via backend.

## 11. Non-goals (frontend)

- No educational scoring/mastery logic.
- No content generation.
- No user/profile database.
- No backend changes.
- No heavy UI framework or animation system.
