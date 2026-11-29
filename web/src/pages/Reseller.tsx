import {
  Activity,
  Check,
  ChevronLeft,
  ChevronRight,
  Copy,
  Download,
  Gift,
  KeyRound,
  RefreshCw,
  RotateCcw,
  Search,
  Send,
  StickyNote,
  Store,
  Undo2,
  Users,
} from "lucide-react";
import { useCallback, useEffect, useMemo, useState, type FormEvent, type ReactNode } from "react";
import { Alert } from "@/components/ui/Alert";
import { Badge, type BadgeTone } from "@/components/ui/Badge";
import { Button } from "@/components/ui/Button";
import { Field } from "@/components/ui/Field";
import { Select, type Opt } from "@/components/ui/Select";
import { Spinner } from "@/components/ui/Spinner";
import { TabList } from "@/components/ui/TabList";
import { useToast } from "@/components/ui/Toast";
import { DISCORD_URL } from "@/config/site";
import {
  api,
  ApiError,
  type ResellerCustomer,
  type ResellerEvent,
  type ResellerFilter,
  type ResellerGiveResult,
  type ResellerKeyAction,
  type ResellerLicense,
  type ResellerOverview,
} from "@/lib/api";
import { formatDate, formatDateTime, formatDuration, formatRelative } from "@/lib/format";

const PAGE_SIZE = 25;
const SNOWFLAKE = /^\d{15,21}$/;

type Gate =
  | { kind: "loading" }
  | { kind: "ready" }
  | { kind: "signed-out" }
  | { kind: "forbidden"; reason: string; message?: string }
  | { kind: "error"; message: string };

const FILTERS: { id: ResellerFilter; label: string; stat?: keyof ResellerOverview["stats"] }[] = [
  { id: "all", label: "All", stat: "total" },
  { id: "fresh", label: "Fresh", stat: "fresh" },
  { id: "given", label: "Given", stat: "given" },
  { id: "unredeemed", label: "Unredeemed" },
  { id: "redeemed", label: "Redeemed", stat: "redeemed" },
  { id: "active", label: "Active", stat: "active" },
  { id: "expired", label: "Expired", stat: "expired" },
  { id: "blacklisted", label: "Blacklisted", stat: "blacklisted" },
  { id: "disabled", label: "Disabled", stat: "disabled" },
];

const VIEWS = [
  { id: "keys", label: "Keys", icon: KeyRound },
  { id: "customers", label: "Customers", icon: Users },
  { id: "activity", label: "Activity", icon: Activity },
] as const;
type View = (typeof VIEWS)[number]["id"];

const STATE_META: Record<ResellerLicense["state"], { label: string; tone: BadgeTone }> = {
  fresh: { label: "Fresh", tone: "brand" },
  given: { label: "Given", tone: "warning" },
  redeemed: { label: "Redeemed", tone: "success" },
};

const ACTION_LABELS: Record<string, string> = {
  give: "Gave a key",
  note: "Edited a note",
  reset_hwid: "Reset a HWID",
  reclaim: "Reclaimed a key",
  resend: "Resent a key by DM",
  export: "Exported keys",
};

const actionLabel = (action: string) =>
  ACTION_LABELS[action] ?? action.replace(/_/g, " ").replace(/^./, (c) => c.toUpperCase());

function forbiddenText(reason: string, message?: string) {
  if (reason === "missing_role") return "You need the Reseller role in the Byte Discord to use this panel.";
  if (reason === "not_in_guild") return "The Discord account linked to your Byte account isn't in the Byte Discord. Join it, then ask staff for the Reseller role.";
  if (reason === "no_discord") return message ?? "Link Discord to your Byte account first.";
  return "The reseller panel couldn't confirm your Reseller role right now. Try again in a minute.";
}

async function copyText(text: string) {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch {
    return false;
  }
}

