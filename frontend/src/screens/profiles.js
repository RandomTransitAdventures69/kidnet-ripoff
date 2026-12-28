import { pageHeader, el, notice, clear } from '../components/ui.js';
import { getProfiles, selectProfile } from '../api/client.js';
import { getState, setActiveProfile } from '../store.js';

export async function render(container) {
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Profiles',
      title: 'Who is learning today?',
      lead: 'Choose a local profile. Profiles stay on this device and help keep learning personal.',
    }),
  );

  const content = el('div');
  page.appendChild(content);
  page.appendChild(
    el('p', { className: 'inline-note', text: 'Profile creation and management are handled by the local backend. This screen selects an existing profile.' })
  );
  container.appendChild(page);

  content.appendChild(notice({ title: 'Loading profiles', message: 'Please wait a moment.', tone: 'info' }));

  try {
    const result = await getProfiles();
    const profiles = Array.isArray(result.data) ? result.data : [];
    clear(content);

    if (result.source === 'mock') {
      content.appendChild(el('div', { style: 'margin-bottom: 16px;' },
        notice({ tone: 'warn', title: 'Sample data', message: 'These are sample profiles for UI preview.' })
      ));
    }

    if (profiles.length === 0) {
      content.appendChild(notice({
        tone: 'info',
        title: 'No profiles available',
        message: 'When the local backend is connected, profiles created on this device will appear here.',
      }));
      return;
    }

    const grid = el('div', { className: 'card-grid' });
    const active = getState().activeProfile;

    for (const profile of profiles) {
      const isActive = active && active.id === profile.id;
      const card = el('article', { className: 'card action-card' },
        el('div', { style: 'display:flex; justify-content:space-between; gap:12px; width:100%; align-items:flex-start;' },
          el('div', {},
            el('h2', { className: 'card-title', text: profile.name }),
            el('p', { className: 'card-meta', text: profile.gradeLabel || profile.gradeBand || 'Grade not set' }),
          ),
          isActive ? el('span', { className: 'badge', text: 'Selected' }) : null
        ),
        el('p', { className: 'card-text', style: 'margin-top: 12px;', text: 'Use this profile for lessons and progress on this device.' }),
        el('button', {
          className: isActive ? 'btn btn-secondary' : 'btn btn-primary',
          type: 'button',
          text: isActive ? 'Selected' : 'Use this profile',
          disabled: isActive,
          onClick: async () => {
            await handleSelect(profile, content);
          },
        })
      );
      grid.appendChild(card);
    }

    content.appendChild(grid);
  } catch (err) {
    clear(content);
    content.appendChild(notice({
      tone: 'error',
      title: 'Could not load profiles',
      message: 'Check that the local backend is running, or turn on mock data in Settings to preview this screen.',
    }));
  }
}

async function handleSelect(profile, content) {
  try {
    await selectProfile(profile.id);
    // Update UI state locally; backend remains source of truth.
    setActiveProfile(profile);
    // Re-render by navigating to same route.
    window.location.hash = '#/profiles';
  } catch (err) {
    content.prepend(notice({
      tone: 'error',
      title: 'Could not select profile',
      message: 'Please try again.',
    }));
  }
}
