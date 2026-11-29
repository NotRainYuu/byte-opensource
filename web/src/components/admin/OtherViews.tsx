import { AlertTriangle, Brush, CheckCircle2, LogOut, Power } from "lucide-react";
import { useCallback, useEffect, useState } from "react";
import { Button } from "@/components/ui/Button";
import { Spinner } from "@/components/ui/Spinner";
import { useToast } from "@/components/ui/Toast";
import { api, ApiError, type AdminAuditRow, type AdminOverview, type AdminSession } from "@/lib/api";
import { formatDateTime, formatRelative } from "@/lib/format";
import { useAdmin } from "./context";
import { CopyButton, EmptyRow, tableCls, tableWrap, tdCls, thCls } from "./ui";

export function OverviewView({ overview, onChanged, onJump }: {
  overview: AdminOverview;
  onChanged: () => void;
  onJump: (view: "users" | "keys" | "sessions") => void;
}) {
  const { confirm, run } = useAdmin();
  const toast = useToast();
  const [message, setMessage] = useState(overview.service.message ?? "");
  const down = overview.service.status === "down";

  useEffect(() => setMessage(overview.service.message ?? ""), [overview.service.message]);

  const tiles: { label: string; value: number; jump?: "users" | "keys" | "sessions" }[] = [
    { label: "Users", value: overview.accounts, jump: "users" },
    { label: "Keys", value: overview.licenses, jump: "keys" },
    { label: "Active keys", value: overview.active_licenses, jump: "keys" },
    { label: "Disabled or blacklisted", value: overview.blacklisted, jump: "keys" },
    { label: "In the launcher now", value: overview.live_app_sessions, jump: "users" },
    { label: "Injected sessions now", value: overview.live_sessions, jump: "sessions" },
    { label: "work.ink keys", value: overview.workink_keys },
    { label: "LootLabs keys", value: overview.lootlabs_keys ?? 0 },
  ];

  return (
    <div className="mt-6 space-y-6">
      <section className={`rounded-2xl border p-5 sm:p-6 ${down ? "border-amber-400/30 bg-amber-400/[0.05]" : "border-white/[0.08] bg-white/[0.02]"}`}>
        <div className="flex items-start gap-3">
          {down ? <AlertTriangle className="mt-0.5 size-5 shrink-0 text-amber-300" /> : <CheckCircle2 className="mt-0.5 size-5 shrink-0 text-emerald-300" />}
          <div className="min-w-0 flex-1">
            <h3 className="text-base font-semibold text-white">{down ? "Byte is offline for everyone" : "Byte is online"}</h3>
            <p className="mt-1 text-sm text-white/50">
              {down
                ? "Every Byte.exe shows the maintenance screen until you bring it back."
                : "Taking Byte offline shows a maintenance screen in every Byte.exe within 30 seconds. Use it while an update is broken."}
              {overview.service.updated_at ? ` Last changed ${formatRelative(overview.service.updated_at)}.` : ""}
            </p>
          </div>
        </div>
        <div className="mt-4 flex flex-col gap-2 sm:flex-row">
          <input
            value={message}
            maxLength={500}
            onChange={(e) => setMessage(e.target.value)}
            placeholder="Message users see, e.g. Updating for the new Roblox version"
            className="h-11 min-w-0 flex-1 rounded-full border border-white/10 bg-black/40 px-4 text-sm text-white placeholder:text-white/30 outline-none focus:border-white/30"
          />
          {down ? (
            <Button
              icon={Power}
              onClick={() => run(() => api.adminSetService("up", message), "Byte is back online.", onChanged)}
            >
              Bring online
            </Button>
          ) : (
            <Button
              variant="danger"
              icon={Power}
              onClick={() =>
                confirm({
                  title: "Take Byte offline for everyone?",
                  body: "Every running Byte.exe switches to the maintenance screen. Nobody can use the executor until you bring it back online.",
                  confirmLabel: "Take offline",
                  danger: true,
                  run: async () => { await run(() => api.adminSetService("down", message), "Byte is now offline.", onChanged); },
                })
              }
            >
              Take offline
            </Button>
          )}
        </div>
      </section>

      <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
        {tiles.map((t) => (
          <button
            key={t.label}
            type="button"
            disabled={!t.jump}
            onClick={() => t.jump && onJump(t.jump)}
            className="rounded-2xl border border-white/[0.08] bg-white/[0.02] p-4 text-left transition-colors enabled:hover:border-white/20 disabled:cursor-default"
          >
            <span className="block text-xs text-white/45">{t.label}</span>
            <span className="mt-1.5 block text-2xl font-semibold text-white">{t.value.toLocaleString()}</span>
          </button>
        ))}
      </div>

      <section className="flex flex-col gap-3 rounded-2xl border border-white/[0.08] bg-white/[0.02] p-5 sm:flex-row sm:items-center sm:justify-between sm:p-6">
        <div>
          <h3 className="text-base font-semibold text-white">Cleanup</h3>
          <p className="mt-1 text-sm text-white/50">Deletes free keys once they expire, other keys 3 days after they expire, and dead sessions. It also runs every hour on its own.</p>
        </div>
        <Button
          variant="subtle"
          icon={Brush}
          onClick={() =>
            confirm({
              title: "Run cleanup now?",
              body: "Expired free keys, keys that expired more than 3 days ago and stale sessions are deleted. Lifetime and unexpired keys are never touched.",
              confirmLabel: "Run cleanup",
              run: async () => {
                try {
                  const r = await api.adminRunCleanup();
                  const s = r.summary;
                  toast.show({
                    tone: "success",
                    title: "Cleanup done",
                    description: `${s.free_keys_deleted} free keys, ${s.paid_keys_deleted} other keys and ${s.sessions_deleted} sessions removed.`,
                  });
                  onChanged();
                } catch (e) {
                  toast.show({ tone: "error", title: e instanceof ApiError ? e.message : "Cleanup failed." });
                }
              },
            })
          }
        >
          Run cleanup
        </Button>
      </section>
    </div>
  );
}

