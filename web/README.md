# Byte website

Marketing site and web account area for Byte. Vite + React 19 + Tailwind v4, Motion for animation, Lenis for smooth scroll, OGL for the aurora.

```
npm install
npm run dev        # http://localhost:5173 (proxies /api to wrangler dev on :8787)
npm run build      # type-check + production build to dist/
npm run preview    # serve dist/ on :4173
```

## Layout

```
src/
  config/site.ts        links, download URL, API base, nav
  content/              every piece of copy and data the pages render
    environment.ts      Lua API list (transcribed from the executor source)
    features.ts         feature grid
    performance.ts      benchmark slots + built-in timings
    media.ts            screenshots, hero image, product video
    pricing.ts          plans
    comparison.ts       feature matrix
    faq.ts              FAQ groups
    changelog.ts        release notes
    community.ts        ticket types, "more from Byte"
  components/
    home/               one file per homepage section
    account/            sign-in, dashboard, panels
    layout/             navbar, footer
    ui/                 shared primitives (Button, TabList, Lightbox, Alert, ...)
  lib/                  router, API client, release manifest, formatting
  pages/                Home, Account, NotFound
public/_headers         security headers + CSP (Cloudflare Pages / Netlify)
```

Copy changes never need a component edit: change the file in `src/content/`.

## Adding content

**Screenshots.** Real launcher captures live in `assets/screens/` (executor, library, activation, account, settings). Keep new ones at a 14:9 ratio (1400x900 is ideal) so the gallery frame never changes height; they render without the drawn title bar because the capture already has the launcher's own. Put the file in `assets/` (e.g. `assets/screens/editor.png`), import it in `src/content/media.ts` and set `src` on the matching entry. Optional `callouts` draw numbered markers over the image (`x`/`y` in percent). Entries without `src` render a labelled wireframe of that launcher page, never a fake screenshot. Set `HERO_SCREENSHOT` to swap the hero's code sample for a real screenshot.

**Video.** In `PRODUCT_VIDEO` (`media.ts`) set either `src` (imported file or URL, mp4/webm) or `embedUrl` (e.g. `https://www.youtube-nocookie.com/embed/<id>`). Both show the poster and a play control first; the file or player only loads after the visitor clicks play. The trailer ships bundled at `assets/video/byte-trailer.mp4` (19 MB, 1920x1080, fast-start, under Cloudflare Pages' 25 MiB per-file limit) with its poster `byte-trailer-poster.jpg`, the end card from 1:07. To serve it from a CDN instead, set `src` to the URL.

**Benchmarks.** Fill `result` on an entry in `performance.ts` with the value, what it ran on and the date. Until then the card says "Awaiting a verified run" and shows the method.

**Pricing.** Set `price` on a plan (`"$4.99"`); `null` shows "Price in Discord". Add or remove plans freely. Plan benefits must stay true: the license server doesn't gate features by tier.

**Comparison.** Add a column to `COMPARISON_COLUMNS` with `external: true` to compare another product. Fill only cells you've verified; missing cells render "Not verified".

**Changelog.** Prepend an entry to `CHANGELOG`. The "Latest" badge comes from the live `version.json` the launcher's updater reads, so it stays right even if the notes lag.

**Download.** `DOWNLOAD_URL` in `config/site.ts` is `null`, so "Get Byte" opens the Discord. The release asset `github.com/user9127/byte-public/releases/latest/download/Byte.exe` currently 404s; set the URL once a release is published.

## Accounts

The account area talks to the **byte-license** worker (`/v1/web/*`), the same service and Neon database the DLL, the Byte app and byte-bot use. An account is one Discord user + a username/password + the license it runs on, and the Byte app signs in to the same account (`/v1/app/*`), so a key renewed in either place shows up in the other.

- **Sign up:** Continue with Discord → add a Byte license key (or take a free 24h key) → choose a username and password
- **Sign in:** username + password, or Discord (signs straight in when that Discord has an account)
- **Dashboard:** current key in full with copy, tier, live expiry countdown, PC binding, last launch, "running now", key history
- **Renewing:** "Use a different key" swaps in a bought key; when the key has expired, a free 24h key through work.ink (website link if `WORKINK_WEB_URL` is set on the worker, otherwise the app's Get Key button)
- **Security:** change password (signs out every other browser and the app), signed-in devices incl. the Byte app with revoke, recent activity, executor/External status from `api.projectbyte.cc/version`

### How it's wired in production

- `projectbyte.cc/api/*` is served by `api/proxy.js` (a Vercel Function) which forwards to `byte-license.bitofbyte.workers.dev`, so the session cookie is first-party. It passes the visitor's IP as `x-byte-client-ip` (plus `x-byte-proxy-secret` when `BYTE_PROXY_SECRET` is set on Vercel; set the same value as the worker secret `PROXY_SECRET` to make the worker trust only the proxy).
- `.env.production` sets `VITE_API_BASE=/api`. Unset (e.g. a fork without the worker), `/account` shows a "Coming soon" preview and makes no requests.
- `vercel.json` rewrites unknown paths to `index.html` so `/account` loads directly, and sets the security headers.
- Discord portal (byte-bot application → OAuth2 → Redirects) must list `https://projectbyte.cc/api/v1/web/discord/callback`.
- Free keys on the website need a work.ink link whose destination is `https://projectbyte.cc/account?workink={TOKEN}`; put its URL in the worker's `WORKINK_WEB_URL` var.

### Local end-to-end

```
# terminal 1 (byte-license): needs .dev.vars, see .dev.vars.example
npx wrangler dev
# terminal 2 (this repo)
npm run dev
```

Point `.dev.vars` at a Neon **branch**, not production. `npm test` in byte-license runs the account test suite against an in-process Postgres instead.

## Security model

- The browser never holds a bearer token. Sessions are `HttpOnly; Secure; SameSite=Lax` cookies; the database stores only a SHA-256 of the secret.
- Unsafe requests need an allowlisted `Origin` and an `X-Byte-Web` header (forces a CORS preflight). That's the CSRF defence.
- Discord OAuth state is single-use, hashed, 10-minute, and bound to the browser with a short-lived cookie.
- Passwords are stored as salted PBKDF2-SHA256 (100k iterations). Failed sign-ins return one generic message, unknown usernames cost the same work as wrong passwords, and 8 failures lock a username for 15 minutes. Sign-in, key checks, OAuth starts and session changes are also rate limited per IP.
- Only the account's own current key is returned in full; history keys are masked to their first and last groups. HWID hashes are never returned.
- Everything is audit-logged in the existing `audit_log` table.
- A strict CSP (no inline scripts, `frame-ancestors 'none'`) ships in `vercel.json`, mirrored in `public/_headers` for Cloudflare Pages / Netlify. If `VITE_API_BASE` is an absolute URL, add that origin to `connect-src` in both.

## Hosting

Deployed on Vercel from `main` (projectbyte.cc). Another host works for the marketing pages if it serves `index.html` for unknown paths; accounts additionally need `/api/*` forwarded to the worker the way `api/proxy.js` does.
