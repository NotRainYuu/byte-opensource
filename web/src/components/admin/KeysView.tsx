import { AlertTriangle, Ban, CheckCircle2, Clock, Copy, Fingerprint, KeyRound, LockKeyhole, StickyNote, Trash2, User, X } from "lucide-react";
import { useCallback, useEffect, useState } from "react";
import { Badge } from "@/components/ui/Badge";
import { Button } from "@/components/ui/Button";
import { Field } from "@/components/ui/Field";
import { Select, type Opt } from "@/components/ui/Select";
import { Spinner } from "@/components/ui/Spinner";
import { useToast } from "@/components/ui/Toast";
import { api, ApiError, type AdminLicense } from "@/lib/api";
import { formatDate, formatDateTime, formatDuration, formatRelative } from "@/lib/format";
import { useAdmin } from "./context";
import {
  copyText,
  CopyButton,
  Drawer,
  EmptyRow,
  FilterChips,
  InfoGrid,
  Modal,
  Pager,
  rowCls,
  SearchBox,
  SectionTitle,
  StatusBadge,
  tableCls,
  tableWrap,
  tdCls,
  thCls,
} from "./ui";

const PAGE = 25;

type StatusFilter = "" | "active" | "expired" | "disabled" | "blacklisted";
const STATUS: { id: StatusFilter; label: string }[] = [
  { id: "", label: "All" },
  { id: "active", label: "Active" },
  { id: "expired", label: "Expired" },
  { id: "disabled", label: "Disabled" },
  { id: "blacklisted", label: "Blacklisted" },
];
const SOURCES: Opt[] = [
  { value: "", label: "Any source" },
  { value: "paid", label: "Paid" },
  { value: "workink", label: "work.ink" },
  { value: "lootlabs", label: "LootLabs" },
];

export function KeysView({ onOpenKey, onChanged, reloadToken }: {
  onOpenKey: (key: string) => void;
  onChanged: () => void;
  reloadToken: number;
}) {
  const [status, setStatus] = useState<StatusFilter>("");
  const [source, setSource] = useState("");
  const [query, setQuery] = useState("");
  const [applied, setApplied] = useState("");
  const [offset, setOffset] = useState(0);
  const [rows, setRows] = useState<AdminLicense[] | null>(null);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [generating, setGenerating] = useState(false);

  useEffect(() => {
    const t = window.setTimeout(() => {
      setApplied(query.trim());
      setOffset(0);
    }, 300);
    return () => window.clearTimeout(t);
  }, [query]);

  const load = useCallback(async () => {
    setLoading(true);
    try {
      const r = await api.adminLicenses({ q: applied, status, source, limit: PAGE, offset });
      setRows(r.rows);
      setTotal(r.total);
      setError(null);
    } catch (e) {
      setError(e instanceof ApiError ? e.message : "Couldn't load keys.");
    } finally {
      setLoading(false);
    }
  }, [applied, status, source, offset, reloadToken]);

  useEffect(() => {
    void load();
  }, [load]);

  return (
    <div className="mt-6">
      <div className="flex flex-col gap-3 lg:flex-row lg:items-center lg:justify-between">
        <FilterChips items={STATUS} value={status} onChange={(s) => { setStatus(s); setOffset(0); }} />
        <div className="flex flex-wrap gap-2">
          <SearchBox value={query} onChange={setQuery} placeholder="Key, HWID, Discord, user or note" />
          <Select value={source} onChange={(v) => { setSource(v); setOffset(0); }} options={SOURCES} />
          <Button size="sm" icon={KeyRound} onClick={() => setGenerating(true)}>
            Generate
          </Button>
        </div>
      </div>

      {error && <p className="mt-5 text-sm text-rose-300">{error}</p>}

      <div className={tableWrap}>
        <table className={tableCls}>
          <thead>
            <tr>
              <th className={thCls}>Key</th>
              <th className={thCls}>Status</th>
              <th className={thCls}>Owner</th>
              <th className={thCls}>Expires</th>
              <th className={thCls}>Last used</th>
              <th className={thCls}>Created</th>
            </tr>
          </thead>
          <tbody>
            {rows === null ? (
              <EmptyRow colSpan={6}><Spinner className="mx-auto size-5" /></EmptyRow>
            ) : rows.length === 0 ? (
              <EmptyRow colSpan={6}>No keys match.</EmptyRow>
            ) : (
              rows.map((r) => (
                <tr key={r.key} className={rowCls} onClick={() => onOpenKey(r.key)}>
                  <td className={tdCls}>
                    <div className="flex items-center gap-1">
                      <span className="font-mono text-xs text-white">{r.key}</span>
                      <CopyButton text={r.key} label="Copy key" />
                    </div>
                    <div className="text-xs text-white/40">
                      <span className="capitalize">{r.tier_label}</span> · {r.source}
                      {r.notes ? ` · ${r.notes}` : ""}
                    </div>
                  </td>
                  <td className={tdCls}><StatusBadge status={r.status} blacklisted={r.blacklisted} /></td>
                  <td className={`${tdCls} text-white/70`}>
                    {r.account_username ?? (r.discord_username ? `@${r.discord_username}` : <span className="text-white/35">Unclaimed</span>)}
                  </td>
                  <td className={`${tdCls} text-white/60`}>
                    {r.expires_at ? formatDate(r.expires_at) : r.duration_days ? "On first launch" : "Never"}
                  </td>
                  <td className={`${tdCls} text-white/60`}>{r.last_seen ? formatRelative(r.last_seen) : "—"}</td>
                  <td className={`${tdCls} text-white/60`}>{formatDate(r.created_at)}</td>
                </tr>
              ))
            )}
          </tbody>
        </table>
      </div>
      <Pager offset={offset} pageSize={PAGE} total={total} loading={loading} onChange={setOffset} />

      <GenerateDialog open={generating} onClose={() => setGenerating(false)} onDone={onChanged} />
    </div>
  );
}