export default function Reseller() {
  const toast = useToast();
  const [gate, setGate] = useState<Gate>({ kind: "loading" });
  const [overview, setOverview] = useState<ResellerOverview | null>(null);
  const [view, setView] = useState<View>("keys");

  const [filter, setFilter] = useState<ResellerFilter>("all");
  const [query, setQuery] = useState("");
  const [appliedQuery, setAppliedQuery] = useState("");
  const [offset, setOffset] = useState(0);
  const [rows, setRows] = useState<ResellerLicense[]>([]);
  const [total, setTotal] = useState(0);
  const [listLoading, setListLoading] = useState(false);
  const [busyKey, setBusyKey] = useState<string | null>(null);

  const [customers, setCustomers] = useState<ResellerCustomer[] | null>(null);
  const [events, setEvents] = useState<ResellerEvent[] | null>(null);

  const onApiError = useCallback(
    (e: unknown) => {
      if (!(e instanceof ApiError)) {
        toast.show({ tone: "error", title: "Something went wrong. Try again." });
        return;
      }
      if (e.status === 401) setGate({ kind: "signed-out" });
      else if (e.status === 403) {
        const reason = typeof e.details?.reason === "string" ? e.details.reason : e.code;
        setGate({ kind: "forbidden", reason, message: e.message });
      } else toast.show({ tone: "error", title: e.message });
    },
    [toast],
  );

  const loadOverview = useCallback(async () => {
    try {
      setOverview(await api.resellerOverview());
      return true;
    } catch (e) {
      onApiError(e);
      return false;
    }
  }, [onApiError]);

  const loadList = useCallback(async () => {
    setListLoading(true);
    try {
      const r = await api.resellerLicenses({ filter, q: appliedQuery, limit: PAGE_SIZE, offset });
      setRows(r.rows);
      setTotal(r.total);
    } catch (e) {
      onApiError(e);
    } finally {
      setListLoading(false);
    }
  }, [filter, appliedQuery, offset, onApiError]);

  const loadCustomers = useCallback(async () => {
    try {
      setCustomers((await api.resellerCustomers()).customers);
    } catch (e) {
      onApiError(e);
    }
  }, [onApiError]);

  const loadEvents = useCallback(async () => {
    try {
      setEvents((await api.resellerActivity(100)).events);
    } catch (e) {
      onApiError(e);
    }
  }, [onApiError]);

  
  useEffect(() => {
    let cancelled = false;
    (async () => {
      try {
        const o = await api.resellerOverview();
        if (cancelled) return;
        setOverview(o);
        setGate({ kind: "ready" });
      } catch (e) {
        if (cancelled) return;
        if (e instanceof ApiError && (e.status === 401 || e.status === 403)) onApiError(e);
        else setGate({ kind: "error", message: e instanceof ApiError ? e.message : "Something went wrong loading the panel." });
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [onApiError]);

  useEffect(() => {
    if (gate.kind === "ready") void loadList();
  }, [gate.kind, loadList]);

  
  useEffect(() => {
    const next = query.trim();
    if (next === appliedQuery) return;
    const t = window.setTimeout(() => {
      setAppliedQuery(next);
      setOffset(0);
    }, 300);
    return () => window.clearTimeout(t);
  }, [query, appliedQuery]);

  useEffect(() => {
    if (gate.kind !== "ready") return;
    if (view === "customers") void loadCustomers();
    if (view === "activity") void loadEvents();
  }, [gate.kind, view, loadCustomers, loadEvents]);

  const refreshAll = useCallback(async () => {
    await Promise.all([
      loadOverview(),
      loadList(),
      view === "customers" ? loadCustomers() : null,
      view === "activity" ? loadEvents() : null,
    ]);
  }, [loadOverview, loadList, loadCustomers, loadEvents, view]);

  async function keyAction(row: ResellerLicense, action: ResellerKeyAction) {
    let note: string | undefined;
    if (action === "note") {
      const next = window.prompt(`Private note for ${row.key} (only you see it). Leave empty to clear.`, row.note ?? "");
      if (next === null) return;
      note = next.slice(0, 200);
    }
    if (action === "reset_hwid" && !window.confirm(`Reset the HWID on ${row.key}? The customer's PC is signed out and the key can be activated on a new PC.`)) return;
    if (action === "reclaim" && !window.confirm(`Take ${row.key} back from ${row.customer?.username ?? row.customer?.id}? It goes back into your fresh stock.`)) return;
    if (action === "resend" && !window.confirm(`DM ${row.key} to ${row.customer?.username ?? row.customer?.id} again?`)) return;

    setBusyKey(row.key);
    try {
      const r = await api.resellerKeyAction(row.key, action, note);
      const done: Record<ResellerKeyAction, string> = {
        note: "Note saved.",
        reset_hwid: `HWID reset. ${r.resets_left ?? 0} reset${r.resets_left === 1 ? "" : "s"} left today.`,
        reclaim: "Key reclaimed into your fresh stock.",
        resend: "Key sent to their Discord DMs.",
      };
      toast.show({ tone: "success", title: done[action] });
      await Promise.all([loadList(), loadOverview(), view === "activity" ? loadEvents() : null]);
    } catch (e) {
      onApiError(e);
    } finally {
      setBusyKey(null);
    }
  }

  async function exportKeys() {
    try {
      const blob = await api.resellerExport(filter);
      const url = URL.createObjectURL(blob);
      const a = document.createElement("a");
      a.href = url;
      a.download = `byte-keys-${filter}.tsv`;
      document.body.appendChild(a);
      a.click();
      a.remove();
      window.setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (e) {
      onApiError(e);
    }
  }

  if (gate.kind === "loading") {
    return (
      <div className="grid min-h-[70svh] place-items-center text-white/40">
        <Spinner className="size-6" />
      </div>
    );
  }

  if (gate.kind === "signed-out") {
    return (
      <GateMessage title="Sign in required">
        <p>Sign in to the Byte account that's linked to your reseller Discord account.</p>
        <Button className="mt-6" href="/account?return=/reseller">
          Go to sign in
        </Button>
      </GateMessage>
    );
  }

  if (gate.kind === "forbidden") {
    return (
      <GateMessage title="Reseller panel unavailable">
        <p>{forbiddenText(gate.reason, gate.message)}</p>
        <div className="mt-6 flex flex-wrap justify-center gap-2">
          <Button href={DISCORD_URL} variant="subtle">
            Open the Byte Discord
          </Button>
          <Button href="/account" variant="subtle">
            Back to your account
          </Button>
        </div>
      </GateMessage>
    );
  }

  if (gate.kind === "error" || !overview) {
    return (
      <GateMessage title="Couldn't load the reseller panel">
        <p>{gate.kind === "error" ? gate.message : "Something went wrong loading the panel."}</p>
        <Button className="mt-6" icon={RefreshCw} onClick={() => window.location.reload()}>
          Try again
        </Button>
      </GateMessage>
    );
  }

  const { reseller, stats } = overview;
  const from = total === 0 ? 0 : offset + 1;
  const to = Math.min(offset + PAGE_SIZE, total);

  return (
    <div className="mx-auto max-w-7xl px-5 pt-28 pb-24 sm:px-6 lg:pt-32">
      <header className="flex flex-col gap-4 sm:flex-row sm:items-end sm:justify-between">
        <div>
          <p className="flex items-center gap-2 text-sm text-white/45">
            <Store className="size-4" /> Reseller panel
          </p>
          <h1 className="mt-1 text-2xl font-semibold tracking-tight text-white sm:text-3xl">
            {reseller.username ?? reseller.discord_id}
          </h1>
          <p className="mt-1 text-sm text-white/50">
            Your stock and the customers you gave keys to. You only see keys that staff added to your stock.
          </p>
        </div>
        <div className="flex flex-wrap gap-2">
          <Button variant="subtle" size="sm" icon={RefreshCw} onClick={() => void refreshAll()}>
            Refresh
          </Button>
          <Button variant="subtle" size="sm" href="/account">
            Account
          </Button>
        </div>
      </header>

      <StatTiles overview={overview} />

      <div className="mt-6 grid grid-cols-1 gap-6 lg:grid-cols-[minmax(0,1fr)_26rem]">
        <StockPanel overview={overview} />
        <GivePanel overview={overview} onGiven={() => void refreshAll()} onError={onApiError} />
      </div>

      <section className="surface mt-6 rounded-3xl p-5 sm:p-7">
        <TabList
          label="Reseller views"
          items={VIEWS.map(({ id, label, icon }) => ({ id, label, icon }))}
          value={view}
          onChange={(id) => setView(id as View)}
          size="sm"
          className="scrollbar-none -mx-1 overflow-x-auto"
        />

        {view === "keys" && (
          <div className="mt-6">
            <div className="flex flex-col gap-3 lg:flex-row lg:items-center lg:justify-between">
              <div className="scrollbar-none -mx-1 flex gap-1 overflow-x-auto px-1">
                {FILTERS.map((f) => {
                  const selected = f.id === filter;
                  const count = f.stat ? stats[f.stat] : stats.fresh + stats.given;
                  return (
                    <button
                      key={f.id}
                      type="button"
                      onClick={() => {
                        setFilter(f.id);
                        setOffset(0);
                      }}
                      aria-pressed={selected}
                      className={`inline-flex shrink-0 items-center gap-1.5 rounded-full border px-3 py-1.5 text-xs font-medium transition-colors ${
                        selected
                          ? "border-white/25 bg-white/10 text-white"
                          : "border-white/10 text-white/55 hover:border-white/20 hover:text-white"
                      }`}
                    >
                      {f.label}
                      <span className="text-white/40">{count}</span>
                    </button>
                  );
                })}
              </div>
              <div className="flex gap-2">
                <label className="relative block min-w-0 flex-1 lg:w-72 lg:flex-none">
                  <Search className="pointer-events-none absolute top-1/2 left-3 size-4 -translate-y-1/2 text-white/35" />
                  <span className="sr-only">Search keys</span>
                  <input
                    type="search"
                    value={query}
                    onChange={(e) => setQuery(e.target.value)}
                    placeholder="Key, customer, note or type"
                    className="h-9 w-full rounded-full border border-white/10 bg-black/40 pr-3 pl-9 text-sm text-white placeholder:text-white/30 outline-none focus:border-white/30"
                  />
                </label>
                <Button variant="subtle" size="sm" icon={Download} onClick={() => void exportKeys()}>
                  Export
                </Button>
              </div>
            </div>

            <KeysTable rows={rows} loading={listLoading} busyKey={busyKey} overview={overview} onAction={keyAction} />

            <div className="mt-4 flex items-center justify-between gap-3 text-sm text-white/50">
              <span>
                {total === 0 ? "No keys" : `Showing ${from}-${to} of ${total}`}
              </span>
              <div className="flex gap-2">
                <Button
                  variant="subtle"
                  size="sm"
                  icon={ChevronLeft}
                  disabled={offset === 0 || listLoading}
                  onClick={() => setOffset((o) => Math.max(0, o - PAGE_SIZE))}
                >
                  Previous
                </Button>
                <Button
                  variant="subtle"
                  size="sm"
                  trailingIcon={ChevronRight}
                  disabled={offset + PAGE_SIZE >= total || listLoading}
                  onClick={() => setOffset((o) => o + PAGE_SIZE)}
                >
                  Next
                </Button>
              </div>
            </div>
          </div>
        )}

        {view === "customers" && (
          <CustomersTable
            customers={customers}
            onOpen={(c) => {
              setFilter("all");
              setQuery(c.id);
              setAppliedQuery(c.id);
              setOffset(0);
              setView("keys");
            }}
          />
        )}

        {view === "activity" && <ActivityList events={events} />}
      </section>
    </div>
  );
}



function GateMessage({ title, children }: { title: string; children: ReactNode }) {
  return (
    <div className="mx-auto max-w-md px-6 pt-36 pb-24 text-center text-sm text-white/60">
      <h1 className="text-2xl font-semibold text-white">{title}</h1>
      <div className="mt-3">{children}</div>
    </div>
  );
}

function StatTiles({ overview }: { overview: ResellerOverview }) {
  const { stats, reseller } = overview;
  const tiles: { label: string; value: string }[] = [
    { label: "Total keys", value: String(stats.total) },
    { label: "Fresh in stock", value: String(stats.fresh) },
    { label: "Given, not redeemed", value: String(stats.given) },
    { label: "Redeemed", value: String(stats.redeemed) },
    { label: "Active", value: String(stats.active) },
    { label: "Expired", value: String(stats.expired) },
    { label: "Blacklisted", value: String(stats.blacklisted) },
    { label: "Customers", value: String(stats.customers) },
    { label: "Given in 7 days", value: String(stats.given_7d) },
    { label: "Redeemed in 7 days", value: String(stats.redeemed_7d) },
    {
      label: "HWID resets left today",
      value: reseller.can_reset_hwid ? `${reseller.hwid_resets_left} of ${reseller.hwid_resets_per_day}` : "Off",
    },
  ];
  return (
    <div className="mt-8 grid grid-cols-2 gap-3 sm:grid-cols-3 lg:grid-cols-6">
      {tiles.map((t) => (
        <div key={t.label} className="surface rounded-2xl p-4">
          <span className="block text-xs text-white/45">{t.label}</span>
          <span className="mt-1.5 block truncate text-xl font-semibold text-white">{t.value}</span>
        </div>
      ))}
    </div>
  );
}

function StockPanel({ overview }: { overview: ResellerOverview }) {
  return (
    <section className="surface rounded-3xl p-5 sm:p-7">
      <h2 className="text-lg font-semibold text-white">Stock</h2>
      <p className="mt-1 text-sm text-white/50">Fresh keys you can still give, grouped by type and duration.</p>
      {overview.stock.length === 0 ? (
        <p className="mt-6 rounded-2xl border border-dashed border-white/10 px-4 py-8 text-center text-sm text-white/45">
          No fresh keys left. Ask staff to add more to your stock.
        </p>
      ) : (
        <div className="mt-5 grid grid-cols-1 gap-3 sm:grid-cols-2">
          {overview.stock.map((s) => (
            <div key={`${s.tier}|${s.duration_days ?? "life"}`} className="flex items-center justify-between rounded-2xl border border-white/[0.08] bg-white/[0.025] px-4 py-3">
              <div className="min-w-0">
                <p className="truncate text-sm font-medium text-white">{s.tier}</p>
                <p className="text-xs text-white/45">{s.duration_label}</p>
              </div>
              <span className="text-xl font-semibold text-white">{s.count}</span>
            </div>
          ))}
        </div>
      )}
      <p className="mt-4 text-xs text-white/40">
        Timed keys start counting down the first time the customer activates them, so stock never loses time.
      </p>
    </section>
  );
}

function GivePanel({
  overview,
  onGiven,
  onError,
}: {
  overview: ResellerOverview;
  onGiven: () => void;
  onError: (e: unknown) => void;
}) {
  const toast = useToast();
  const [discordId, setDiscordId] = useState("");
  const [count, setCount] = useState(1);
  const [tier, setTier] = useState("");
  const [duration, setDuration] = useState("");
  const [note, setNote] = useState("");
  const [dm, setDm] = useState(true);
  const [busy, setBusy] = useState(false);
  const [idError, setIdError] = useState<string | null>(null);
  const [result, setResult] = useState<ResellerGiveResult | null>(null);

  const tierOptions: Opt[] = useMemo(() => {
    const tiers = [...new Set(overview.stock.map((s) => s.tier))];
    return [{ value: "", label: "Any type" }, ...tiers.map((t) => ({ value: t, label: t }))];
  }, [overview.stock]);

  const durationOptions: Opt[] = useMemo(() => {
    const days = [...new Set(overview.stock.map((s) => s.duration_days).filter((d): d is number => d !== null))].sort((a, b) => a - b);
    return [
      { value: "", label: "Any duration" },
      ...days.map((d) => ({ value: String(d), label: formatDuration(d) })),
      { value: "lifetime", label: "Lifetime" },
    ];
  }, [overview.stock]);

  const matching = overview.stock
    .filter((s) => !tier || s.tier === tier)
    .filter((s) => (duration === "" ? true : duration === "lifetime" ? s.duration_days === null : s.duration_days === Number(duration)))
    .reduce((n, s) => n + s.count, 0);

  async function submit(e: FormEvent) {
    e.preventDefault();
    const id = discordId.trim();
    if (!SNOWFLAKE.test(id)) {
      setIdError("Enter the customer's Discord user ID (turn on Developer Mode in Discord, then right click the user and copy their ID).");
      return;
    }
    setIdError(null);
    setBusy(true);
    try {
      const r = await api.resellerGive({
        discord_id: id,
        count,
        ...(tier ? { tier } : {}),
        ...(duration ? { duration_days: duration === "lifetime" ? "lifetime" : Number(duration) } : {}),
        ...(note.trim() ? { note: note.trim() } : {}),
        dm,
      });
      setResult(r);
      toast.show({ tone: "success", title: `Gave ${r.keys.length} key${r.keys.length === 1 ? "" : "s"} to ${r.customer.username ?? r.customer.id}.` });
      onGiven();
    } catch (err) {
      onError(err);
    } finally {
      setBusy(false);
    }
  }

  if (result) {
    const dmText =
      result.dm === "sent"
        ? "The keys were sent to their Discord DMs."
        : result.dm === "failed"
          ? "Their DMs are closed, so send these keys to them yourself."
          : "DM was off, so send these keys to them yourself.";
    return (
      <section className="surface rounded-3xl p-5 sm:p-7">
        <h2 className="text-lg font-semibold text-white">Keys given</h2>
        <p className="mt-1 text-sm text-white/50">
          {result.keys.length} key{result.keys.length === 1 ? "" : "s"} now belong to {result.customer.username ?? "this user"} ({result.customer.id}).
          {result.keys.length < result.requested ? ` Only ${result.keys.length} matching keys were left in your stock.` : ""}
        </p>
        <Alert tone={result.dm === "sent" ? "success" : "warning"} className="mt-4">
          {dmText}
        </Alert>
        <ul className="mt-4 space-y-2">
          {result.keys.map((k) => (
            <li key={k} className="flex items-center justify-between gap-2 rounded-xl border border-white/[0.08] bg-black/30 px-3 py-2 font-mono text-xs text-white">
              <span className="truncate select-all">{k}</span>
              <CopyButton text={k} />
            </li>
          ))}
        </ul>
        <div className="mt-4 flex flex-wrap gap-2">
          <Button
            variant="subtle"
            size="sm"
            icon={Copy}
            onClick={async () => {
              const ok = await copyText(result.keys.join("\n"));
              toast.show({ tone: ok ? "success" : "error", title: ok ? "All keys copied." : "Clipboard access was blocked." });
            }}
          >
            Copy all
          </Button>
          <Button
            size="sm"
            icon={Gift}
            onClick={() => {
              setResult(null);
              setDiscordId("");
              setNote("");
              setCount(1);
            }}
          >
            Give more
          </Button>
        </div>
      </section>
    );
  }

  return (
    <section className="surface rounded-3xl p-5 sm:p-7">
      <h2 className="flex items-center gap-2 text-lg font-semibold text-white">
        <Gift className="size-4.5" /> Give keys
      </h2>
      <p className="mt-1 text-sm text-white/50">
        Hands fresh keys from your stock to a Discord user. Only that Discord account can claim them.
      </p>
      <form className="mt-5 space-y-4" onSubmit={submit} noValidate>
        <Field
          label="Customer's Discord user ID"
          inputMode="numeric"
          autoComplete="off"
          placeholder="123456789012345678"
          value={discordId}
          onChange={(e) => setDiscordId(e.target.value.replace(/[^\d]/g, ""))}
          error={idError}
        />
        <div className="grid grid-cols-2 gap-3">
          <div>
            <span className="mb-2 block text-sm font-medium text-white/80">Type</span>
            <Select value={tier} onChange={setTier} options={tierOptions} className="w-full [&>button]:w-full" />
          </div>
          <div>
            <span className="mb-2 block text-sm font-medium text-white/80">Duration</span>
            <Select value={duration} onChange={setDuration} options={durationOptions} className="w-full [&>button]:w-full" />
          </div>
        </div>
        <div>
          <span className="mb-2 block text-sm font-medium text-white/80">Amount</span>
          <div className="flex items-center gap-2">
            <Stepper label="Decrease amount" disabled={count <= 1} onClick={() => setCount((c) => Math.max(1, c - 1))}>
              -
            </Stepper>
            <input
              type="number"
              min={1}
              max={50}
              value={count}
              aria-label="Amount"
              onChange={(e) => setCount(Math.max(1, Math.min(50, parseInt(e.target.value, 10) || 1)))}
              className="h-10 w-20 rounded-xl border border-white/10 bg-black/40 text-center text-sm text-white outline-none focus:border-white/30"
            />
            <Stepper label="Increase amount" disabled={count >= 50} onClick={() => setCount((c) => Math.min(50, c + 1))}>
              +
            </Stepper>
            <span className="ml-1 text-xs text-white/45">{matching} matching in stock</span>
          </div>
        </div>
        <Field
          label="Note (optional, only you see it)"
          placeholder="Order number or where it was sold"
          maxLength={200}
          value={note}
          onChange={(e) => setNote(e.target.value)}
        />
        <label className="flex cursor-pointer items-center gap-3 text-sm text-white/75">
          <input type="checkbox" checked={dm} onChange={(e) => setDm(e.target.checked)} className="size-4 accent-white" />
          DM the keys to them from the Byte bot
        </label>
        <Button type="submit" icon={Send} loading={busy} disabled={matching === 0} block>
          {matching === 0 ? "No matching stock" : `Give ${count} key${count === 1 ? "" : "s"}`}
        </Button>
      </form>
    </section>
  );
}

function Stepper({ children, label, disabled, onClick }: { children: ReactNode; label: string; disabled: boolean; onClick: () => void }) {
  return (
    <button
      type="button"
      aria-label={label}
      disabled={disabled}
      onClick={onClick}
      className="grid size-10 place-items-center rounded-xl border border-white/10 text-white/70 transition-colors hover:border-white/20 hover:text-white disabled:opacity-40"
    >
      {children}
    </button>
  );
}

function CopyButton({ text }: { text: string }) {
  const [copied, setCopied] = useState(false);
  return (
    <button
      type="button"
      aria-label="Copy key"
      title="Copy key"
      onClick={async () => {
        if (await copyText(text)) {
          setCopied(true);
          window.setTimeout(() => setCopied(false), 1500);
        }
      }}
      className="grid size-7 shrink-0 place-items-center rounded-lg text-white/45 transition-colors hover:bg-white/10 hover:text-white"
    >
      {copied ? <Check className="size-3.5 text-emerald-300" /> : <Copy className="size-3.5" />}
    </button>
  );
}

function KeysTable({
  rows,
  loading,
  busyKey,
  overview,
  onAction,
}: {
  rows: ResellerLicense[];
  loading: boolean;
  busyKey: string | null;
  overview: ResellerOverview;
  onAction: (row: ResellerLicense, action: ResellerKeyAction) => void;
}) {
  if (loading && rows.length === 0) {
    return (
      <div className="mt-5 grid place-items-center py-16 text-white/40">
        <Spinner className="size-5" />
      </div>
    );
  }
  if (rows.length === 0) {
    return (
      <p className="mt-5 rounded-2xl border border-dashed border-white/10 px-4 py-10 text-center text-sm text-white/45">
        No keys match this filter.
      </p>
    );
  }
  const { reseller } = overview;
  return (
    <div className={`mt-5 overflow-x-auto rounded-2xl border border-white/[0.06] transition-opacity ${loading ? "opacity-60" : ""}`}>
      <table className="min-w-full text-left text-xs text-white/80">
        <thead className="bg-white/[0.03] text-white/45">
          <tr>
            <Th>Key</Th>
            <Th>Type</Th>
            <Th>State</Th>
            <Th>Status</Th>
            <Th>Customer</Th>
            <Th>Given</Th>
            <Th>Redeemed</Th>
            <Th>Expires</Th>
            <Th>Last launch</Th>
            <Th className="text-right">Actions</Th>
          </tr>
        </thead>
        <tbody>
          {rows.map((r) => {
            const busy = busyKey === r.key;
            const canReset = reseller.can_reset_hwid && r.hwid_bound && reseller.hwid_resets_left > 0;
            return (
              <tr key={r.key} className="border-t border-white/[0.05] align-top">
                <Td>
                  <div className="flex items-center gap-1">
                    <span className="font-mono text-[11px] whitespace-nowrap text-white">{r.key}</span>
                    <CopyButton text={r.key} />
                  </div>
                  {r.note && (
                    <p className="mt-0.5 flex max-w-56 items-center gap-1 truncate text-[11px] text-white/45" title={r.note}>
                      <StickyNote className="size-3 shrink-0" /> {r.note}
                    </p>
                  )}
                </Td>
                <Td>
                  <span className="text-white">{r.tier}</span>
                  <span className="block text-[11px] text-white/45">{r.lifetime ? "Lifetime" : formatDuration(r.duration_days)}</span>
                </Td>
                <Td>
                  <Badge tone={STATE_META[r.state].tone}>{STATE_META[r.state].label}</Badge>
                </Td>
                <Td>
                  <StatusCell row={r} />
                </Td>
                <Td>
                  {r.customer ? (
                    <>
                      <span className="text-white">{r.customer.username ?? "Unknown"}</span>
                      <span className="block font-mono text-[10px] text-white/40">{r.customer.id}</span>
                    </>
                  ) : (
                    <span className="text-white/35">Nobody yet</span>
                  )}
                </Td>
                <Td>{r.given_at ? <span title={formatDateTime(r.given_at)}>{formatDate(r.given_at)}</span> : <Muted>Not given</Muted>}</Td>
                <Td>
                  {r.redeemed_at ? (
                    <span title={formatDateTime(r.redeemed_at)}>{formatDate(r.redeemed_at)}</span>
                  ) : r.on_account ? (
                    "On an account"
                  ) : (
                    <Muted>Not yet</Muted>
                  )}
                </Td>
                <Td>
                  {r.lifetime ? (
                    "Never"
                  ) : r.starts_on_activation ? (
                    <Muted>Starts on first activation</Muted>
                  ) : r.expires_at ? (
                    <span title={formatDateTime(r.expires_at)}>{formatDate(r.expires_at)}</span>
                  ) : (
                    <Muted>Unknown</Muted>
                  )}
                </Td>
                <Td>
                  {r.live_sessions > 0 ? (
                    <span className="text-emerald-300">Running now</span>
                  ) : r.last_launch ? (
                    <span title={formatDateTime(r.last_launch)}>{formatRelative(r.last_launch)}</span>
                  ) : (
                    <Muted>Never</Muted>
                  )}
                </Td>
                <Td className="text-right whitespace-nowrap">
                  <div className="inline-flex gap-1">
                    <IconBtn title="Edit note" disabled={busy} onClick={() => onAction(r, "note")}>
                      <StickyNote className="size-3.5" />
                    </IconBtn>
                    {r.hwid_bound && reseller.can_reset_hwid && (
                      <IconBtn
                        title={canReset ? "Reset HWID" : "No HWID resets left today"}
                        disabled={busy || !canReset}
                        onClick={() => onAction(r, "reset_hwid")}
                      >
                        <RotateCcw className="size-3.5" />
                      </IconBtn>
                    )}
                    {r.state === "given" && reseller.can_reclaim && (
                      <IconBtn title="Reclaim into fresh stock" tone="warn" disabled={busy} onClick={() => onAction(r, "reclaim")}>
                        <Undo2 className="size-3.5" />
                      </IconBtn>
                    )}
                    {r.customer && (
                      <IconBtn title="Resend key by DM" disabled={busy} onClick={() => onAction(r, "resend")}>
                        <Send className="size-3.5" />
                      </IconBtn>
                    )}
                  </div>
                </Td>
              </tr>
            );
          })}
        </tbody>
      </table>
    </div>
  );
}

function StatusCell({ row }: { row: ResellerLicense }) {
  if (row.blacklisted) {
    return (
      <>
        <Badge tone="danger">Blacklisted</Badge>
        {row.blacklist_reason && <span className="mt-1 block max-w-48 text-[11px] text-white/45">{row.blacklist_reason}</span>}
      </>
    );
  }
  const meta: Record<ResellerLicense["status"], { label: string; tone: BadgeTone }> = {
    active: { label: "Active", tone: "success" },
    expired: { label: "Expired", tone: "danger" },
    disabled: { label: "Disabled", tone: "danger" },
  };
  return <Badge tone={meta[row.status].tone}>{meta[row.status].label}</Badge>;
}

function CustomersTable({ customers, onOpen }: { customers: ResellerCustomer[] | null; onOpen: (c: ResellerCustomer) => void }) {
  if (customers === null) {
    return (
      <div className="mt-5 grid place-items-center py-16 text-white/40">
        <Spinner className="size-5" />
      </div>
    );
  }
  if (customers.length === 0) {
    return (
      <p className="mt-5 rounded-2xl border border-dashed border-white/10 px-4 py-10 text-center text-sm text-white/45">
        You haven't given keys to anyone yet.
      </p>
    );
  }
  return (
    <div className="mt-5 overflow-x-auto rounded-2xl border border-white/[0.06]">
      <table className="min-w-full text-left text-xs text-white/80">
        <thead className="bg-white/[0.03] text-white/45">
          <tr>
            <Th>Customer</Th>
            <Th>Keys</Th>
            <Th>Redeemed</Th>
            <Th>Active</Th>
            <Th>Last given</Th>
            <Th className="text-right">Keys</Th>
          </tr>
        </thead>
        <tbody>
          {customers.map((c) => (
            <tr key={c.id} className="border-t border-white/[0.05]">
              <Td>
                <span className="text-white">{c.username ?? "Unknown"}</span>
                <span className="block font-mono text-[10px] text-white/40">{c.id}</span>
              </Td>
              <Td>{c.keys}</Td>
              <Td>{c.redeemed}</Td>
              <Td>{c.active}</Td>
              <Td>{c.last_given ? formatDate(c.last_given) : <Muted>Never</Muted>}</Td>
              <Td className="text-right">
                <Button variant="subtle" size="sm" onClick={() => onOpen(c)}>
                  View keys
                </Button>
              </Td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}

function ActivityList({ events }: { events: ResellerEvent[] | null }) {
  if (events === null) {
    return (
      <div className="mt-5 grid place-items-center py-16 text-white/40">
        <Spinner className="size-5" />
      </div>
    );
  }
  if (events.length === 0) {
    return (
      <p className="mt-5 rounded-2xl border border-dashed border-white/10 px-4 py-10 text-center text-sm text-white/45">
        Nothing yet. Gives, notes, HWID resets and reclaims show up here.
      </p>
    );
  }
  return (
    <ul className="mt-5 divide-y divide-white/[0.05] rounded-2xl border border-white/[0.06]">
      {events.map((e) => {
        const via = typeof e.detail?.via === "string" ? e.detail.via : null;
        return (
          <li key={e.id} className="flex flex-col gap-1 px-4 py-3 text-sm sm:flex-row sm:items-center sm:justify-between">
            <div className="min-w-0">
              <p className="text-white">{actionLabel(e.action)}</p>
              <p className="truncate text-xs text-white/45">
                {e.license_key && <span className="font-mono">{e.license_key}</span>}
                {e.target_id && <span>{e.license_key ? " to " : "User "}{e.target_id}</span>}
                {via && <span> via {via === "web" ? "the website" : via}</span>}
              </p>
            </div>
            <span className="shrink-0 text-xs text-white/40" title={formatDateTime(e.ts)}>
              {formatRelative(e.ts)}
            </span>
          </li>
        );
      })}
    </ul>
  );
}

function Th({ children, className = "" }: { children: ReactNode; className?: string }) {
  return <th className={`px-3 py-2.5 text-[11px] font-medium tracking-wide whitespace-nowrap uppercase ${className}`}>{children}</th>;
}

function Td({ children, className = "" }: { children: ReactNode; className?: string }) {
  return <td className={`px-3 py-2.5 ${className}`}>{children}</td>;
}

function Muted({ children }: { children: ReactNode }) {
  return <span className="text-white/35">{children}</span>;
}

function IconBtn({
  children,
  title,
  onClick,
  disabled,
  tone,
}: {
  children: ReactNode;
  title: string;
  onClick: () => void;
  disabled?: boolean;
  tone?: "warn";
}) {
  return (
    <button
      type="button"
      title={title}
      aria-label={title}
      onClick={onClick}
      disabled={disabled}
      className={`inline-flex items-center justify-center rounded-md border px-1.5 py-1 transition-colors disabled:cursor-not-allowed disabled:opacity-40 ${
        tone === "warn"
          ? "border-amber-500/30 text-amber-300 hover:bg-amber-500/10"
          : "border-white/10 text-white/70 hover:bg-white/5 hover:text-white"
      }`}
    >
      {children}
    </button>
  );
}