export function SessionsView({ onOpenKey, reloadToken }: { onOpenKey: (key: string) => void; reloadToken: number }) {
  const { run } = useAdmin();
  const [rows, setRows] = useState<AdminSession[] | null>(null);

  const load = useCallback(async () => {
    try {
      setRows((await api.adminSessions(200)).rows);
    } catch {
      setRows([]);
    }
  }, []);

  useEffect(() => {
    void load();
    const t = window.setInterval(() => void load(), 15000);
    return () => window.clearInterval(t);
  }, [load, reloadToken]);

  return (
    <div className="mt-6">
      <p className="text-sm text-white/50">Byte modules injected right now. Refreshes every 15 seconds.</p>
      <div className={tableWrap}>
        <table className={tableCls}>
          <thead>
            <tr>
              <th className={thCls}>Key</th>
              <th className={thCls}>Started</th>
              <th className={thCls}>Last heartbeat</th>
              <th className={thCls}>HWID</th>
              <th className={`${thCls} text-right`}>Action</th>
            </tr>
          </thead>
          <tbody>
            {rows === null ? (
              <EmptyRow colSpan={5}><Spinner className="mx-auto size-5" /></EmptyRow>
            ) : rows.length === 0 ? (
              <EmptyRow colSpan={5}>Nobody is injected right now.</EmptyRow>
            ) : (
              rows.map((s) => (
                <tr key={s.token} className="border-t border-white/[0.06]">
                  <td className={tdCls}>
                    <button type="button" onClick={() => onOpenKey(s.key)} className="font-mono text-xs text-white hover:underline">
                      {s.key}
                    </button>
                  </td>
                  <td className={`${tdCls} text-white/60`}>{formatRelative(s.issued_at)}</td>
                  <td className={`${tdCls} text-white/60`}>{formatRelative(s.last_heartbeat)}</td>
                  <td className={`${tdCls} font-mono text-xs text-white/50`}>{s.hwid?.slice(0, 12)}…</td>
                  <td className={`${tdCls} text-right`}>
                    <Button
                      variant="subtle"
                      size="sm"
                      icon={LogOut}
                      onClick={() => run(() => api.adminRevokeSession(s.token.replace(/\W/g, "")), "Session ended.", () => void load())}
                    >
                      End
                    </Button>
                  </td>
                </tr>
              ))
            )}
          </tbody>
        </table>
      </div>
    </div>
  );
}

