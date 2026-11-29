import { $, $$ } from "./dom.js";
import { reducedMotion } from "./motion.js";
import { liquidPill } from "./spring.js";
import { state, DISCORD_INVITE } from "./state.js";
import { bridgePost } from "./bridge.js";
import { toast } from "./toast.js";
import { emit } from "./bus.js";

export const PAGE_IDS = ["execution", "library", "versions", "accounts", "ai", "settings", "console", "dashboard"];
const html = document.documentElement;
const timers = new WeakMap();
let lastPageBeforeConsole = "execution";

export function toggleConsole() {
  if (state.page === "console") {
    goToPage(lastPageBeforeConsole || "execution");
  } else {
    lastPageBeforeConsole = state.page;
    goToPage("console");
  }
}

const pageEl = (id) => $(`.page[data-page="${id}"]`);
let movePill = null;

function syncNav(instant = false) {
  let activeItem = null;
  for (const n of $$(".nav-item[data-page]")) {
    const on = n.dataset.page === state.page;
    n.classList.toggle("active", on);
    if (on) { n.setAttribute("aria-current", "page"); activeItem = n; }
    else n.removeAttribute("aria-current");
  }
  const ind = $("#nav-indicator");
  if (ind) {
    if (activeItem) {
      ind.style.display = "";
      movePill ??= liquidPill(ind, { axis: "x" });
      movePill(activeItem, { instant });
    } else {
      ind.style.display = "none";
    }
  }
}

export function goToPage(p, { instant = false, replay = false } = {}) {
  if (!PAGE_IDS.includes(p)) return;
  const from = state.page;
  if (p === from && !replay) return;
  state.page = p;
  syncNav(instant);

  const toEl = pageEl(p);
  const fromEl = pageEl(from);
  const dir = PAGE_IDS.indexOf(p) >= PAGE_IDS.indexOf(from) ? 1 : -1;
  const animated = !instant && !reducedMotion();
  // Pages slide in from the side of the icon they were opened from.
  toEl.style.setProperty("--enter-x", `${dir * 12}px`);

  if (fromEl && fromEl !== toEl) {
    fromEl.style.setProperty("--leave-y", `${-dir * 8}px`);
    fromEl.classList.remove("active", "entering");
    clearTimeout(timers.get(fromEl));
    if (animated) {
      fromEl.classList.add("leaving");
      timers.set(fromEl, setTimeout(() => fromEl.classList.remove("leaving"), 10));
    }
  }

  clearTimeout(timers.get(toEl));
  toEl.classList.remove("leaving");
  toEl.classList.add("active");
  if (animated) {
    toEl.classList.remove("entering");
    void toEl.offsetWidth; 
    toEl.classList.add("entering");
    timers.set(toEl, setTimeout(() => toEl.classList.remove("entering"), 280));
  }

  try { history.replaceState(null, "", `#${p}`); } catch {  }
  emit("page", { from, to: p });
}

export function initNav() {
  const scroll = $("#nav-scroll");

  scroll.addEventListener("click", async (e) => {
    const n = e.target.closest(".nav-item");
    if (!n) return;
    if (n.classList.contains("external")) {
      const r = await bridgePost("/open-url", { url: n.dataset.url || DISCORD_INVITE });
      if (!r?.ok) toast("Could not open the browser.", "err");
      return;
    }
    goToPage(n.dataset.page);
  });

  scroll.addEventListener("keydown", (e) => {
    if (e.key !== "ArrowRight" && e.key !== "ArrowLeft") return;
    const items = $$(".nav-item", scroll);
    const i = items.indexOf(document.activeElement);
    if (i === -1) return;
    e.preventDefault();
    items[(i + (e.key === "ArrowRight" ? 1 : -1) + items.length) % items.length].focus();
  });

  $("#sidebar-identity").addEventListener("click", (e) => {
    const btn = e.currentTarget; // cleared once the event finishes dispatching
    // detail 0 = Enter/Space: put focus in the menu so arrows work at once.
    const focusFirst = e.detail === 0;
    import("./account.js").then((m) => m.openAccountMenu(btn, { focusFirst }));
  });
  new ResizeObserver(() => syncNav(true)).observe(scroll);

  syncNav(true);

  const initial = (location.hash || "").replace(/^#/, "");
  if (PAGE_IDS.includes(initial) && initial !== state.page) goToPage(initial, { instant: true });

}