export function KeyDrawer({ keyId, onClose, onChanged, onOpenUser }: {
  keyId: string | null;
  onClose: () => void;
  onChanged: () => void;
  onOpenUser: (id: string) => void;
}) {
  const { confirm, showReset, run } = useAdmin();
  const [row, setRow] = useState<AdminLicense | null>(null);
  const [missing, setMissing] = useState(false);
  const [notes, setNotes] = useState("");
  const [customDays, setCustomDays] = useState("");

  const load = useCallback(async () => {
    if (!keyId) return;
    try {
      const r = await api.adminLicenses({ q: keyId, limit: 5 });
      const hit = r.rows.find((x) => x.key === keyId) ?? null;
      setRow(hit);
      setMissing(!hit);
      setNotes(hit?.notes ?? "");
    } catch {
      setMissing(true);
    }
  }, [keyId]);

  useEffect(() => {
    setRow(null);
    setMissing(false);
    setCustomDays("");
    void load();
  }, [load]);

  const refresh = () => { void load(); onChanged(); };
  const patch = (body: Record<string, unknown>, done: string) => run(() => api.adminUpdateLicense(row!.key, body), done, refresh);
  const extend = (days: number) => patch({ action: "extend", days }, `Added ${formatDuration(days).toLowerCase()}.`);

  return (
    <Drawer
      open={keyId !== null}
      onClose={onClose}
      title={<span className="font-mono text-base">{keyId}</span>}
      subtitle={row ? <span className="capitalize">{row.tier_label} · {row.source}</span> : null}
    >
      {missing ? (
        <p className="text-sm text-white/50">This key no longer exists.</p>
      ) : !row ? (
        <Spinner className="mx-auto mt-10 size-6 text-white/40" />
      ) : (
        <div className="space-y-8">
          <div className="flex flex-wrap items-center gap-2">
            <StatusBadge status={row.status} blacklisted={row.blacklisted} />
            {row.hwid ? <Badge tone="neutral">Bound to a PC</Badge> : <Badge tone="neutral">Not bound</Badge>}
            <Button
              variant="subtle"
              size="sm"
              icon={Copy}
              className="ml-auto"
              onClick={async () => { await copyText(row.key); }}
            >
              Copy key
            </Button>
          </div>

          <section>
            <SectionTitle>Add time</SectionTitle>
            <div className="flex flex-wrap gap-2">
              {[1, 7, 30, 90, 365].map((d) => (
                <Button key={d} variant="subtle" size="sm" icon={Clock} onClick={() => extend(d)}>
                  +{formatDuration(d)}
                </Button>
              ))}
            </div>
            <form
              className="mt-3 flex gap-2"
              onSubmit={(e) => {
                e.preventDefault();
                const d = parseInt(customDays, 10);
                if (d > 0 && d <= 3650) { void extend(d); setCustomDays(""); }
              }}
            >
              <input
                inputMode="numeric"
                value={customDays}
                onChange={(e) => setCustomDays(e.target.value.replace(/\D/g, ""))}
                placeholder="Custom days"
                className="h-9 w-36 rounded-full border border-white/10 bg-black/40 px-4 text-sm text-white placeholder:text-white/30 outline-none focus:border-white/30"
              />
              <Button type="submit" variant="subtle" size="sm" disabled={!customDays}>
                Add
              </Button>
            </form>
          </section>

          <section>
            <SectionTitle>Actions</SectionTitle>
            <div className="grid grid-cols-1 gap-2 sm:grid-cols-2">
              <Button
                variant="subtle"
                size="sm"
                icon={Fingerprint}
                onClick={() =>
                  confirm({
                    title: "Reset HWID?",
                    body: "The key unbinds from its PC and binds to the next one it runs on. Live sessions end.",
                    confirmLabel: "Reset HWID",
                    run: async () => { await patch({ action: "reset_hwid" }, "HWID reset."); },
                  })
                }
              >
                Reset HWID
              </Button>
              {row.account_id && (
                <Button
                  variant="subtle"
                  size="sm"
                  icon={LockKeyhole}
                  onClick={() =>
                    confirm({
                      title: `Reset ${row.account_username}'s password?`,
                      body: "They get signed out everywhere and you get a one-time link to send them.",
                      confirmLabel: "Reset password",
                      run: async () => {
                        try {
                          showReset(await api.adminResetPassword(row.key));
                        } catch (e) {
                          await run(() => Promise.reject(e), "");
                        }
                      },
                    })
                  }
                >
                  Reset password
                </Button>
              )}
              {row.account_id && (
                <Button variant="subtle" size="sm" icon={User} onClick={() => onOpenUser(row.account_id!)}>
                  Open user
                </Button>
              )}
              {row.disabled && !row.blacklisted ? (
                <Button variant="subtle" size="sm" icon={CheckCircle2} onClick={() => patch({ action: "enable" }, "Key enabled.")}>
                  Enable key
                </Button>
              ) : !row.blacklisted ? (
                <Button variant="subtle" size="sm" icon={Ban} onClick={() => patch({ action: "disable" }, "Key disabled.")}>
                  Disable key
                </Button>
              ) : null}
              {row.blacklisted ? (
                <Button variant="subtle" size="sm" icon={X} onClick={() => patch({ action: "unblacklist" }, "Removed from blacklist.")}>
                  Un-blacklist
                </Button>
              ) : (
                <Button
                  variant="danger"
                  size="sm"
                  icon={AlertTriangle}
                  onClick={() =>
                    confirm({
                      title: "Blacklist this key?",
                      body: "The key stops working right away and live sessions end. You can undo this later.",
                      confirmLabel: "Blacklist",
                      danger: true,
                      run: async () => { await patch({ action: "blacklist" }, "Key blacklisted."); },
                    })
                  }
                >
                  Blacklist
                </Button>
              )}
              <Button
                variant="danger"
                size="sm"
                icon={Trash2}
                onClick={() =>
                  confirm({
                    title: "Delete this key for good?",
                    body: <>This can't be undone. <span className="font-mono text-white/80">{row.key}</span> and its sessions are removed.</>,
                    confirmLabel: "Delete key",
                    danger: true,
                    run: async () => {
                      if (await run(() => api.adminDeleteLicense(row.key), "Key deleted.", onChanged)) onClose();
                    },
                  })
                }
              >
                Delete
              </Button>
            </div>
          </section>

          <section>
            <SectionTitle>Details</SectionTitle>
            <InfoGrid
              items={[
                ["Key", <span className="font-mono text-xs">{row.key}</span>, row.key],
                ["Type", <span className="capitalize">{row.tier} ({row.tier_label})</span>],
                ["Duration", formatDuration(row.duration_days)],
                ["Expires", row.expires_at ? formatDateTime(row.expires_at) : row.duration_days ? "Starts on first launch" : "Never"],
                ["User", row.account_username ?? "No account"],
                ["Discord", row.discord_username ? `@${row.discord_username}` : "—", row.discord_id ?? undefined],
                ["HWID", row.hwid ? <span className="font-mono text-xs">{row.hwid.slice(0, 16)}…</span> : "Not bound", row.hwid ?? undefined],
                ["Last IP", row.last_ip ? <span className="font-mono text-xs">{row.last_ip}</span> : "—", row.last_ip ?? undefined],
                ["Last used", row.last_seen ? formatDateTime(row.last_seen) : "Never"],
                ["Bound", row.bound_at ? formatDateTime(row.bound_at) : "—"],
                ["Created", formatDateTime(row.created_at)],
                ["Source", row.source],
              ]}
            />
          </section>

          <section>
            <SectionTitle>Notes</SectionTitle>
            <form
              className="flex gap-2"
              onSubmit={(e) => {
                e.preventDefault();
                void patch({ action: "set_notes", notes }, "Notes saved.");
              }}
            >
              <input
                value={notes}
                maxLength={500}
                onChange={(e) => setNotes(e.target.value)}
                placeholder="Only staff see this"
                className="h-9 min-w-0 flex-1 rounded-full border border-white/10 bg-black/40 px-4 text-sm text-white placeholder:text-white/30 outline-none focus:border-white/30"
              />
              <Button type="submit" variant="subtle" size="sm" icon={StickyNote} disabled={notes === (row.notes ?? "")}>
                Save
              </Button>
            </form>
          </section>
        </div>
      )}
    </Drawer>
  );
}

