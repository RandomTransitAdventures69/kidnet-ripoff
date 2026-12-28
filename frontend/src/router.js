/**
 * Tiny hash router with lazy-loaded screen modules.
 * Keeps memory lower by loading only the active screen.
 */

import { setState } from './store.js';
import { syncNav, getRouteTitle } from './components/app-shell.js';
import { clear } from './components/ui.js';

const routes = {
  home: () => import('./screens/home.js'),
  profiles: () => import('./screens/profiles.js'),
  lessons: () => import('./screens/lessons.js'),
  'lesson-player': () => import('./screens/lesson-player.js'),
  parent: () => import('./screens/parent.js'),
  settings: () => import('./screens/settings.js'),
};

let activeModule = null;
let activeRoute = null;
let renderToken = 0;

function parseHash() {
  const raw = window.location.hash.replace(/^#\/?/, '').trim();
  if (!raw) return { name: 'home', params: new URLSearchParams() };

  const [pathPart, queryPart = ''] = raw.split('?');
  const parts = pathPart.split('/').filter(Boolean);
  const name = parts[0] || 'home';

  // Support /lesson/<id> as a friendly path.
  const params = new URLSearchParams(queryPart);
  if (name === 'lesson' && parts[1]) {
    params.set('id', parts[1]);
    return { name: 'lesson-player', params };
  }

  return { name, params };
}

function normalizeRouteName(name) {
  if (routes[name]) return name;
  if (name === 'lesson') return 'lesson-player';
  return 'not-found';
}

export function navigate(path) {
  const normalized = path.startsWith('#') ? path : `#/${path.replace(/^\/+/, '')}`;
  if (window.location.hash === normalized) {
    // Force re-render for same-hash navigation when needed.
    void renderCurrentRoute();
    return;
  }
  window.location.hash = normalized;
}

export async function renderCurrentRoute() {
  const token = ++renderToken;
  const { name, params } = parseHash();
  const routeName = normalizeRouteName(name);
  const view = document.getElementById('app-view');
  if (!view) return;

  // Cleanup previous screen.
  if (activeModule && typeof activeModule.cleanup === 'function') {
    try {
      activeModule.cleanup();
    } catch (err) {
      console.error('Screen cleanup error:', err);
    }
  }

  activeRoute = routeName;
  setState({ route: routeName, error: null });
  view.dataset.route = routeName;
  syncNav(routeName === 'lesson-player' ? 'lessons' : routeName);
  document.title = `${getRouteTitle(routeName)} · KidNet`;

  // Lightweight loading state.
  clear(view);
  const loading = document.createElement('div');
  loading.className = 'loading-screen';
  loading.setAttribute('aria-live', 'polite');
  loading.innerHTML = '<p class="loading-title">Loading…</p><p class="loading-text">Getting this screen ready.</p>';
  view.appendChild(loading);

  try {
    const loader = routes[routeName] || (() => import('./screens/not-found.js'));
    const mod = await loader();

    // If navigation changed while loading, ignore this render.
    if (token !== renderToken) return;

    activeModule = mod;
    clear(view);
    await mod.render(view, {
      params,
      navigate,
      route: routeName,
    });

    // Move focus to main for keyboard/screen-reader users after navigation.
    view.focus({ preventScroll: false });
  } catch (err) {
    if (token !== renderToken) return;
    console.error('Failed to load screen:', err);
    clear(view);
    const errorBox = document.createElement('div');
    errorBox.className = 'notice notice-error';
    errorBox.setAttribute('role', 'alert');
    errorBox.innerHTML = '<p class="notice-title">This screen could not be loaded.</p><p>Please try again. If the app files are missing, reload the app.</p>';
    view.appendChild(errorBox);
  }
}

export function startRouter() {
  window.addEventListener('hashchange', () => {
    void renderCurrentRoute();
  });

  // Initial route.
  if (!window.location.hash) {
    window.location.hash = '#/home';
    // hashchange will fire in some browsers; render explicitly to be safe.
  }
  void renderCurrentRoute();
}

export function getActiveRoute() {
  return activeRoute;
}
