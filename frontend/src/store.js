/**
 * Tiny UI store (pub/sub). Holds only UI state needed for rendering.
 * No persistence layer here; backend is the source of truth.
 */

const STORAGE_KEYS = {
  apiBase: 'sotoa:apiBase',
  useMock: 'sotoa:useMock',
};

function readBool(key, fallback) {
  try {
    const value = localStorage.getItem(key);
    if (value === null) return fallback;
    return value === 'true';
  } catch {
    return fallback;
  }
}

function readString(key, fallback = '') {
  try {
    const value = localStorage.getItem(key);
    return value === null ? fallback : value;
  } catch {
    return fallback;
  }
}

const initialState = {
  // UI
  route: 'home',
  isLoading: false,
  error: null,

  // Backend connection
  connection: {
    state: 'checking', // checking | ok | mock | offline | error
    message: 'Checking connection…',
    usingMock: readBool(STORAGE_KEYS.useMock, true),
  },

  // Config
  apiBase: readString(STORAGE_KEYS.apiBase, 'http://127.0.0.1:8001'),

  // Data (kept small)
  activeProfile: null,
  settings: null,
};

let state = { ...initialState };
const listeners = new Set();

export function getState() {
  return state;
}

export function setState(patch) {
  state = { ...state, ...patch };
  for (const listener of listeners) {
    listener(state);
  }
}

export function subscribe(listener) {
  listeners.add(listener);
  return () => listeners.delete(listener);
}

export function setConnection(connectionPatch) {
  setState({ connection: { ...state.connection, ...connectionPatch } });
}

export function setActiveProfile(profile) {
  setState({ activeProfile: profile });
}

export function setSettings(settings) {
  setState({ settings });
}

export function getConfig() {
  return {
    apiBase: state.apiBase,
    useMock: state.connection.usingMock,
  };
}

export function setUseMock(useMock) {
  try {
    localStorage.setItem(STORAGE_KEYS.useMock, String(useMock));
  } catch {
    // Ignore storage errors; keep in-memory state.
  }
  setConnection({ usingMock: useMock });
}

export function setApiBase(apiBase) {
  const value = String(apiBase || '').trim().replace(/\/+$/, '');
  try {
    localStorage.setItem(STORAGE_KEYS.apiBase, value);
  } catch {
    // Ignore storage errors; keep in-memory state.
  }
  setState({ apiBase: value });
}

export function resetRuntimeState() {
  // Useful when switching mock/real mode. Keeps config, clears loaded data.
  setState({
    activeProfile: null,
    settings: null,
    error: null,
  });
}
