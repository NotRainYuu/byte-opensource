import { ChevronDown, ExternalLink, RefreshCw, RotateCcw, Save } from "lucide-react";
import { useCallback, useEffect, useMemo, useState } from "react";
import { Alert } from "@/components/ui/Alert";
import { Badge } from "@/components/ui/Badge";
import { Button } from "@/components/ui/Button";
import { Spinner } from "@/components/ui/Spinner";
import { VERSION_MANIFEST_URL } from "@/config/site";
import { api, ApiError, type AdminRelease, type ReleaseFieldKind } from "@/lib/api";
import { formatDateTime, formatRelative } from "@/lib/format";
import { useAdmin } from "./context";

type Field = { key: string; label: string; hint?: string };

const GROUPS: { title: string; blurb: string; fields: Field[]; advanced?: Field[] }[] = [
  {
    title: "Byte executor",
    blurb: "Raising the version makes every Byte.exe offer the update. Set it to down to warn users it's broken.",
    fields: [
      { key: "executor_version", label: "Version", hint: "e.g. 1.0.20. Must match the Byte.exe on the CDN." },
      { key: "executor_status", label: "Status" },
      { key: "executor_changelogs", label: "Changelog", hint: "Shown in the launcher and /status. Use none when there's nothing to say." },
    ],
  },
  {
    title: "Byte External",
    blurb: "Version the External launcher compares against. Change the download links only together with a new release.",
    fields: [
      { key: "external_version", label: "Version" },
      { key: "launcher_version", label: "Launcher version" },
      { key: "external_status", label: "Status" },
      { key: "external_changelogs", label: "Changelog" },
    ],
    advanced: [
      { key: "external_url", label: "ByteExternal.exe URL" },
      { key: "external_sha256", label: "ByteExternal.exe SHA-256" },
      { key: "launcher_url", label: "Launcher URL" },
      { key: "launcher_sha256", label: "Launcher SHA-256" },
      { key: "ui_url", label: "UI zip URL" },
      { key: "ui_sha256", label: "UI zip SHA-256" },
    ],
  },
  {
    title: "Roblox and UI",
    blurb: "The Roblox version Byte launches. Only change it when the module and emulator for that version are live, or attach breaks for everyone.",
    fields: [
      { key: "roblox_version", label: "Roblox version", hint: "version- followed by 16 hex characters" },
      { key: "ui_version", label: "Launcher UI version" },
      { key: "ui_min_executor_version", label: "Lowest Byte.exe that takes UI-only updates" },
    ],
  },
];

const PATTERNS: Record<ReleaseFieldKind, RegExp> = {
  semver: /^\d{1,4}\.\d{1,4}\.\d{1,6}$/,
  status: /^(up|down)$/,
  text: /^[\s\S]{0,1000}$/,
  url: /^https:\/\/\S{4,500}$/,
  sha256: /^[a-f0-9]{64}$/,
  roblox: /^version-[a-f0-9]{16}$/,
};

const LABELS = Object.fromEntries(GROUPS.flatMap((g) => [...g.fields, ...(g.advanced ?? [])]).map((f) => [f.key, f.label]));

