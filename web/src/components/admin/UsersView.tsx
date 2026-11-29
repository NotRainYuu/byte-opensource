import { Ban, CheckCircle2, Fingerprint, KeyRound, LockKeyhole, LogOut, Unlink } from "lucide-react";
import { useCallback, useEffect, useState } from "react";
import { Badge } from "@/components/ui/Badge";
import { Button } from "@/components/ui/Button";
import { Spinner } from "@/components/ui/Spinner";
import {
  api,
  ApiError,
  type AdminAccount,
  type AdminAccountAction,
  type AdminAccountDetail,
  type AdminAccountFilter,
} from "@/lib/api";
import { countryName, formatDate, formatDateTime, formatRelative } from "@/lib/format";
import { useAdmin } from "./context";
import {
  Drawer,
  EmptyRow,
  FilterChips,
  InfoGrid,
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

const FILTERS: { id: AdminAccountFilter; label: string }[] = [
  { id: "", label: "All" },
  { id: "active", label: "Active key" },
  { id: "online", label: "In the app" },
  { id: "no_license", label: "No key" },
  { id: "no_discord", label: "No Discord" },
  { id: "disabled", label: "Disabled" },
];

export function UsersView({ onOpenUser, reloadToken }: {
  onOpenUser: (id: string) => void;
  reloadToken: number;
}) {
  const [filter, setFilter] = useState<AdminAccountFilter>("");
  const [query, setQuery] = useState("");
  const [applied, setApplied] = useState("");
  const [offset, setOffset] = useState(0);
  const [rows, setRows] = useState<AdminAccount[] | null>(null);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);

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
      const r = await api.adminAccounts({ q: applied, filter, limit: PAGE, offset });
      setRows(r.rows);
      setTotal(r.total);
      setError(null);
    } catch (e) {
      setError(e instanceof ApiError ? e.message : "Couldn't load users.");
    } finally {
      setLoading(false);
    }
  }, [applied, filter, offset, reloadToken]);

  useEffect(() => {
    void load();
  }, [load]);

  return (
    <div className="mt-6">
      <div className="flex flex-col gap-3 lg:flex-row lg:items-center lg:justify-between">
        <FilterChips items={FILTERS} value={filter} onChange={(f) => { setFilter(f); setOffset(0); }} />
        <SearchBox value={query} onChange={setQuery} placeholder="Username, Discord, key, HWID or IP" />
      </div>

      {error && <p className="mt-5 text-sm text-rose-300">{error}</p>}

      <div className={tableWrap}>
        <table className={tableCls}>
          <thead>
            <tr>
              <th className={thCls}>User</th>
              <th className={thCls}>Key</th>
              <th className={thCls}>Expires</th>
              <th className={thCls}>Signed in</th>
              <th className={thCls}>Last seen</th>
              <th className={thCls}>Joined</th>
            </tr>
          </thead>
          <tbody>
            {rows === null ? (
              <EmptyRow colSpan={6}><Spinner className="mx-auto size-5" /></EmptyRow>
            ) : rows.length === 0 ? (
              <EmptyRow colSpan={6}>No users match.</EmptyRow>
            ) : (
              rows.map((a) => (
                <tr key={a.id} className={rowCls} onClick={() => onOpenUser(a.id)}>
                  <td className={tdCls}>
                    <div className="flex items-center gap-2">
                      <span className="font-medium text-white">{a.username}</span>
                      {a.disabled && <Badge tone="danger">Disabled</Badge>}
                    </div>
                    <div className="text-xs text-white/40">{a.discord_username ? `@${a.discord_username}` : "No Discord"}</div>
                  </td>
                  <td className={tdCls}>
                    {a.license ? (
                      <div className="flex items-center gap-2">
                        <StatusBadge status={a.license.status} blacklisted={a.license.blacklisted} />
                        <span className="text-xs text-white/50 capitalize">{a.license.tier_label}</span>
                      </div>
                    ) : (
                      <span className="text-white/35">None</span>
                    )}
                  </td>
                  <td className={`${tdCls} text-white/60`}>
                    {!a.license ? "—" : a.license.expires_at ? formatDate(a.license.expires_at) : a.license.duration_days ? "On first launch" : "Never"}
                  </td>
                  <td className={`${tdCls} text-white/60`}>
                    {a.app_sessions > 0 ? <Badge tone="success" dot pulse>App</Badge> : null}{" "}
                    {a.web_sessions > 0 ? <Badge tone="neutral">Web</Badge> : null}
                    {a.app_sessions + a.web_sessions === 0 && <span className="text-white/35">No</span>}
                  </td>
                  <td className={`${tdCls} text-white/60`}>{a.last_seen_at ? formatRelative(a.last_seen_at) : "—"}</td>
                  <td className={`${tdCls} text-white/60`}>{formatDate(a.created_at)}</td>
                </tr>
              ))
            )}
          </tbody>
        </table>
      </div>
      <Pager offset={offset} pageSize={PAGE} total={total} loading={loading} onChange={setOffset} />

    </div>
  );
}

