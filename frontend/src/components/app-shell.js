/**
 * App shell helpers (header/footer/nav state).
 * The shell HTML lives in index.html; this module updates it.
 */
import { getState } from '../store.js';

const ROUTE_TITLES = {
  home: 'Home',
  profiles: 'Profiles',
  lessons: 'Lessons',
  'lesson-player': 'Lesson',
  parent: 'Parent controls',
  settings: 'Settings',
  'not-found': 'Page not found',
};

export function getRouteTitle(route) {
  return ROUTE_TITLES[route] || 'KidNet';
}

export function syncNav(route) {
  const links = document.querySelectorAll('.nav-link[data-route]');
  for (const link of links) {
    const isActive = link.dataset.route === route;
    link.classList.toggle('is-active', isActive);
    if (isActive) {
      link.setAttribute('aria-current', 'page');
    } else {
      link.removeAttribute('aria-current');
    }
  }
}

export function syncHeader() {
  const state = getState();

  const profileName = document.getElementById('active-profile-name');
  if (profileName) {
    profileName.textContent = state.activeProfile ? state.activeProfile.name : 'Not selected';
  }

  const statusEl = document.getElementById('connection-status');
  const statusText = statusEl ? statusEl.querySelector('.status-text') : null;
  if (statusEl && statusText) {
    const { state: connState, message } = state.connection;
    statusText.textContent = message || 'Ready';
    statusEl.dataset.state = connectionStateToTone(connState);
  }

  const footerMode = document.getElementById('footer-mode');
  if (footerMode) {
    footerMode.textContent = getModeLabel(state);
  }

  const footerDetail = document.getElementById('footer-detail');
  if (footerDetail) {
    footerDetail.textContent = getFooterDetail(state);
  }
}

function connectionStateToTone(state) {
  switch (state) {
    case 'ok': return 'ok';
    case 'mock': return 'warn';
    case 'offline': return 'warn';
    case 'error': return 'error';
    case 'checking':
    default: return 'neutral';
  }
}

function getModeLabel(state) {
  const source = state.connection.state;
  if (source === 'mock') return 'Mock data mode';
  if (source === 'ok') return 'Connected to local backend';
  if (source === 'offline' || source === 'error') return 'Offline / backend unavailable';
  return 'Local mode';
}

function getFooterDetail(state) {
  if (state.connection.usingMock) {
    return 'Using temporary mock data for UI development. Backend connection is optional right now.';
  }
  if (state.connection.state === 'ok') {
    return 'Connected to the local backend on this device.';
  }
  return 'Designed for low memory use and offline learning support.';
}
