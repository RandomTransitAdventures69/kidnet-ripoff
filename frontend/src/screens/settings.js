import { pageHeader, el, notice, clear } from '../components/ui.js';
import { getConfig, setApiBase, setUseMock, resetRuntimeState, setConnection, getState } from '../store.js';
import { getSettings, saveSettings } from '../api/client.js';

export async function render(container) {
  const config = getConfig();
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Settings',
      title: 'Settings',
      lead: 'Adjust display and connection options for this device. Keep it simple and comfortable.',
    }),
  );

  const body = el('div');
  page.appendChild(body);
  container.appendChild(page);

  // Connection / developer-preview settings (local UI config)
  const connCard = el('section', { className: 'card' },
    el('h2', { className: 'card-title', text: 'Connection' }),
    el('p', { className: 'card-text', text: 'The frontend can connect to a local backend, or use temporary mock data for UI preview.' }),
  );

  const apiWrap = el('div', { style: 'margin-top: 12px; max-width: 420px;' });
  apiWrap.appendChild(el('label', { for: 'api-base', style: 'display:block; font-weight:600; margin-bottom:6px;', text: 'Local backend address' }));
  const apiInput = el('input', {
    id: 'api-base',
    type: 'url',
    value: config.apiBase,
    placeholder: 'http://127.0.0.1:8001',
    className: 'btn btn-secondary',
    style: 'width:100%; justify-content:flex-start; background:white;',
    inputmode: 'url',
  });
  apiWrap.appendChild(apiInput);
  apiWrap.appendChild(el('p', { className: 'card-meta', style: 'margin-top:6px;', text: 'Used only when mock data is off. Saved on this device.' }));
  connCard.appendChild(apiWrap);

  const mockWrap = el('div', { style: 'margin-top: 16px;' });
  const mockLabel = el('label', { style: 'display:flex; gap:10px; align-items:flex-start;' });
  const mockInput = el('input', { type: 'checkbox', id: 'use-mock', style: 'margin-top:4px; width:18px; height:18px;' });
  mockInput.checked = !!config.useMock;
  mockLabel.appendChild(mockInput);
  mockLabel.appendChild(el('span', {},
    el('span', { style: 'display:block; font-weight:600;', text: 'Use mock data (UI preview)' }),
    el('span', { className: 'card-meta', text: 'Shows sample profiles and lessons when the local backend is not ready.' })
  ));
  mockWrap.appendChild(mockLabel);
  connCard.appendChild(mockWrap);

  const connActions = el('div', { className: 'btn-row', style: 'margin-top: 16px;' });
  const saveConnBtn = el('button', { className: 'btn btn-primary', type: 'button', text: 'Save connection settings' });
  const connFeedback = el('div', { style: 'margin-top: 12px;' });
  saveConnBtn.addEventListener('click', () => {
    clear(connFeedback);
    setApiBase(apiInput.value);
    setUseMock(mockInput.checked);
    resetRuntimeState();
    if (mockInput.checked) {
      setConnection({ state: 'mock', message: 'Using mock data' });
    } else {
      setConnection({ state: 'checking', message: 'Checking connection…' });
    }
    connFeedback.appendChild(notice({
      tone: 'info',
      title: 'Saved',
      message: 'Connection settings saved on this device. Reload the page to re-check the backend connection.',
    }));
  });
  connActions.appendChild(saveConnBtn);
  connActions.appendChild(el('button', {
    className: 'btn btn-secondary',
    type: 'button',
    text: 'Reload now',
    onClick: () => window.location.reload(),
  }));
  connCard.appendChild(connActions);
  connCard.appendChild(connFeedback);
  body.appendChild(connCard);

  // App display settings (from backend)
  const displayCard = el('section', { className: 'card', style: 'margin-top: 16px;' },
    el('h2', { className: 'card-title', text: 'Display' }),
    el('p', { className: 'card-text', text: 'These settings are loaded from the local backend when available.' }),
  );
  body.appendChild(displayCard);

  const displayBody = el('div', { style: 'margin-top: 12px;' });
  displayCard.appendChild(displayBody);
  displayBody.appendChild(el('p', { className: 'muted', text: 'Loading display settings…' }));

  try {
    const result = await getSettings();
    const settings = normalizeSettings(result.data);
    clear(displayBody);

    if (result.source === 'mock') {
      displayBody.appendChild(el('div', { style: 'margin-bottom: 12px;' },
        notice({ tone: 'warn', title: 'Sample data', message: 'Showing sample display settings for UI preview.' })
      ));
    }

    const form = el('form');
    const largeText = checkboxRow('large-text', 'Larger text', 'Make text easier to read.', settings.largeText);
    const highContrast = checkboxRow('high-contrast', 'High contrast', 'Increase contrast for better visibility.', settings.highContrast);
    const reduceMotion = checkboxRow('reduce-motion', 'Reduce motion', 'Use fewer visual changes and transitions.', settings.reduceMotion);
    const offlineMode = checkboxRow('offline-mode', 'Prefer offline mode', 'Use local content when available.', settings.offlineMode);
    form.append(largeText.row, highContrast.row, reduceMotion.row, offlineMode.row);

    const feedback = el('div', { style: 'margin-top: 12px;' });
    const actions = el('div', { className: 'btn-row', style: 'margin-top: 16px;' });
    const saveBtn = el('button', { className: 'btn btn-primary', type: 'submit', text: 'Save display settings' });
    actions.appendChild(saveBtn);
    form.appendChild(actions);
    form.appendChild(feedback);

    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      clear(feedback);
      saveBtn.disabled = true;
      saveBtn.textContent = 'Saving…';
      try {
        const payload = {
          largeText: largeText.input.checked,
          highContrast: highContrast.input.checked,
          reduceMotion: reduceMotion.input.checked,
          offlineMode: offlineMode.input.checked,
        };
        applyDisplaySettings(payload); // local UI preview only
        const saved = await saveSettings(payload);
        feedback.appendChild(notice({
          tone: 'info',
          title: 'Saved',
          message: saved.source === 'mock' ? 'Saved for this preview session (mock data).' : 'Saved to the local backend.',
        }));
      } catch (err) {
        feedback.appendChild(notice({ tone: 'error', title: 'Could not save', message: 'Please try again when the local backend is available.' }));
      } finally {
        saveBtn.disabled = false;
        saveBtn.textContent = 'Save display settings';
      }
    });

    displayBody.appendChild(form);
  } catch (err) {
    clear(displayBody);
    displayBody.appendChild(notice({
      tone: 'error',
      title: 'Could not load display settings',
      message: 'Check the local backend connection, or turn on mock data to preview this screen.',
    }));
  }

  // Small runtime info
  const info = el('section', { className: 'card', style: 'margin-top: 16px;' },
    el('h2', { className: 'card-title', text: 'About this app' }),
    el('dl', { className: 'meta-list', style: 'margin-top: 12px;' },
      el('dt', { text: 'App' }), el('dd', { text: 'KidNet' }),
      el('dt', { text: 'Frontend' }), el('dd', { text: 'Lightweight static HTML/CSS/JS' }),
      el('dt', { text: 'Data source' }), el('dd', { text: getState().connection.usingMock ? 'Mock data (preview)' : 'Local backend (when connected)' }),
      el('dt', { text: 'Memory goal' }), el('dd', { text: 'Low RAM usage; load screens on demand' }),
    )
  );
  body.appendChild(info);
}

function checkboxRow(id, label, description, checked) {
  const row = el('div', { style: 'padding: 10px 0; border-bottom: 1px solid var(--color-border);' });
  const l = el('label', { for: id, style: 'display:flex; gap:10px; align-items:flex-start;' });
  const input = el('input', { type: 'checkbox', id, style: 'margin-top:4px; width:18px; height:18px;' });
  input.checked = !!checked;
  l.appendChild(input);
  l.appendChild(el('span', {},
    el('span', { style: 'display:block; font-weight:600;', text: label }),
    el('span', { className: 'card-meta', text: description })
  ));
  row.appendChild(l);
  return { row, input };
}

function normalizeSettings(data) {
  const d = data && typeof data === 'object' ? data : {};
  return {
    largeText: !!d.largeText,
    highContrast: !!d.highContrast,
    reduceMotion: !!d.reduceMotion,
    offlineMode: d.offlineMode !== false,
  };
}

function applyDisplaySettings(settings) {
  // Simple local preview; backend remains source of truth for persisted settings.
  document.documentElement.style.fontSize = settings.largeText ? '18px' : '16px';
  document.body.dataset.highContrast = settings.highContrast ? 'true' : 'false';
}
