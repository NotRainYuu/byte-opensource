# Byte API reference

Reference-only Mintlify site with a black/white dark theme, 18 expandable library categories, function-card directories, and 185 individual function/method pages covering 250 native callable names through aliases.

Every function page contains a signature, aliases, typed argument fields with required/optional/default markers, return fields, relevant behavior, and an example. Related object fields and option tables remain reference pages. The website contains no guide or recipe sections.

## Preview

Requires Node.js 20.17+; dependencies are pinned.

```powershell
cd mintlify-docs
npm ci
npm run dev
```

Open the localhost URL printed by Mintlify. Start at `/introduction`, select a library, then select a function.

## Check and maintain

```powershell
npm run generate
npm run check
npm run validate
npm run links
```

With the preview running in a second terminal, `npm run check:preview` checks all rendered routes and function sections. Browser layout and Roblox execution are separate checks.

`npm run check:ui` checks the custom sidebar against the rendered HTML in a DOM environment: independent title links and disclosure events, no duplicate visible overview rows, soft active styling, borderless square code blocks, repeat initialization, and reduced-motion animation behavior. Mintlify's native group root is deliberately omitted because it forces disclosure navigation; `ui.js` adds separate category title links using the generated category map.

Source contracts were reviewed on 2026-10-12 against native registration order, argument handling, defaults, return counts, aliases, object fields, and supporting C++/Luau helpers. The reference includes the corrected HWID failure value, non-function closure predicates, integer-converted random sizes, raw LZ4 blocks, global versus host debug traceback behavior, Drawing rotation, and console actions.

These are source and website checks. Examples have not been executed inside Roblox. Screenshot comparison, native browser interaction, mobile layout, and search/copy behavior have not been visually tested; the sidebar checks use a DOM environment.

- `scripts/catalog.mjs`: native function contracts and examples.
- `scripts/reference-model.mjs`: categories, grouped aliases, console actions, and returned-object methods.
- `scripts/fields.mjs`: argument descriptions and return fields.
- `scripts/supplements.mjs`: related object/option contracts.
- `scripts/generate.mjs`: function pages, directories, navigation, and coverage manifest.
- `api-manifest.json`: source hashes and callable-to-page mapping.

Generation and source checks require the parent native repository. Mintlify hosting and its build/link checks use the committed documentation files. `scripts/links.mjs` runs the pinned Mintlify link graph with a Windows directory-separator normalization fix; it does not ignore broken links or modify installed dependencies.

Hosted at https://docs.projectbyte.cc as its own Vercel project (root directory `env-docs`). `npm run build:site` runs `mint export` and extracts the static site into `out/` without the preview server or `scripts/`; `vercel.json` redirects every other host to docs.projectbyte.cc.

`assets/logo.png` supplies the header logo and browser favicon. The header's Discord icon links to `https://discord.gg/xbyte`.
