// Welcome: a short opening, once per launch. The mark fades in, the
// greeting types itself with the user's name, then it fades into the app.
// About 2 s end to end; a click or any key finishes it at once.

import { reducedMotion } from "./motion.js";
import { store } from "./store.js";
import { play, playKey } from "./sound.js";
import { getTheme } from "./theme.js";

function greeting() {
  const h = new Date().getHours();
  return h < 5 ? "Still up" : h < 12 ? "Good morning" : h < 18 ? "Good afternoon" : "Good evening";
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// UTF-8 bytes of a string as uppercase hex pairs (capped so long names fit).
const MAX_BYTES = 24;
function toHex(s) {
  return [...new TextEncoder().encode(s)].slice(0, MAX_BYTES).map((b) => b.toString(16).toUpperCase().padStart(2, "0"));
}

// Unhurried typing: a steady pace with a little human variance, and a
// breath after punctuation.
async function type(el, text, perChar, skip) {
  const keys = getTheme().welcomeKeys;
  for (const ch of text) {
    if (skip.done) { el.textContent = text; return; }
    el.textContent += ch;
    if (ch !== " " && keys !== "off") playKey(keys);
    const jitter = perChar * (0.8 + Math.random() * 0.4);
    await sleep(ch === "," || ch === "." ? perChar * 4 : jitter);
  }
}

// openWelcome() puts the curtain up at once (the boot screen); greet(name)
// types the greeting and dissolves into whatever is underneath; dismiss()
// leaves without a greeting (e.g. into the sign-in screen).
export function openWelcome() {
  const enabled = getTheme().welcome;
  const root = document.createElement("div");
  root.className = "welcome" + (enabled ? "" : " plain");
  root.innerHTML = enabled ? `
    <div class="wl-stage">
      <div class="wl-mark"><img src="/byte-logo.png" alt="" /></div>
      <h1 class="wl-greet"><span class="wl-text"></span><span class="wl-caret"></span></h1>
      <p class="wl-bytes" aria-hidden="true"></p>
    </div>` : "";
  document.body.append(root);

  const skip = { done: false };
  const finish = () => { skip.done = true; };
  root.addEventListener("pointerdown", finish);
  addEventListener("keydown", finish);
  const motion = enabled && !reducedMotion();
  const opened = (async () => {
    if (!enabled) return;
    if (!motion) { root.classList.add("show-all", "open"); return; }
    await new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
    root.classList.add("open");
    play("welcome");
    await sleep(120);
    root.classList.add("mark-in");
    await sleep(skip.done ? 0 : 350);
  })();

  async function leave() {
    removeEventListener("keydown", finish);
    root.classList.add("leave");
    await sleep(300);
    root.remove();
  }

  return {
    async greet(name) {
      await opened;
      if (enabled) {
        const who = (name || "").trim() || "there";
        root.setAttribute("aria-label", `${greeting()}, ${who}`);
        const text = root.querySelector(".wl-text");
        const bytesEl = root.querySelector(".wl-bytes");
        const hex = toHex(who);
        if (!motion) {
          text.textContent = `${greeting()}, ${who}.`;
          bytesEl.textContent = hex.join(" ");
          await sleep(700);
        } else {
          await type(text, `${greeting()}, `, 58, skip);
          const nameEl = document.createElement("b");
          text.append(nameEl);
          await sleep(skip.done ? 0 : 160);
          await type(nameEl, who, 64, skip);
          text.append(".");
          root.classList.add("line-in");
          // The twist: the name, as the bytes it is made of.
          for (const pair of hex) {
            if (skip.done) { bytesEl.textContent = hex.join(" "); break; }
            bytesEl.textContent += (bytesEl.textContent ? " " : "") + pair;
            await sleep(34);
          }
          await sleep(skip.done ? 120 : 650);
        }
      }
      await leave();
    },
    async dismiss() {
      await opened;
      await leave();
    },
  };
}

// Full opening in one call (used after signing in from the gate).
export async function playWelcome(name) {
  if (!getTheme().welcome) return;
  await openWelcome().greet(name);
}