export function ReleasesView() {
  const { confirm, run, canRelease } = useAdmin();
  const [release, setRelease] = useState<AdminRelease | null>(null);
  const [live, setLive] = useState<Record<string, string> | null>(null);
  const [draft, setDraft] = useState<Record<string, string>>({});
  const [error, setError] = useState<string | null>(null);
  const [openAdvanced, setOpenAdvanced] = useState(false);

  const load = useCallback(async () => {
    try {
      const [r, manifest] = await Promise.all([
        api.adminRelease(),
        fetch(`${VERSION_MANIFEST_URL}?t=${Date.now()}`, { cache: "no-store" }).then((x) => x.json() as Promise<Record<string, string>>),
      ]);
      setRelease(r);
      setLive(manifest);
      setDraft(manifest);
      setError(null);
    } catch (e) {
      setError(e instanceof ApiError ? e.message : "Couldn't load the release manifest.");
    }
  }, []);

  useEffect(() => {
    void load();
  }, [load]);

  const schema = release?.schema ?? {};
  const changes = useMemo(() => {
    if (!live) return [];
    return Object.keys(schema).filter((k) => (draft[k] ?? "") !== (live[k] ?? ""));
  }, [draft, live, schema]);
  const invalid = changes.filter((k) => !PATTERNS[schema[k]].test(draft[k] ?? ""));

  if (error) return <Alert tone="danger" className="mt-6" title="Releases unavailable">{error}</Alert>;
  if (!release || !live) return <Spinner className="mx-auto mt-12 size-6 text-white/40" />;

  const editable = canRelease && release.can_edit;

  const save = () =>
    confirm({
      title: `Publish ${changes.length} change${changes.length === 1 ? "" : "s"}?`,
      body: (
        <div className="space-y-3">
          <p>
            api.projectbyte.cc serves it within about 30 seconds. Launchers see it on their next update check, and
            Byte.exe reads the Roblox version when it starts.
          </p>
          <ul className="space-y-2">
            {changes.map((k) => (
              <li key={k} className="rounded-xl border border-white/[0.08] bg-black/30 px-3 py-2">
                <div className="text-xs text-white/45">{LABELS[k] ?? k}</div>
                <div className="mt-0.5 break-all font-mono text-xs">
                  <span className="text-white/40 line-through">{live[k] || "empty"}</span>
                  <span className="text-white/40"> → </span>
                  <span className="text-white">{draft[k] || "empty"}</span>
                </div>
              </li>
            ))}
          </ul>
        </div>
      ),
      confirmLabel: "Publish",
      run: async () => {
        const fields = Object.fromEntries(changes.map((k) => [k, draft[k]]));
        await run(() => api.adminSetRelease(fields), "Release updated.", () => window.setTimeout(() => void load(), 1500));
      },
    });

  const reset = (k: string) =>
    confirm({
      title: `Use the default ${LABELS[k]?.toLowerCase() ?? k}?`,
      body: "Removes the value set here, so the manifest falls back to the one baked into api.projectbyte.cc.",
      confirmLabel: "Use default",
      run: async () => {
        await run(() => api.adminSetRelease({ [k]: null }), "Override removed.", () => window.setTimeout(() => void load(), 1500));
      },
    });

  const renderField = (f: Field) => {
    const kind = schema[f.key];
    if (!kind) return null;
    const value = draft[f.key] ?? "";
    const changed = value !== (live[f.key] ?? "");
    const bad = changed && !PATTERNS[kind].test(value);
    const overridden = f.key in release.fields;
    const set = (v: string) => setDraft((d) => ({ ...d, [f.key]: v }));
    return (
      <div key={f.key} className={kind === "text" ? "sm:col-span-2" : ""}>
        <div className="mb-2 flex items-center gap-2">
          <span className="text-sm font-medium text-white/80">{f.label}</span>
          {changed && <Badge tone="brand">Edited</Badge>}
          {overridden && !changed && (
            <button
              type="button"
              disabled={!editable}
              onClick={() => reset(f.key)}
              title="Set from this panel. Click to go back to the default."
              className="inline-flex items-center gap-1 text-xs text-white/40 transition-colors hover:text-white disabled:pointer-events-none"
            >
              <RotateCcw className="size-3" /> Set here
            </button>
          )}
        </div>
        {kind === "status" ? (
          <div className="inline-flex rounded-full border border-white/10 bg-black/40 p-1">
            {(["up", "down"] as const).map((s) => (
              <button
                key={s}
                type="button"
                disabled={!editable}
                onClick={() => set(s)}
                aria-pressed={value === s}
                className={`rounded-full px-4 py-1.5 text-sm transition-colors disabled:cursor-not-allowed ${
                  value === s ? "bg-white text-black" : "text-white/60 hover:text-white"
                }`}
              >
                {s === "up" ? "Working" : "Down"}
              </button>
            ))}
          </div>
        ) : kind === "text" ? (
          <textarea
            value={value}
            disabled={!editable}
            maxLength={1000}
            rows={3}
            onChange={(e) => set(e.target.value)}
            className="w-full resize-y rounded-xl border border-white/10 bg-ink-800/80 px-4 py-3 text-sm text-white outline-none hover:border-white/20 focus:border-brand-400 disabled:opacity-60"
          />
        ) : (
          <input
            value={value}
            disabled={!editable}
            spellCheck={false}
            onChange={(e) => set(e.target.value.trim())}
            className={`h-11 w-full rounded-xl border bg-ink-800/80 px-4 text-sm text-white outline-none disabled:opacity-60 ${
              kind === "semver" ? "" : "font-mono text-xs"
            } ${bad ? "border-rose-400/50" : "border-white/10 hover:border-white/20 focus:border-brand-400"}`}
          />
        )}
        {bad ? (
          <p className="mt-1.5 text-xs text-rose-300">That doesn't look like a valid value.</p>
        ) : f.hint ? (
          <p className="mt-1.5 text-xs text-white/40">{f.hint}</p>
        ) : null}
      </div>
    );
  };

  return (
    <div className="mt-6 space-y-6">
      <div className="flex flex-col gap-3 sm:flex-row sm:items-center sm:justify-between">
        <p className="text-sm text-white/50">
          Live at{" "}
          <a href={VERSION_MANIFEST_URL} target="_blank" rel="noreferrer" className="inline-flex items-center gap-1 text-white/80 hover:text-white">
            api.projectbyte.cc/version <ExternalLink className="size-3" />
          </a>
          {release.updated_at ? ` · last changed here ${formatRelative(release.updated_at)} (${formatDateTime(release.updated_at)})` : ""}
        </p>
        <div className="flex gap-2">
          <Button variant="subtle" size="sm" icon={RefreshCw} onClick={() => void load()}>
            Reload
          </Button>
          {editable && (
            <>
              <Button variant="subtle" size="sm" disabled={changes.length === 0} onClick={() => setDraft(live)}>
                Discard
              </Button>
              <Button size="sm" icon={Save} disabled={changes.length === 0 || invalid.length > 0} onClick={save}>
                {changes.length === 0 ? "No changes" : `Publish ${changes.length}`}
              </Button>
            </>
          )}
        </div>
      </div>

      {!editable && (
        <Alert tone="info">Only developers can change release versions. You can see what's live.</Alert>
      )}

      {GROUPS.map((g) => (
        <section key={g.title} className="rounded-2xl border border-white/[0.08] bg-white/[0.02] p-5 sm:p-6">
          <h3 className="text-base font-semibold text-white">{g.title}</h3>
          <p className="mt-1 text-sm text-white/45">{g.blurb}</p>
          <div className="mt-5 grid grid-cols-1 gap-5 sm:grid-cols-2">{g.fields.map(renderField)}</div>
          {g.advanced && (
            <>
              <button
                type="button"
                onClick={() => setOpenAdvanced((v) => !v)}
                className="mt-5 inline-flex items-center gap-1.5 text-sm text-white/50 transition-colors hover:text-white"
              >
                <ChevronDown className={`size-4 transition-transform ${openAdvanced ? "rotate-180" : ""}`} />
                Download links and hashes
              </button>
              {openAdvanced && <div className="mt-4 grid grid-cols-1 gap-5 sm:grid-cols-2">{g.advanced.map(renderField)}</div>}
            </>
          )}
        </section>
      ))}
    </div>
  );
}