export function UserDrawer({ id, onClose, onChanged, onOpenKey }: {
  id: string | null;
  onClose: () => void;
  onChanged: () => void;
  onOpenKey: (key: string) => void;
}) {
  const { confirm, showReset, run } = useAdmin();
  const [detail, setDetail] = useState<AdminAccountDetail | null>(null);
  const [error, setError] = useState<string | null>(null);

  const load = useCallback(async () => {
    if (!id) return;
    try {
      setDetail(await api.adminAccount(id));
      setError(null);
    } catch (e) {
      setError(e instanceof ApiError ? e.message : "Couldn't load this user.");
    }
  }, [id]);

  useEffect(() => {
    setDetail(null);
    void load();
  }, [load]);

  const a = detail?.account;
  const refresh = () => { void load(); onChanged(); };
  const act = (action: AdminAccountAction, done: string) => run(() => api.adminUpdateAccount(a!.id, action), done, refresh);

  return (
    <Drawer
      open={id !== null}
      onClose={onClose}
      title={a?.username ?? "User"}
      subtitle={a ? (a.discord_username ? `@${a.discord_username}` : "No Discord linked") : null}
    >
      {error && <p className="text-sm text-rose-300">{error}</p>}
      {!a ? (
        !error && <Spinner className="mx-auto mt-10 size-6 text-white/40" />
      ) : (
        <div className="space-y-8">
          <section>
            <SectionTitle>Actions</SectionTitle>
            <div className="grid grid-cols-1 gap-2 sm:grid-cols-2">
              <Button
                variant="subtle"
                size="sm"
                icon={LockKeyhole}
                onClick={() =>
                  confirm({
                    title: `Reset ${a.username}'s password?`,
                    body: "They get signed out everywhere. You get a one-time link to send them, and the bot DMs it too if their DMs are open.",
                    confirmLabel: "Reset password",
                    run: async () => {
                      try {
                        showReset(await api.adminAccountResetPassword(a.id));
                        refresh();
                      } catch (e) {
                        await run(() => Promise.reject(e), "");
                      }
                    },
                  })
                }
              >
                Reset password
              </Button>
              <Button
                variant="subtle"
                size="sm"
                icon={LogOut}
                onClick={() => act("sign_out", "Signed out everywhere.")}
              >
                Sign out everywhere
              </Button>
              <Button
                variant="subtle"
                size="sm"
                icon={Fingerprint}
                onClick={() =>
                  confirm({
                    title: "Reset HWID?",
                    body: "Their key unbinds from the current PC and binds to the next one it runs on. Live sessions end.",
                    confirmLabel: "Reset HWID",
                    run: async () => { await act("reset_hwid", "HWID reset."); },
                  })
                }
              >
                Reset HWID
              </Button>
              {a.discord_id && (
                <Button
                  variant="subtle"
                  size="sm"
                  icon={Unlink}
                  onClick={() =>
                    confirm({
                      title: "Unlink Discord?",
                      body: `@${a.discord_username} can then be linked to a different Byte account. Roles tied to Discord stop applying to this account.`,
                      confirmLabel: "Unlink",
                      run: async () => { await act("unlink_discord", "Discord unlinked."); },
                    })
                  }
                >
                  Unlink Discord
                </Button>
              )}
              {a.disabled ? (
                <Button variant="subtle" size="sm" icon={CheckCircle2} onClick={() => act("enable", "Account enabled.")}>
                  Enable account
                </Button>
              ) : (
                <Button
                  variant="danger"
                  size="sm"
                  icon={Ban}
                  onClick={() =>
                    confirm({
                      title: `Disable ${a.username}?`,
                      body: "They are signed out and can't sign in to the site or the launcher until you enable the account again. Their key is not touched.",
                      confirmLabel: "Disable account",
                      danger: true,
                      run: async () => { await act("disable", "Account disabled."); },
                    })
                  }
                >
                  Disable account
                </Button>
              )}
            </div>
          </section>

          <section>
            <SectionTitle>Account</SectionTitle>
            <InfoGrid
              items={[
                ["Username", a.username, a.username],
                ["Account ID", <span className="font-mono text-xs">{a.id}</span>, a.id],
                ["Discord", a.discord_username ? `@${a.discord_username}` : "Not linked"],
                ["Discord ID", a.discord_id ? <span className="font-mono text-xs">{a.discord_id}</span> : "—", a.discord_id ?? undefined],
                ["Joined", formatDateTime(a.created_at)],
                ["Last sign-in", a.last_login_at ? formatDateTime(a.last_login_at) : "Never"],
                ["Password changed", formatDateTime(a.password_changed_at)],
                ["Last IP", a.last_ip ? <span className="font-mono text-xs">{a.last_ip}</span> : "—", a.last_ip ?? undefined],
                ["HWID", a.hwid ? <span className="font-mono text-xs">{a.hwid.slice(0, 16)}…</span> : "Not bound", a.hwid ?? undefined],
                ["Status", a.disabled ? "Disabled" : "Active"],
              ]}
            />
          </section>

          <section>
            <SectionTitle>Keys</SectionTitle>
            {detail.keys.length === 0 ? (
              <p className="text-sm text-white/40">No keys on this account.</p>
            ) : (
              <ul className="space-y-2">
                {detail.keys.map((k) => (
                  <li key={k.key}>
                    <button
                      type="button"
                      onClick={() => onOpenKey(k.key)}
                      className="flex w-full items-center justify-between gap-3 rounded-2xl border border-white/[0.08] bg-white/[0.025] px-4 py-3 text-left transition-colors hover:border-white/20"
                    >
                      <span className="min-w-0">
                        <span className="flex items-center gap-2 font-mono text-xs text-white">
                          <KeyRound className="size-3.5 shrink-0 text-white/40" />
                          <span className="truncate">{k.key}</span>
                        </span>
                        <span className="mt-1 block text-xs text-white/40">
                          {k.current ? "Current key · " : ""}
                          {k.source} · {k.expires_at ? `expires ${formatDate(k.expires_at)}` : "no expiry set"}
                        </span>
                      </span>
                      <StatusBadge status={k.status} />
                    </button>
                  </li>
                ))}
              </ul>
            )}
          </section>

          <section>
            <SectionTitle>Signed-in devices ({detail.sessions.length})</SectionTitle>
            {detail.sessions.length === 0 ? (
              <p className="text-sm text-white/40">Not signed in anywhere.</p>
            ) : (
              <ul className="space-y-2">
                {detail.sessions.map((s) => (
                  <li key={s.id} className="rounded-2xl border border-white/[0.08] bg-white/[0.025] px-4 py-3 text-sm">
                    <div className="flex items-center justify-between gap-3">
                      <span className="text-white">{s.client === "app" ? "Byte launcher" : "Website"}</span>
                      <span className="text-xs text-white/40">active {formatRelative(s.last_seen_at)}</span>
                    </div>
                    <div className="mt-1 truncate text-xs text-white/40">
                      {[s.ip, countryName(s.country), s.user_agent].filter(Boolean).join(" · ")}
                    </div>
                  </li>
                ))}
              </ul>
            )}
          </section>
        </div>
      )}
    </Drawer>
  );
}
