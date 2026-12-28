/*
  Simple offline cache for static app assets.
  This caches only the frontend shell/assets (not backend data).
  Keep the list small to avoid unnecessary disk/RAM churn.
*/
const CACHE_NAME = 'sotoa-shell-v6';
const SHELL_ASSETS = [
  './',
  './index.html',
  './assets/kidnet-web-tile.svg',
  './assets/kidnet-cd-world.svg',
  './assets/kidnet-sky.svg',
  './styles/tokens.css',
  './styles/base.css',
  './styles/components.css',
  './styles/screens.css',
  './src/main.js',
  './src/router.js',
  './src/store.js',
  './src/components/app-shell.js',
  './src/components/ui.js',
  './src/api/client.js',
  './src/api/mock-data.js',
  './src/api/types.js',
  './src/screens/home.js',
  './src/screens/profiles.js',
  './src/screens/lessons.js',
  './src/screens/lesson-player.js',
  './src/screens/parent.js',
  './src/screens/settings.js',
  './src/screens/not-found.js'
];

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches.open(CACHE_NAME).then((cache) => cache.addAll(SHELL_ASSETS)).then(() => self.skipWaiting())
  );
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys().then((keys) =>
      Promise.all(keys.filter((k) => k !== CACHE_NAME).map((k) => caches.delete(k)))
    ).then(() => self.clients.claim())
  );
});

self.addEventListener('fetch', (event) => {
  const req = event.request;
  if (req.method !== 'GET') return;

  const url = new URL(req.url);
  // Only handle same-origin requests (static assets).
  if (url.origin !== self.location.origin) return;

  // Network-first for navigation so updated HTML is picked up when available.
  if (req.mode === 'navigate') {
    event.respondWith(
      fetch(req)
        .then((res) => {
          const copy = res.clone();
          caches.open(CACHE_NAME).then((cache) => cache.put('./index.html', copy)).catch(() => {});
          return res;
        })
        .catch(() => caches.match('./index.html'))
    );
    return;
  }

  // Cache-first for static assets.
  event.respondWith(
    caches.match(req).then((cached) => {
      if (cached) return cached;
      return fetch(req).then((res) => {
        if (res && res.ok) {
          const copy = res.clone();
          caches.open(CACHE_NAME).then((cache) => cache.put(req, copy)).catch(() => {});
        }
        return res;
      }).catch(() => cached);
    })
  );
});
