(() => {
  if (window.__byteReferenceUI) return;
  window.__byteReferenceUI = true;
  const categoryPages = /* BYTE_NAVIGATION */ {"Cache":"/reference/cache","Cryptography":"/reference/crypt","Filesystem":"/reference/filesystem","Console":"/reference/console","Drawing":"/reference/drawing","Input":"/reference/input","Instances":"/reference/instances","Reflection":"/reference/reflection","Scripts":"/reference/scripts","Signals":"/reference/signals","WebSocket":"/reference/websocket","HTTP":"/reference/http","RakNet":"/reference/raknet","Closures":"/reference/closures","Debug":"/reference/debug","Metatables":"/reference/metatables","Environment":"/reference/runtime","File dialogs":"/reference/dialogs","Hooks (oth)":"/reference/oth","Actors":"/reference/actors"};
  const media = window.matchMedia('(prefers-reduced-motion: reduce)');
  const normalize = value => value.replace(/\/index\/?$/, '').replace(/\/$/, '') || '/';
  let queued = false;
  let lastPage;
  let pageAnimation;

  function refresh() {
    queued = false;
    const current = normalize(window.location.pathname);
    for (const button of document.querySelectorAll('#sidebar li[data-title] > button[aria-expanded], #mobile-nav-content li[data-title] > button[aria-expanded]')) {
      const row = button.parentElement;
      const title = row.getAttribute('data-title') || button.querySelector('span')?.textContent?.trim();
      if (!title || !Object.hasOwn(categoryPages, title)) continue;
      const href = categoryPages[title];
      row.classList.add('byte-nav-category');
      button.setAttribute('aria-label', `Toggle ${title}`);
      let link = Array.from(row.children).find(child => child.matches('a.byte-category-link'));
      if (!link) {
        link = document.createElement('a');
        link.className = 'byte-category-link';
        row.insertBefore(link, button);
      }
      if (link.textContent !== title) link.textContent = title;
      link.setAttribute('href', href);
      if (current === href) link.setAttribute('aria-current', 'page');
      else link.removeAttribute('aria-current');
      for (const item of row.querySelectorAll(':scope > ul > li')) {
        const pageLink = item.querySelector(':scope > a');
        if (pageLink && normalize(pageLink.getAttribute('href')) === href) item.hidden = true;
      }
    }
    const content = document.querySelector('#content');
    const page = content?.getAttribute('data-page-href');
    if (page && page !== lastPage) {
      lastPage = page;
      pageAnimation?.cancel();
      if (!media.matches && typeof content.animate === 'function') {
        pageAnimation = content.animate([
          {opacity: 0, transform: 'translateY(4px)'},
          {opacity: 1, transform: 'translateY(0)'},
        ], {duration: 180, easing: 'ease-out'});
      }
    }
  }
  function schedule() {
    if (queued) return;
    queued = true;
    requestAnimationFrame(refresh);
  }
  const observer = new MutationObserver(schedule);
  observer.observe(document.documentElement, {
    childList: true, subtree: true, attributes: true,
    attributeFilter: ['data-page-href', 'data-nav-href'],
  });
  window.addEventListener('popstate', schedule);
  media.addEventListener?.('change', () => { if (media.matches) pageAnimation?.cancel(); });
  refresh();
})();
