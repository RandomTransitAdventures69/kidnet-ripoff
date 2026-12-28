/**
 * Backend API adapter.
 * Screens/components must call these functions instead of using fetch directly.
 *
 * This keeps backend integration isolated and makes mock fallback easy to replace.
 */
import { getConfig } from '../store.js';
import {
  mockProfiles,
  mockGradeBands,
  mockSubjects,
  mockLessons,
  mockSettings,
  mockParentControls,
} from './mock-data.js';

const DEFAULT_TIMEOUT_MS = 4000;
const CONTENT_BASE = '/content';

async function loadManifest() {
  const response = await fetch(`${CONTENT_BASE}/manifest.json`);
  if (!response.ok) throw new Error(`Manifest request failed (${response.status})`);
  return await response.json();
}

async function loadTemplate(templateId) {
  const response = await fetch(`${CONTENT_BASE}/${templateId}.json`);
  if (!response.ok) throw new Error(`Template request failed (${response.status})`);
  return await response.json();
}

async function loadAllLessons() {
  const manifest = await loadManifest();
  const allLessons = [];
  for (const tmpl of manifest.templates) {
    const template = await loadTemplate(tmpl.id);
    for (const lesson of template.lessons) {
      allLessons.push({
        id: lesson.id,
        templateId: template.template_id,
        title: lesson.title,
        subject: template.subject,
        gradeBand: template.grade_band,
        difficulty: lesson.difficulty,
        description: lesson.title,
        estimatedMinutes: lesson.metadata?.estimated_minutes,
      });
    }
  }
  return allLessons;
}

async function findLesson(lessonId) {
  const manifest = await loadManifest();
  for (const tmpl of manifest.templates) {
    const template = await loadTemplate(tmpl.id);
    const lesson = template.lessons.find((l) => l.id === lessonId);
    if (lesson) {
      return {
        ...lesson,
        templateId: template.template_id,
        subject: template.subject,
        gradeBand: template.grade_band,
      };
    }
  }
  return null;
}

function buildUrl(path) {
  const { apiBase } = getConfig();
  const base = (apiBase || '').replace(/\/+$/, '');
  const cleanPath = path.startsWith('/') ? path : `/${path}`;
  return `${base}${cleanPath}`;
}

async function fetchJson(path, options = {}) {
  const { timeoutMs = DEFAULT_TIMEOUT_MS, ...fetchOptions } = options;
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);

  try {
    const response = await fetch(buildUrl(path), {
      headers: {
        'Accept': 'application/json',
        ...(fetchOptions.body ? { 'Content-Type': 'application/json' } : {}),
        ...(fetchOptions.headers || {}),
      },
      signal: controller.signal,
      ...fetchOptions,
    });

    if (!response.ok) {
      const message = `Request failed (${response.status})`;
      const error = new Error(message);
      error.status = response.status;
      throw error;
    }

    // Some endpoints may return no content.
    if (response.status === 204) return null;
    return await response.json();
  } finally {
    clearTimeout(timer);
  }
}

async function withMockFallback(realFn, mockFn) {
  const { useMock } = getConfig();
  if (useMock) {
    return { data: await mockFn(), source: 'mock' };
  }

  try {
    const data = await realFn();
    return { data, source: 'backend' };
  } catch (error) {
    // Fallback to mock for local UI development when backend is unavailable.
    // The UI shows the source so this is explicit.
    return { data: await mockFn(), source: 'mock', error };
  }
}

export async function getHealth() {
  const { useMock } = getConfig();
  if (useMock) {
    return { ok: true, source: 'mock', message: 'Using mock data (backend not required).' };
  }
  try {
    const data = await fetchJson('/api/health', { timeoutMs: 2000 });
    return { ok: true, source: 'backend', data };
  } catch (error) {
    return {
      ok: false,
      source: 'unavailable',
      error,
      message: 'Backend not available. You can use mock data for UI preview.',
    };
  }
}

export async function getProfiles() {
  return withMockFallback(
    () => fetchJson('/api/profiles'),
    async () => mockProfiles,
  );
}

export async function selectProfile(profileId) {
  return withMockFallback(
    () => fetchJson('/api/profiles/select', {
      method: 'POST',
      body: JSON.stringify({ profileId }),
    }),
    async () => {
      const profile = mockProfiles.find((p) => p.id === profileId) || null;
      return { selectedProfileId: profileId, profile };
    },
  );
}

export async function getGradeBands() {
  return withMockFallback(
    () => fetchJson('/api/grades'),
    async () => mockGradeBands,
  );
}

export async function getSubjects(gradeBand = '') {
  const query = gradeBand ? `?grade=${encodeURIComponent(gradeBand)}` : '';
  return withMockFallback(
    () => fetchJson(`/api/subjects${query}`),
    async () => mockSubjects,
  );
}

export async function getLessons({ gradeBand = '', subject = '' } = {}) {
  return withMockFallback(
    async () => {
      const allLessons = await loadAllLessons();
      return allLessons.filter((lesson) => {
        if (gradeBand && lesson.gradeBand !== gradeBand) return false;
        if (subject && lesson.subject !== subject) return false;
        return true;
      });
    },
    async () => {
      return mockLessons.filter((lesson) => {
        if (gradeBand && lesson.gradeBand !== gradeBand) return false;
        if (subject && lesson.subject !== subject) return false;
        return true;
      });
    },
  );
}

export async function getLesson(lessonId) {
  // Static lesson content is always available via http.server; try it first
  // regardless of mock mode so questions always render.
  try {
    const data = await findLesson(lessonId);
    if (data) return { data, source: 'backend' };
  } catch {
    // fall through to mock below
  }
  const lesson = mockLessons.find((l) => l.id === lessonId) || null;
  return { data: lesson, source: 'mock' };
}

export async function getSettings() {
  return withMockFallback(
    () => fetchJson('/api/settings'),
    async () => mockSettings,
  );
}

export async function saveSettings(settings) {
  return withMockFallback(
    () => fetchJson('/api/settings', {
      method: 'POST',
      body: JSON.stringify(settings),
    }),
    async () => ({ ...mockSettings, ...(settings || {}) }),
  );
}

export async function getParentControls() {
  return withMockFallback(
    () => fetchJson('/api/parent/controls'),
    async () => mockParentControls,
  );
}

export async function saveParentControls(controls) {
  return withMockFallback(
    () => fetchJson('/api/parent/controls', {
      method: 'POST',
      body: JSON.stringify(controls),
    }),
    async () => ({ ...mockParentControls, ...(controls || {}) }),
  );
}
