/**
 * Frontend entry point.
 * Bootstraps shell state, connection check, and router.
 * Keep startup light: only shell + active route are loaded.
 */
import { startRouter } from './router.js';
import { syncHeader } from './components/app-shell.js';
import { getHealth, getProfiles } from './api/client.js';
import {
  getState,
  subscribe,
  setConnection,
  setActiveProfile,
} from './store.js';

function updateConnectionStatus() {
  const state = getState();
  const { usingMock } = state.connection;

  if (usingMock) {
    setConnection({
      state: 'mock',
      message: 'Using mock data',
    });
    return;
  }

  setConnection({ state: 'checking', message: 'Checking connection…' });
}

async function initConnection() {
  const state = getState();

  if (state.connection.usingMock) {
    setConnection({ state: 'mock', message: 'Using mock data' });
    return;
  }

  const health = await getHealth();
  if (health.ok) {
    setConnection({ state: 'ok', message: 'Connected to local backend' });
  } else {
    // Backend unavailable. Stay explicit; user can enable mock mode in settings.
    setConnection({
      state: 'offline',
      message: 'Backend unavailable',
    });
  }
}

async function initActiveProfile() {
  // Only load the selected/first profile when backend/mock is available.
  // This is small and used by the shell header.
  const state = getState();
  if (!state.connection.usingMock && state.connection.state === 'offline') {
    return;
  }

  try {
    const result = await getProfiles();
    const profiles = Array.isArray(result.data) ? result.data : [];
    // Don't auto-select a person silently in real use; for mock preview, select first.
    // We only set activeProfile if one was already selected by backend response pattern.
    // For now, leave unselected unless backend returns a selected flag.
    const selected = profiles.find((p) => p && (p.selected || p.isActive));
    if (selected) {
      setActiveProfile(selected);
    }
  } catch {
    // Non-fatal; header will show "Not selected".
  }
}

function registerServiceWorker() {
  // Offline-first for static assets only. Safe to skip if unavailable.
  if (!('serviceWorker' in navigator)) return;
  if (location.protocol !== 'http:' && location.protocol !== 'https:') return;

  // Register after load to avoid competing with startup.
  window.addEventListener('load', () => {
    navigator.serviceWorker.register('./sw.js').catch((err) => {
      console.warn('Service worker registration skipped:', err);
    });
  });
}

function init() {
  // Keep shell in sync with store.
  subscribe(() => {
    syncHeader();
  });

  updateConnectionStatus();
  syncHeader();
  startRouter();
  registerServiceWorker();

  // Defer connection/profile checks so first paint is fast.
  queueMicrotask(async () => {
    await initConnection();
    await initActiveProfile();
    syncHeader();
  });
}

init();
