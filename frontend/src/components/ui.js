/**
 * Small DOM helpers. No framework.
 */

export function el(tag, attrs = {}, ...children) {
  const node = document.createElement(tag);

  for (const [key, value] of Object.entries(attrs || {})) {
    if (value === false || value === null || value === undefined) continue;
    if (key === 'className') {
      node.className = value;
    } else if (key === 'text') {
      node.textContent = value;
    } else if (key === 'html') {
      // Only use with trusted static strings.
      node.innerHTML = value;
    } else if (key === 'dataset') {
      for (const [dKey, dValue] of Object.entries(value)) {
        node.dataset[dKey] = String(dValue);
      }
    } else if (key.startsWith('on') && typeof value === 'function') {
      node.addEventListener(key.slice(2).toLowerCase(), value);
    } else if (key === 'aria' && typeof value === 'object') {
      for (const [aKey, aValue] of Object.entries(value)) {
        node.setAttribute(`aria-${aKey}`, String(aValue));
      }
    } else {
      node.setAttribute(key, value === true ? '' : String(value));
    }
  }

  appendChildren(node, children);
  return node;
}

export function appendChildren(node, children) {
  const flat = children.flat(Infinity);
  for (const child of flat) {
    if (child === null || child === undefined || child === false) continue;
    if (typeof child === 'string' || typeof child === 'number') {
      node.appendChild(document.createTextNode(String(child)));
    } else {
      node.appendChild(child);
    }
  }
  return node;
}

export function clear(node) {
  while (node.firstChild) node.removeChild(node.firstChild);
  return node;
}

export function setText(id, value) {
  const node = document.getElementById(id);
  if (node) node.textContent = value;
}

export function escapeHtml(value) {
  return String(value)
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;')
    .replaceAll("'", '&#39;');
}

export function pageHeader({ kicker, title, lead }) {
  return el('header', { className: 'page-header' },
    kicker ? el('p', { className: 'page-kicker', text: kicker }) : null,
    el('h1', { className: 'page-title', text: title }),
    lead ? el('p', { className: 'page-lead', text: lead }) : null,
  );
}

export function notice({ title, message, tone = 'info' }) {
  return el('div', { className: `notice notice-${tone}`, role: tone === 'error' ? 'alert' : 'status' },
    title ? el('p', { className: 'notice-title', text: title }) : null,
    typeof message === 'string' ? el('p', { text: message }) : message,
  );
}
