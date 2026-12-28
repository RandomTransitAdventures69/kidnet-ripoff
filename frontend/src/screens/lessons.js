import { pageHeader, el, notice, clear } from '../components/ui.js';
import { getGradeBands, getSubjects, getLessons } from '../api/client.js';

const state = {
  gradeBand: '',
  subject: '',
};

export async function render(container) {
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Lessons',
      title: 'Choose a lesson',
      lead: 'Browse by grade level and subject. Lesson content comes from the local backend.',
    }),
  );

  const controls = el('div', { className: 'card', style: 'margin-bottom: 16px;' });
  const controlsRow = el('div', { className: 'btn-row', style: 'align-items: flex-end;' });
  controls.appendChild(controlsRow);
  page.appendChild(controls);

  const results = el('div');
  page.appendChild(results);
  container.appendChild(page);

  results.appendChild(notice({ tone: 'info', title: 'Loading lessons', message: 'Please wait a moment.' }));

  try {
    const [gradesRes, subjectsRes] = await Promise.all([getGradeBands(), getSubjects()]);
    const grades = Array.isArray(gradesRes.data) ? gradesRes.data : [];
    const subjects = Array.isArray(subjectsRes.data) ? subjectsRes.data : [];

    clear(controlsRow);
    controlsRow.appendChild(buildSelect({
      id: 'grade-filter',
      label: 'Grade level',
      value: state.gradeBand,
      options: [{ value: '', label: 'All grade levels' }, ...grades.map((g) => ({ value: g.id, label: g.label }))],
      onChange: async (value) => { state.gradeBand = value; await loadLessons(results); },
    }));
    controlsRow.appendChild(buildSelect({
      id: 'subject-filter',
      label: 'Subject',
      value: state.subject,
      options: [{ value: '', label: 'All subjects' }, ...subjects.map((s) => ({ value: s.id, label: s.name }))],
      onChange: async (value) => { state.subject = value; await loadLessons(results); },
    }));
    controlsRow.appendChild(el('div', { className: 'muted', style: 'padding-bottom: 10px;' },
      (gradesRes.source === 'mock' || subjectsRes.source === 'mock') ? 'Showing sample options.' : 'Loaded from local backend.'
    ));

    await loadLessons(results);
  } catch (err) {
    clear(results);
    results.appendChild(notice({
      tone: 'error',
      title: 'Could not load lesson filters',
      message: 'Check the local backend connection, or use mock data in Settings for a preview.',
    }));
  }
}

async function loadLessons(target) {
  clear(target);
  target.appendChild(notice({ tone: 'info', title: 'Loading', message: 'Finding lessons…' }));

  try {
    const result = await getLessons({ gradeBand: state.gradeBand, subject: state.subject });
    const lessons = Array.isArray(result.data) ? result.data : [];
    clear(target);

    if (result.source === 'mock') {
      target.appendChild(el('div', { style: 'margin-bottom: 16px;' },
        notice({ tone: 'warn', title: 'Sample data', message: 'These are sample lessons for UI preview. Real lessons will come from the local backend.' })
      ));
    }

    if (lessons.length === 0) {
      target.appendChild(notice({
        tone: 'info',
        title: 'No lessons found',
        message: 'Try a different grade level or subject.',
      }));
      return;
    }

    const grid = el('div', { className: 'card-grid' });
    for (const lesson of lessons) {
      grid.appendChild(el('article', { className: 'card action-card' },
        el('p', { className: 'page-kicker', text: formatSubject(lesson.subject) }),
        el('h2', { className: 'card-title', text: lesson.title }),
        el('p', { className: 'card-meta', text: lesson.gradeBand || 'All grades' }),
        el('p', { className: 'card-text', style: 'margin-top: 12px;', text: lesson.description || 'Open this lesson when the local backend is ready.' }),
        el('a', { className: 'btn btn-primary', href: `#/lesson/${encodeURIComponent(lesson.id)}`, text: 'Open lesson' }),
      ));
    }
    target.appendChild(grid);
  } catch (err) {
    clear(target);
    target.appendChild(notice({
      tone: 'error',
      title: 'Could not load lessons',
      message: 'Please try again or check the local backend connection.',
    }));
  }
}

function buildSelect({ id, label, value, options, onChange }) {
  const wrapper = el('label', { style: 'display:flex; flex-direction:column; gap:6px; min-width: 220px;' });
  wrapper.appendChild(el('span', { style: 'font-weight:600; color: var(--color-text);', text: label }));
  const select = el('select', {
    id,
    className: 'btn btn-secondary',
    style: 'justify-content:flex-start; min-width: 220px; background: white;',
  });
  for (const opt of options) {
    const option = el('option', { value: opt.value, text: opt.label });
    if (opt.value === value) option.selected = true;
    select.appendChild(option);
  }
  select.addEventListener('change', (e) => onChange(e.target.value));
  wrapper.appendChild(select);
  return wrapper;
}

function formatSubject(subject) {
  if (!subject) return 'Lesson';
  return String(subject)
    .replace(/-/g, ' ')
    .replace(/\b\w/g, (c) => c.toUpperCase());
}
