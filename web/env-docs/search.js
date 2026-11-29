// Local search for the static export at docs.projectbyte.cc. Mintlify's own
// search needs its hosted backend and only shows "Run mint login" here, so its
// entry points (header button, Ctrl/Cmd+K) open this dialog instead. The index
// is /search-index.json, written by scripts/export-site.mjs.
(() => {
  if (window.__byteSearch) return;
  window.__byteSearch = true;

  const MAX_RESULTS = 12;
  let entries = null;
  let loading = null;
  let root = null;
  let input = null;
  let list = null;
  let results = [];
  let active = 0;

  const load = () => {
    loading ??= fetch('/search-index.json')
      .then((r) => (r.ok ? r.json() : []))
      .catch(() => [])
      .then((data) => {
        entries = data.map((e) => ({ ...e, key: e.t.toLowerCase(), aliases: e.a.map((a) => a.toLowerCase()), text: `${e.d} ${e.s}`.toLowerCase() }));
        render();
      });
    return loading;
  };

  // Names first: exact > prefix > alias > substring, then descriptions. Every
  // term has to hit somewhere.
  const score = (e, terms) => {
    let total = 0;
    for (const term of terms) {
      let best = 0;
      if (e.key === term) best = 100;
      else if (e.key.startsWith(term)) best = 80;
      else if (e.aliases.some((a) => a === term)) best = 75;
      else if (e.aliases.some((a) => a.startsWith(term))) best = 60;
      else if (e.key.includes(term)) best = 50;
      else if (e.aliases.some((a) => a.includes(term))) best = 40;
      else if (e.text.includes(term)) best = 15;
      if (!best) return 0;
      total += best;
    }
    // shorter names win ties so "getgc" beats "getgcobjects" style matches
    return total - e.key.length * 0.01;
  };

  const el = (tag, cls, text) => {
    const node = document.createElement(tag);
    if (cls) node.className = cls;
    if (text) node.textContent = text;
    return node;
  };

  const go = (href) => {
    close();
    window.location.assign(href);
  };

  function render() {
    if (!list) return;
    list.replaceChildren();
    const terms = input.value.trim().toLowerCase().split(/\s+/).filter(Boolean);

    if (!entries) {
      list.append(el('li', 'byte-search-empty', 'Loading…'));
      return;
    }
    if (!terms.length) {
      list.append(el('li', 'byte-search-empty', 'Type a function or library name, e.g. hookfunction or raknet.'));
      results = [];
      return;
    }

    results = entries
      .map((e) => ({ e, s: score(e, terms) }))
      .filter((r) => r.s > 0)
      .sort((a, b) => b.s - a.s)
      .slice(0, MAX_RESULTS)
      .map((r) => r.e);
    active = 0;

    if (!results.length) {
      list.append(el('li', 'byte-search-empty', `No results for "${input.value.trim()}"`));
      return;
    }

    results.forEach((e, i) => {
      const item = el('li', 'byte-search-item');
      item.id = `byte-search-${i}`;
      item.setAttribute('role', 'option');
      const head = el('div', 'byte-search-head');
      head.append(el('span', 'byte-search-title', e.t));
      if (e.s) head.append(el('span', 'byte-search-section', e.s));
      item.append(head);
      if (e.d) item.append(el('div', 'byte-search-desc', e.d));
      item.addEventListener('mousemove', () => setActive(i));
      item.addEventListener('click', () => go(e.h));
      list.append(item);
    });
    setActive(0);
  }

  function setActive(i) {
    if (!results.length) return;
    active = (i + results.length) % results.length;
    list.querySelectorAll('.byte-search-item').forEach((node, n) => node.classList.toggle('is-active', n === active));
    const current = list.querySelector('.is-active');
    input.setAttribute('aria-activedescendant', current ? current.id : '');
    current?.scrollIntoView({ block: 'nearest' });
  }

  function build() {
    const style = el('style');
    style.textContent = `
      .byte-search-overlay { position: fixed; inset: 0; z-index: 1000; display: flex; justify-content: center; align-items: flex-start; padding: 12vh 16px 16px; background: rgba(0, 0, 0, 0.6); }
      .byte-search-overlay[hidden] { display: none; }
      .byte-search-panel { width: 100%; max-width: 620px; background: #0c0c0c; border: 1px solid #252525; border-radius: 12px; overflow: hidden; box-shadow: 0 24px 64px rgba(0, 0, 0, 0.6); }
      .byte-search-input { width: 100%; padding: 16px 18px; background: transparent; border: 0; border-bottom: 1px solid #252525; color: #f5f5f5; font-size: 15px; outline: none; }
      .byte-search-input::placeholder { color: #737373; }
      .byte-search-list { list-style: none; margin: 0; padding: 6px; max-height: min(60vh, 520px); overflow-y: auto; }
      .byte-search-item { padding: 10px 12px; border-radius: 8px; cursor: pointer; }
      .byte-search-item.is-active { background: #191919; }
      .byte-search-head { display: flex; align-items: baseline; justify-content: space-between; gap: 12px; }
      .byte-search-title { color: #f5f5f5; font-family: ui-monospace, SFMono-Regular, Consolas, monospace; font-size: 13.5px; }
      .byte-search-section { color: #737373; font-size: 12px; white-space: nowrap; }
      .byte-search-desc { color: #a3a3a3; font-size: 13px; margin-top: 3px; line-height: 1.45; }
      .byte-search-empty { padding: 14px 12px; color: #737373; font-size: 13px; }
    `;
    document.head.append(style);

    root = el('div', 'byte-search-overlay');
    root.hidden = true;
    const panel = el('div', 'byte-search-panel');
    panel.setAttribute('role', 'dialog');
    panel.setAttribute('aria-modal', 'true');
    panel.setAttribute('aria-label', 'Search the documentation');
    input = el('input', 'byte-search-input');
    input.type = 'search';
    input.placeholder = 'Search functions and libraries…';
    input.setAttribute('role', 'combobox');
    input.setAttribute('aria-expanded', 'true');
    input.setAttribute('aria-controls', 'byte-search-list');
    input.autocomplete = 'off';
    input.spellcheck = false;
    list = el('ul', 'byte-search-list');
    list.id = 'byte-search-list';
    list.setAttribute('role', 'listbox');
    panel.append(input, list);
    root.append(panel);
    document.body.append(root);

    root.addEventListener('mousedown', (e) => { if (e.target === root) close(); });
    input.addEventListener('input', render);
    input.addEventListener('keydown', (e) => {
      if (e.key === 'ArrowDown') { e.preventDefault(); setActive(active + 1); }
      else if (e.key === 'ArrowUp') { e.preventDefault(); setActive(active - 1); }
      else if (e.key === 'Enter' && results[active]) { e.preventDefault(); go(results[active].h); }
      else if (e.key === 'Escape') { e.preventDefault(); close(); }
    });
  }

  function open(prefill = '') {
    if (!root || !root.isConnected) build();
    root.hidden = false;
    if (prefill) input.value = prefill;
    input.focus();
    input.select();
    load();
    render();
  }

  function close() {
    if (root) root.hidden = true;
  }

  const isSearchTrigger = (target) =>
    target instanceof Element && target.closest('#search-bar-entry, #search-bar-entry-mobile, button[aria-label="Open search"]');

  document.addEventListener('click', (e) => {
    if (!isSearchTrigger(e.target)) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    open();
  }, true);

  window.addEventListener('keydown', (e) => {
    if ((e.metaKey || e.ctrlKey) && !e.altKey && (e.key || '').toLowerCase() === 'k') {
      e.preventDefault();
      e.stopImmediatePropagation();
      if (root && !root.hidden) close();
      else open();
    }
  }, true);

  // Fallback for any other path into Mintlify's dialog: hide it and open ours.
  new MutationObserver(() => {
    for (const dialog of document.querySelectorAll('[role="dialog"]')) {
      if (dialog.dataset.byteSearchHandled || dialog.closest('.byte-search-overlay') || !/mint login/i.test(dialog.textContent || '')) continue;
      dialog.dataset.byteSearchHandled = '1';
      const typed = dialog.querySelector('input')?.value || '';
      const layer = dialog.closest('[role="presentation"]') || dialog;
      layer.style.display = 'none';
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
      open(typed);
    }
  }).observe(document.documentElement, { childList: true, subtree: true });
})();
