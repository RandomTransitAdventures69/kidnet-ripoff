import { pageHeader, el, notice, clear } from '../components/ui.js';
import { getParentControls, saveParentControls } from '../api/client.js';

const GRADE_OPTIONS = [
  { id: 'VPK', label: 'VPK' },
  { id: 'Pre-K', label: 'Pre-K' },
  { id: 'Kindergarten', label: 'Kindergarten' },
  { id: '1-5', label: 'Grades 1–5' },
  { id: '6-8', label: 'Grades 6–8' },
];

export async function render(container) {
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Parent controls',
      title: 'Parent controls',
      lead: 'Review and adjust learning settings for this device. Changes are saved through the local backend.',
    }),
  );
  const body = el('div');
  page.appendChild(body);
  page.appendChild(el('p', { className: 'inline-note', text: 'These controls are an interface only. The local backend is responsible for enforcing them.' }));
  container.appendChild(page);

  body.appendChild(notice({ tone: 'info', title: 'Loading controls', message: 'Please wait a moment.' }));

  try {
    const result = await getParentControls();
    const controls = normalize(result.data);
    clear(body);

    if (result.source === 'mock') {
      body.appendChild(el('div', { style: 'margin-bottom: 16px;' },
        notice({ tone: 'warn', title: 'Sample data', message: 'Showing sample controls for UI preview. Connect the local backend to load and save real settings.' })
      ));
    }

    const form = el('form', { className: 'card', novalidate: true });
    form.appendChild(el('h2', { className: 'card-title', text: 'Device settings' }));
    form.appendChild(el('p', { className: 'card-text', text: 'Keep settings simple and clear. Only change what you need.' }));

    // Daily time limit
    const timeWrap = el('div', { style: 'margin-top: 16px; max-width: 320px;' });
    timeWrap.appendChild(el('label', { for: 'daily-limit', style: 'display:block; font-weight:600; margin-bottom:6px;', text: 'Daily time limit (minutes)' }));
    const timeInput = el('input', {
      id: 'daily-limit',
      type: 'number',
      min: '0',
      step: '5',
      value: String(controls.dailyTimeLimitMinutes ?? 0),
      className: 'btn btn-secondary',
      style: 'width: 100%; justify-content: flex-start; background: white;',
    });
    timeWrap.appendChild(timeInput);
    timeWrap.appendChild(el('p', { className: 'card-meta', style: 'margin-top: 6px;', text: 'Use 0 for no daily limit.' }));
    form.appendChild(timeWrap);

    // PIN required
    const pinWrap = el('div', { style: 'margin-top: 20px;' });
    const pinLabel = el('label', { style: 'display:flex; gap:10px; align-items:flex-start;' });
    const pinInput = el('input', { type: 'checkbox', id: 'require-pin', style: 'margin-top: 4px; width: 18px; height: 18px;' });
    pinInput.checked = !!controls.requirePinForParentArea;
    pinLabel.appendChild(pinInput);
    pinLabel.appendChild(el('span', {},
      el('span', { style: 'display:block; font-weight:600;', text: 'Require a PIN for Parent controls' }),
      el('span', { className: 'card-meta', text: 'Adds a simple check before opening this area (enforced by the backend).' })
    ));
    pinWrap.appendChild(pinLabel);
    form.appendChild(pinWrap);

    // Allowed grade bands
    const gradesWrap = el('fieldset', { style: 'margin-top: 24px; border: 1px solid var(--color-border); border-radius: 8px; padding: 16px;' });
    gradesWrap.appendChild(el('legend', { style: 'font-weight:700; padding: 0 6px;', text: 'Grade levels allowed on this device' }));
    gradesWrap.appendChild(el('p', { className: 'card-meta', style: 'margin-bottom: 12px;', text: 'Select the grade levels that should be visible.' }));

    const selected = new Set(controls.allowedGradeBands || []);
    const checkboxes = [];
    for (const grade of GRADE_OPTIONS) {
      const row = el('label', { style: 'display:flex; gap:10px; align-items:center; padding: 6px 0;' });
      const cb = el('input', { type: 'checkbox', value: grade.id, style: 'width: 18px; height: 18px;' });
      cb.checked = selected.has(grade.id);
      checkboxes.push(cb);
      row.appendChild(cb);
      row.appendChild(el('span', { text: grade.label }));
      gradesWrap.appendChild(row);
    }
    form.appendChild(gradesWrap);

    const feedback = el('div', { style: 'margin-top: 16px;', ariaLive: 'polite' });
    form.appendChild(feedback);

    const actions = el('div', { className: 'btn-row', style: 'margin-top: 20px;' });
    const saveBtn = el('button', { className: 'btn btn-primary', type: 'submit', text: 'Save controls' });
    actions.appendChild(saveBtn);
    actions.appendChild(el('a', { className: 'btn btn-secondary', href: '#/home', text: 'Back to home' }));
    form.appendChild(actions);

    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      clear(feedback);
      saveBtn.disabled = true;
      saveBtn.textContent = 'Saving…';
      try {
        const next = {
          dailyTimeLimitMinutes: Math.max(0, Number(timeInput.value || 0)),
          requirePinForParentArea: pinInput.checked,
          allowedGradeBands: checkboxes.filter((c) => c.checked).map((c) => c.value),
        };
        const saved = await saveParentControls(next);
        const sourceMsg = saved.source === 'mock'
          ? 'Saved for this preview session (mock data).'
          : 'Saved to the local backend.';
        feedback.appendChild(notice({ tone: 'info', title: 'Saved', message: sourceMsg }));
      } catch (err) {
        feedback.appendChild(notice({ tone: 'error', title: 'Could not save', message: 'Please try again when the local backend is available.' }));
      } finally {
        saveBtn.disabled = false;
        saveBtn.textContent = 'Save controls';
      }
    });

    body.appendChild(form);
  } catch (err) {
    clear(body);
    body.appendChild(notice({
      tone: 'error',
      title: 'Could not load parent controls',
      message: 'Check the local backend connection, or use mock data in Settings for a preview.',
    }));
  }
}

function normalize(data) {
  const d = data && typeof data === 'object' ? data : {};
  return {
    dailyTimeLimitMinutes: typeof d.dailyTimeLimitMinutes === 'number' ? d.dailyTimeLimitMinutes : 45,
    requirePinForParentArea: d.requirePinForParentArea !== false,
    allowedGradeBands: Array.isArray(d.allowedGradeBands) ? d.allowedGradeBands : GRADE_OPTIONS.map((g) => g.id),
  };
}