const ACTIONS: Record<string, string> = {
  generate_keys: "Generated keys",
  license_enable: "Enabled a key",
  license_disable: "Disabled a key",
  license_blacklist: "Blacklisted a key",
  license_unblacklist: "Un-blacklisted a key",
  license_reset_hwid: "Reset a key's HWID",
  license_extend: "Added time to a key",
  license_set_notes: "Edited a key's notes",
  license_delete: "Deleted a key",
  admin_reset_password: "Reset a password",
  account_disable: "Disabled a user",
  account_enable: "Enabled a user",
  account_sign_out: "Signed a user out everywhere",
  account_unlink_discord: "Unlinked a user's Discord",
  account_reset_hwid: "Reset a user's HWID",
  revoke_session: "Ended a session",
  service_up: "Brought Byte online",
  service_down: "Took Byte offline",
  cleanup_run: "Ran cleanup",
  release_update: "Changed release versions",
};

function describe(row: AdminAuditRow): string | null {
  const d = row.detail as Record<string, unknown> | null;
  if (!d || typeof d !== "object") return typeof row.detail === "string" || typeof row.detail === "number" ? String(row.detail) : null;
  if (row.action === "release_update") {
    return Object.entries(d as Record<string, { from: string | null; to: string | null }>)
      .map(([k, v]) => `${k}: ${v?.from ?? "default"} → ${v?.to ?? "default"}`)
      .join(", ");
  }
  if (row.action === "generate_keys") return `${d.count} × ${d.tier}${d.duration_days ? `, ${d.duration_days} days` : ", lifetime"}`;
  if (row.action === "admin_reset_password") return d.delivery === "discord_dm" ? "Link sent by DM" : "Link copied manually";
  if (row.action.startsWith("service_") && d.message) return String(d.message);
  return null;
}

export function ActivityView({ reloadToken }: { reloadToken: number }) {
  const [rows, setRows] = useState<AdminAuditRow[] | null>(null);
  useEffect(() => {
    api.adminAudit(150).then((r) => setRows(r.rows)).catch(() => setRows([]));
  }, [reloadToken]);

  if (rows === null) return <Spinner className="mx-auto mt-12 size-6 text-white/40" />;
  if (rows.length === 0) return <p className="mt-10 text-center text-sm text-white/40">Nothing logged yet.</p>;
  return (
    <ol className="mt-6 divide-y divide-white/[0.06]">
      {rows.map((r, i) => {
        const extra = describe(r);
        return (
          <li key={i} className="flex flex-col gap-1 py-3.5 sm:flex-row sm:items-start sm:justify-between sm:gap-6">
            <div className="min-w-0">
              <p className="text-sm text-white">
                <span className="font-medium">{r.actor_name ?? r.actor_discord}</span>{" "}
                <span className="text-white/60">{(ACTIONS[r.action] ?? r.action.replace(/_/g, " ")).toLowerCase()}</span>
                {r.target && (
                  <>
                    {" "}
                    <span className="inline-flex items-center gap-0.5 font-mono text-xs text-white/80">
                      {r.target}
                      <CopyButton text={r.target} />
                    </span>
                  </>
                )}
              </p>
              {extra && <p className="mt-0.5 break-all text-xs text-white/40">{extra}</p>}
            </div>
            <time className="shrink-0 text-xs text-white/40" title={formatDateTime(r.ts)}>
              {formatRelative(r.ts)}
            </time>
          </li>
        );
      })}
    </ol>
  );
}
