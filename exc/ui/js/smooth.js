// Scrolling feel.
//
// smoothWheel: mouse-wheel notches glide to their target with a short eased
// deceleration instead of jumping. Trackpads and precision wheels send small
// pixel deltas and already scroll smoothly, so those pass through untouched.
//
// revealOnScroll: items fade and rise in once, the first time they scroll
// into view. Purely compositor work (opacity + transform).

import { reducedMotion } from "./motion.js";

const NOTCH = 50;        // deltas this size or larger come from a wheel notch
const EASE = 0.2;        // fraction of the remaining distance covered per frame

export function smoothWheel(el) {
  if (!el || el.dataset.smooth) return;
  el.dataset.smooth = "1";
  let target = 0;
  let raf = 0;

  // Stops when it arrives, when the target is no longer reachable (content
  // shrank, page hidden) or when the scroller did not move: a glide that
  // can't finish must never keep running.
  const step = () => {
    const max = el.scrollHeight - el.clientHeight;
    target = Math.max(0, Math.min(max, target));
    const before = el.scrollTop;
    const diff = target - before;
    if (Math.abs(diff) < 0.5 || max <= 0 || !el.isConnected || el.clientHeight === 0) {
      if (max > 0) el.scrollTop = target;
      raf = 0;
      return;
    }
    el.scrollTop = before + diff * EASE;
    if (Math.abs(el.scrollTop - before) < 0.1) { raf = 0; target = el.scrollTop; return; }
    raf = requestAnimationFrame(step);
  };

  el.addEventListener("wheel", (e) => {
    if (reducedMotion() || e.ctrlKey || e.shiftKey || e.deltaX) return;
    const lines = e.deltaMode === 1;
    const dy = lines ? e.deltaY * 40 : e.deltaY;
    if (!lines && Math.abs(dy) < NOTCH) return; // trackpad: native
    const max = el.scrollHeight - el.clientHeight;
    if (max <= 0) return;
    // Let an inner scroller that can still move take the wheel.
    const inner = e.target.closest?.("[data-smooth]");
    if (inner && inner !== el) return;
    e.preventDefault();
    if (!raf) target = el.scrollTop;
    target = Math.max(0, Math.min(max, target + dy * 1.1));
    if (!raf) raf = requestAnimationFrame(step);
  }, { passive: false });

  // Dragging the scrollbar or keyboard scrolling resets the glide target.
  el.addEventListener("scroll", () => { if (!raf) target = el.scrollTop; }, { passive: true });
}

export function revealOnScroll(root, selector) {
  if (!root || !("IntersectionObserver" in window)) return;
  root.classList.add("reveal-root");
  const io = new IntersectionObserver((entries) => {
    let n = 0;
    for (const en of entries) {
      if (!en.isIntersecting) continue;
      const el = en.target;
      el.style.transitionDelay = `${Math.min(n++, 6) * 35}ms`;
      el.classList.add("in");
      io.unobserve(el);
    }
  }, { root, rootMargin: "0px 0px -4% 0px", threshold: 0.01 });

  const watch = () => root.querySelectorAll(`${selector}:not(.in):not([data-rv])`).forEach((el) => {
    el.dataset.rv = "1";
    io.observe(el);
  });
  watch();
  new MutationObserver(watch).observe(root, { childList: true, subtree: true });
}

// Images fade in once decoded instead of popping.
export function fadeInImages(root, selector) {
  if (!root) return;
  root.addEventListener("load", (e) => {
    if (e.target.matches?.(selector)) e.target.classList.add("loaded");
  }, true);
  const markDone = () => root.querySelectorAll(`${selector}:not(.loaded)`).forEach((img) => { if (img.complete && img.naturalWidth) img.classList.add("loaded"); });
  markDone();
  new MutationObserver(markDone).observe(root, { childList: true, subtree: true });
}

export function initSmooth() {
  document.querySelectorAll(".sh-scroll-body, .page-scroll, .ver-main-content").forEach(smoothWheel);
  const hub = document.querySelector(".sh-scroll-body");
  revealOnScroll(hub, ".sh-card");
  fadeInImages(hub, ".sh-thumb-img");
}
