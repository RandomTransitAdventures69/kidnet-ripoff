import { el, pageHeader } from '../components/ui.js';
import { getState } from '../store.js';

const choices = [
  {
    icon: '🧸',
    title: 'My profile',
    text: 'Choose who is learning.',
    href: '#/profiles',
  },
  {
    icon: '📚✨',
    title: 'Pick a lesson',
    text: 'Find something new to learn.',
    href: '#/lessons',
  },
  {
    icon: '🏡',
    title: 'Grown-ups',
    text: 'Open parent controls.',
    href: '#/parent',
  },
];

export function render(container) {
  const profile = getState().activeProfile;
  const page = el('div', { className: 'page home-page' },
    pageHeader({
      kicker: 'Home',
      title: profile ? `Hi, ${profile.name}!` : 'Hi there! Ready to explore?',
      lead: 'Pick a button and let’s go!',
    }),
    el('div', { className: 'flight-banner', 'aria-hidden': 'true' }),
    el('div', { className: 'home-choices' },
      choices.map((choice) => el('a', {
        className: 'home-choice',
        href: choice.href,
      },
      el('span', { className: 'home-choice-icon', 'aria-hidden': 'true', text: choice.icon }),
      el('span', { className: 'home-choice-title', text: choice.title }),
      el('span', { className: 'home-choice-text', text: choice.text }),
      ))
    )
  );
  container.appendChild(page);
}
