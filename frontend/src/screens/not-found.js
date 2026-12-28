import { pageHeader, el } from '../components/ui.js';

export async function render(container) {
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Not found',
      title: 'Page not found',
      lead: 'The page you asked for is not available.',
    }),
    el('div', { className: 'card' },
      el('p', { className: 'card-text', text: 'You can go back to the home screen to continue.' }),
      el('a', { className: 'btn btn-primary', href: '#/home', text: 'Go to home' }),
    ),
  );
  container.appendChild(page);
}