const TIER_OPTIONS: Opt[] = [
  { value: "user", label: "User" },
  { value: "weekly", label: "Weekly" },
  { value: "monthly", label: "Monthly" },
  { value: "lifetime", label: "Lifetime" },
];
const DURATION_OPTIONS: Opt[] = [
  { value: "1", label: "1 day" },
  { value: "3", label: "3 days" },
  { value: "7", label: "1 week" },
  { value: "30", label: "1 month" },
  { value: "90", label: "3 months" },
  { value: "180", label: "6 months" },
  { value: "365", label: "1 year" },
  { value: "0", label: "Lifetime" },
];

function GenerateDialog({ open, onClose, onDone }: { open: boolean; onClose: () => void; onDone: () => void }) {
  const toast = useToast();
  const [count, setCount] = useState(1);
  const [tier, setTier] = useState("user");
  const [days, setDays] = useState("30");
  const [notes, setNotes] = useState("");
  const [busy, setBusy] = useState(false);
  const [keys, setKeys] = useState<string[] | null>(null);

  const close = () => {
    setKeys(null);
    setNotes("");
    setCount(1);
    onClose();
  };

  async function submit() {
    setBusy(true);
    try {
      const d = parseInt(days, 10);
      const r = await api.adminGenerateKeys(count, tier, d === 0 ? null : d, notes || undefined);
      setKeys(r.keys);
      onDone();
    } catch (e) {
      toast.show({ tone: "error", title: e instanceof ApiError ? e.message : "Couldn't generate keys." });
    } finally {
      setBusy(false);
    }
  }

  return (
    <Modal open={open} onClose={close} title={keys ? `${keys.length} key${keys.length === 1 ? "" : "s"} ready` : "Generate keys"}>
      {keys ? (
        <div className="space-y-4">
          <ul className="max-h-72 space-y-2 overflow-y-auto">
            {keys.map((k) => (
              <li key={k} className="flex items-center justify-between gap-2 rounded-xl border border-white/[0.08] bg-black/30 px-3 py-2 font-mono text-xs text-white">
                <span className="truncate select-all">{k}</span>
                <CopyButton text={k} label="Copy key" />
              </li>
            ))}
          </ul>
          <div className="flex flex-wrap justify-end gap-2">
            <Button
              variant="subtle"
              size="sm"
              icon={Copy}
              onClick={async () => {
                const ok = await copyText(keys.join("\n"));
                toast.show({ tone: ok ? "success" : "error", title: ok ? "All keys copied." : "Clipboard access was blocked." });
              }}
            >
              Copy all
            </Button>
            <Button size="sm" onClick={close}>Done</Button>
          </div>
        </div>
      ) : (
        <form className="space-y-4" onSubmit={(e) => { e.preventDefault(); void submit(); }}>
          <div className="grid grid-cols-2 gap-3">
            <div>
              <span className="mb-2 block text-sm font-medium text-white/80">Type</span>
              <Select value={tier} onChange={setTier} options={TIER_OPTIONS} className="w-full [&>button]:w-full" />
            </div>
            <div>
              <span className="mb-2 block text-sm font-medium text-white/80">Duration</span>
              <Select value={days} onChange={setDays} options={DURATION_OPTIONS} className="w-full [&>button]:w-full" />
            </div>
          </div>
          <Field
            label="How many (1-100)"
            inputMode="numeric"
            value={String(count)}
            onChange={(e) => setCount(Math.max(1, Math.min(100, parseInt(e.target.value.replace(/\D/g, ""), 10) || 1)))}
          />
          <Field label="Note (optional)" placeholder="Who or what this batch is for" value={notes} maxLength={500} onChange={(e) => setNotes(e.target.value)} />
          <p className="text-xs text-white/40">Timed keys start counting from now.</p>
          <div className="flex justify-end gap-2">
            <Button variant="subtle" size="sm" onClick={close} disabled={busy}>Cancel</Button>
            <Button type="submit" size="sm" icon={KeyRound} loading={busy}>
              Generate {count}
            </Button>
          </div>
        </form>
      )}
    </Modal>
  );
}
