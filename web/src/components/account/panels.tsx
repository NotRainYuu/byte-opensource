import {
  ArrowRight,
  Ban,
  CircleCheck,
  Gift,
  Globe,
  KeyRound,
  Laptop,
  LockKeyhole,
  LogOut,
  MonitorDown,
  MonitorPlay,
  RefreshCw,
  Save,
  ShieldCheck,
  Trash2,
  UserRound,
} from "lucide-react";
import { useRef, useState, type ComponentType, type FormEvent, type ReactNode } from "react";
import { DISCORD_URL } from "@/config/site";
import { CHANGELOG } from "@/content/changelog";
import { TICKET_TYPES } from "@/content/community";
import { useResource } from "@/hooks/useResource";
import {
  api,
  ApiError,
  KEY_PATTERN,
  type AccountData,
  type AccountSummary,
  type ActivityEvent,
  type Features,
  type License,
} from "@/lib/api";
import { countryName, formatDate, formatDateTime, formatRelative } from "@/lib/format";
import { useLatestRelease, type ServiceStatus } from "@/lib/release";
import { ReleaseEntry } from "../home/Changelog";
import { Alert } from "../ui/Alert";
import { Badge } from "../ui/Badge";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Field } from "../ui/Field";
import { SmartLink } from "../ui/SmartLink";
import { useToast } from "../ui/Toast";
import { LicenseCard } from "./LicenseCard";
import { PasswordField, StrengthMeter } from "./PasswordField";
import { Avatar, EmptyState, EXPIRING_SOON_MS, LoadError, Panel, SkeletonRows } from "./shared";

export type PanelContext = {
  profile: AccountSummary;
  features: Features;
  data: AccountData | null;
  dataError: unknown;
  dataLoading: boolean;
  reload: () => void;

  now: number;

  handleAuthError: (error: unknown) => boolean;
  goTo: (tab: string) => void;
  signOut: () => void;
};

const currentLicense = (data: AccountData) => data.licenses.find((l) => l.current) ?? null;

function FreeKeyAction({ data, size = "sm" }: { data: AccountData; size?: "sm" | "md" }) {
  const { free_key: free, features } = data;
  if (!free.eligible) return null;
  if (free.available && features.workink_url) {
    return (
      <Button href={features.workink_url} size={size} icon={Gift} trailingIcon={ArrowRight}>
        Get a free 24h key
      </Button>
    );
  }
  return null;
}

function FreeKeyHint({ data }: { data: AccountData }) {
  if (!data.free_key.eligible) return null;
  return data.free_key.available && data.features.workink_url ? (
    <>Complete one work.ink checkpoint and the new key is added to your account automatically.</>
  ) : (
    <>
      Open the Byte app, sign in with this account and choose <span className="text-white/80">Get a free 24-hour key</span>. The new key
      shows up here on its own.
    </>
  );
}

export function OverviewPanel(ctx: PanelContext) {
  const { data, dataError, dataLoading, reload, now, goTo } = ctx;

  if (!data) {
    return dataError ? <LoadError error={dataError} onRetry={reload} /> : <SkeletonRows rows={2} className="h-48" />;
  }

  const current = currentLicense(data);
  const live = data.licenses.reduce((n, l) => n + l.live_sessions, 0);
  const lastLaunch = data.licenses
    .map((l) => l.last_launch)
    .filter((t): t is string => Boolean(t))
    .sort()
    .at(-1);

  return (
    <div className="space-y-5">
      {current ? (
        <>
          <RenewalNotice license={current} data={data} now={now} />
          <Panel
            title="Your key"
            description="The key Byte runs on for this account. It's the same in the app."
            actions={
              <Button variant="subtle" size="sm" icon={RefreshCw} onClick={reload} loading={dataLoading}>
                Refresh
              </Button>
            }
          >
            <LicenseCard license={current} now={now} featured />
          </Panel>
        </>
      ) : (
        <Panel>
          <EmptyState
            icon={KeyRound}
            title="No key on this account"
            description={
              data.free_key.eligible ? <FreeKeyHint data={data} /> : "Add a key under Keys and it becomes this account's key."
            }
            action={
              <div className="flex flex-wrap justify-center gap-3">
                <FreeKeyAction data={data} size="md" />
                <Button variant="subtle" icon={KeyRound} onClick={() => goTo("licenses")}>
                  Add a key
                </Button>
              </div>
            }
          />
        </Panel>
      )}

      <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 xl:grid-cols-4">
        <ExecutorStat />
        <Stat label="Running now" value={live === 0 ? "Not running" : `${live} ${live === 1 ? "PC" : "PCs"}`} />
        <Stat label="Last launch" value={lastLaunch ? formatRelative(lastLaunch, now) : "Never"} />
        <Stat label="Keys on account" value={String(data.licenses.length)} onClick={() => goTo("licenses")} />
      </div>
    </div>
  );
}

function Stat({ label, value, tone, onClick }: { label: string; value: string; tone?: "up" | "down"; onClick?: () => void }) {
  const body = (
    <>
      <span className="block text-xs text-white/45">{label}</span>
      <span
        className={`mt-1.5 flex items-center gap-2 truncate text-lg font-semibold ${
          tone === "up" ? "text-emerald-200" : tone === "down" ? "text-rose-200" : "text-white"
        }`}
      >
        {tone && <span className={`size-2 rounded-[2px] ${tone === "up" ? "bg-emerald-400" : "bg-rose-400"}`} />}
        {value}
      </span>
    </>
  );
  const cls = "surface block w-full rounded-2xl p-5 text-left";
  return onClick ? (
    <button type="button" onClick={onClick} className={`${cls} transition-colors hover:border-white/15`}>
      {body}
    </button>
  ) : (
    <div className={cls}>{body}</div>
  );
}

const statusWord = (s: ServiceStatus) => (s === "up" ? "Up" : s === "down" ? "Down" : "Unknown");

function ExecutorStat() {
  const { release, loading } = useLatestRelease();
  if (loading) return <div className="skeleton h-[5.25rem] rounded-2xl" />;
  const status = release?.status ?? null;
  return <Stat label="Byte executor" value={statusWord(status)} tone={status ?? undefined} />;
}

function RenewalNotice({ license, data, now }: { license: License; data: AccountData; now: number }) {
  const free = license.source === "workink" || license.source === "lootlabs";
  const remaining = license.expires_at ? new Date(license.expires_at).getTime() - now : null;

  if (license.status === "disabled") {
    return (
      <Alert
        tone="danger"
        title="This key is disabled"
        action={
          <Button href={DISCORD_URL} icon={DiscordIcon} size="sm">
            Open a ticket
          </Button>
        }
      >
        Staff disabled it, so Byte won't start with it and free keys are paused. If you think that's a mistake, open a General ticket.
      </Alert>
    );
  }

  if (license.status === "expired" || (remaining !== null && remaining <= 0)) {
    return (
      <Alert
        tone="danger"
        title="Your key has expired"
        action={
          <>
            <FreeKeyAction data={data} />
            <Button href={DISCORD_URL} icon={DiscordIcon} size="sm" variant="subtle">
              Buy more time
            </Button>
          </>
        }
      >
        Byte won't start until the account has a working key. <FreeKeyHint data={data} />
      </Alert>
    );
  }

  if (remaining !== null && remaining < EXPIRING_SOON_MS) {
    return (
      <Alert
        tone="warning"
        title="Your key expires soon"
        action={
          !free && (
            <Button href={DISCORD_URL} icon={DiscordIcon} size="sm" variant="subtle">
              Renew in Discord
            </Button>
          )
        }
      >
        {free
          ? "When it runs out you can get another free 24h key here or in the app, or pick a paid plan to skip the checkpoint."
          : "Renew before it runs out so Byte keeps working without a gap."}
      </Alert>
    );
  }

  return null;
}

export function LicensesPanel(ctx: PanelContext) {
  const { data, dataError, reload, now } = ctx;

  return (
    <div className="space-y-5">
      <Panel
        title="Keys"
        description="Your current key and every key this account has used. Status comes straight from the license server."
        actions={
          <Button variant="subtle" size="sm" icon={RefreshCw} onClick={reload}>
            Refresh
          </Button>
        }
      >
        {!data ? (
          dataError ? (
            <LoadError error={dataError} onRetry={reload} />
          ) : (
            <SkeletonRows rows={2} className="h-44" />
          )
        ) : data.licenses.length === 0 ? (
          <EmptyState icon={KeyRound} title="No keys yet" description="Add a key below to see it here." />
        ) : (
          <ul className="space-y-3">
            {data.licenses.map((license) => (
              <li key={license.ref}>
                <LicenseCard license={license} now={now} />
              </li>
            ))}
          </ul>
        )}
      </Panel>

      <Panel
        title="Use a different key"
        description="Bought a new key? Add it here and it becomes this account's key straight away, on the website and in the app."
      >
        <RedeemForm onRedeemed={reload} handleAuthError={ctx.handleAuthError} />
      </Panel>

      {data?.free_key.eligible && (
        <Panel title="Free 24h key" description="Your account has no working key, so you can get a free one.">
          <div className="flex flex-col gap-4 sm:flex-row sm:items-center">
            <p className="flex-1 text-sm text-white/60">
              <FreeKeyHint data={data} />
            </p>
            <FreeKeyAction data={data} />
          </div>
        </Panel>
      )}
    </div>
  );
}

function RedeemForm({ onRedeemed, handleAuthError }: { onRedeemed: () => void; handleAuthError: (e: unknown) => boolean }) {
  const toast = useToast();
  const [key, setKey] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    const value = key.trim();
    if (!KEY_PATTERN.test(value)) {
      setError("Enter a key like BYTE-XXXX-XXXX-XXXX-XXXX.");
      return;
    }
    setBusy(true);
    setError(null);
    try {
      const res = await api.redeemKey(value);
      setKey("");
      toast.show({ tone: "success", title: "Key added", description: `${res.license.key} is now your account's key.` });
      onRedeemed();
    } catch (err) {
      if (!handleAuthError(err)) setError(err instanceof ApiError ? err.message : "Couldn't add that key.");
    } finally {
      setBusy(false);
    }
  };

  return (
    <form onSubmit={submit} noValidate className="flex flex-col gap-3 sm:flex-row sm:items-start">
      <Field
        label="License key"
        className="flex-1 [&_input]:font-mono [&_input]:tracking-wide [&_label]:sr-only"
        value={key}
        onChange={(e) => {
          setKey(e.target.value.toUpperCase().replace(/\s+/g, "-"));
          setError(null);
        }}
        placeholder="BYTE-XXXX-XXXX-XXXX-XXXX"
        autoComplete="off"
        spellCheck={false}
        maxLength={128}
        error={error}
      />
      <Button type="submit" icon={KeyRound} loading={busy} className="sm:mt-0 sm:h-12">
        Use this key
      </Button>
    </form>
  );
}

export function SessionsPanel(ctx: PanelContext) {
  const toast = useToast();
  const sessions = useResource(() => api.sessions(), ctx.handleAuthError);
  const [busy, setBusy] = useState<string | null>(null);

  const revoke = async (id: string | "others") => {
    setBusy(id);
    try {
      if (id === "others") {
        const res = await api.revokeOtherSessions();
        toast.show({
          tone: "success",
          title: res.revoked ? `Signed out ${res.revoked} other session${res.revoked === 1 ? "" : "s"}` : "No other sessions",
        });
      } else {
        const res = await api.revokeSession(id);
        if (res.signed_out) return ctx.signOut();
        toast.show({ tone: "success", title: "Signed out" });
      }
      await sessions.reload();
    } catch (err) {
      if (!ctx.handleAuthError(err)) {
        toast.show({ tone: "error", title: "Couldn't sign that session out", description: err instanceof ApiError ? err.message : undefined });
      }
    } finally {
      setBusy(null);
    }
  };

  const list = sessions.data?.sessions ?? [];
  const others = list.filter((s) => !s.current).length;
  const running = ctx.data?.licenses.reduce((n, l) => n + l.live_sessions, 0) ?? 0;

  return (
    <div className="space-y-5">
      <Panel
        title="Signed-in devices"
        description="Browsers and Byte apps signed in to this account. Signing one out here signs it out there too."
        actions={
          others > 0 && (
            <Button variant="danger" size="sm" icon={LogOut} loading={busy === "others"} onClick={() => revoke("others")}>
              Sign out all others
            </Button>
          )
        }
      >
        {!sessions.data ? (
          sessions.error ? (
            <LoadError error={sessions.error} onRetry={sessions.reload} />
          ) : (
            <SkeletonRows rows={2} />
          )
        ) : (
          <ul className="divide-y divide-white/[0.06] overflow-hidden rounded-2xl border border-white/[0.07]">
            {list.map((s) => {
              const Icon = s.client === "app" ? MonitorDown : Laptop;
              return (
                <li key={s.id} className="flex flex-col gap-3 bg-white/[0.015] p-4 sm:flex-row sm:items-center">
                  <span className="grid size-10 shrink-0 place-items-center rounded-xl border border-white/10 bg-white/[0.04] text-white/60">
                    <Icon className="size-4.5" />
                  </span>
                  <div className="min-w-0 flex-1">
                    <p className="flex flex-wrap items-center gap-2 text-sm font-medium text-white">
                      {s.device}
                      {s.current && (
                        <Badge tone="success" dot>
                          This browser
                        </Badge>
                      )}
                      {s.client === "app" && <Badge tone="brand">Byte app</Badge>}
                    </p>
                    <p className="mt-0.5 text-xs text-white/45">
                      {countryName(s.country) && (
                        <>
                          <Globe className="inline size-3 -translate-y-px" /> {countryName(s.country)}
                          {" · "}
                        </>
                      )}
                      signed in {formatRelative(s.created_at, ctx.now)}
                      {!s.current && ` · active ${formatRelative(s.last_seen_at, ctx.now)}`}
                    </p>
                  </div>
                  <Button
                    variant={s.current ? "subtle" : "danger"}
                    size="sm"
                    icon={s.current ? LogOut : Trash2}
                    loading={busy === s.id}
                    onClick={() => revoke(s.id)}
                  >
                    Sign out
                  </Button>
                </li>
              );
            })}
          </ul>
        )}
      </Panel>

      <Panel title="Byte running on your PC" description="Live license sessions, separate from sign-ins.">
        <div className="flex items-center gap-4 rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4">
          <span
            className={`grid size-10 shrink-0 place-items-center rounded-xl ${running ? "bg-emerald-400/10 text-emerald-300" : "bg-white/[0.04] text-white/40"}`}
          >
            <MonitorPlay className="size-4.5" />
          </span>
          <p className="text-sm text-white/65">
            {running
              ? `Byte is running with your key on ${running} ${running === 1 ? "PC" : "PCs"} right now.`
              : "Byte isn't running with any of your keys right now."}{" "}
            Sessions renew every 10 seconds and end on their own within 30 seconds of Byte closing.
          </p>
        </div>
      </Panel>
    </div>
  );
}

const EVENT_LABELS: Record<string, { label: string; tone: "neutral" | "success" | "danger" | "brand" }> = {
  start_ok: { label: "Byte started", tone: "success" },
  start_bound_hwid: { label: "Key bound to a PC", tone: "brand" },
  start_wrong_hwid: { label: "Blocked: key used on a different PC", tone: "danger" },
  start_expired: { label: "Blocked: key expired", tone: "danger" },
  start_disabled: { label: "Blocked: key disabled", tone: "danger" },
  account_created: { label: "Account created", tone: "brand" },
  account_key_changed: { label: "Account key changed", tone: "brand" },
  account_password_changed: { label: "Password changed", tone: "brand" },
  web_login: { label: "Signed in on the website", tone: "neutral" },
  web_login_discord: { label: "Signed in with Discord", tone: "neutral" },
  web_login_failed: { label: "Failed sign-in attempt", tone: "danger" },
  app_login: { label: "Signed in to the Byte app", tone: "neutral" },
  web_revoke_session: { label: "A device was signed out", tone: "neutral" },
  web_revoke_others: { label: "All other devices signed out", tone: "neutral" },
  discord_link: { label: "Key linked to Discord in the app", tone: "brand" },
  workink_redeem_ok: { label: "Free 24h key issued", tone: "brand" },
};

const DOT: Record<string, string> = {
  neutral: "bg-white/40",
  success: "bg-emerald-400",
  danger: "bg-rose-400",
  brand: "bg-brand-400",
};

export function SecurityPanel(ctx: PanelContext) {
  const activity = useResource(() => api.activity(), ctx.handleAuthError);
  const blocked = activity.data?.events.filter((e) => EVENT_LABELS[e.event]?.tone === "danger").length ?? 0;

  return (
    <div className="space-y-5">
      {blocked > 0 && (
        <Alert
          tone="warning"
          title={`${blocked} blocked or failed attempt${blocked === 1 ? "" : "s"} in recent activity`}
          action={
            <Button size="sm" variant="subtle" icon={LockKeyhole} onClick={() => ctx.goTo("settings")}>
              Change password
            </Button>
          }
        >
          If that wasn't you, change your password (it signs out every other device) and open a ticket so staff can replace your key.
        </Alert>
      )}

      <Panel
        title="Recent activity"
        description="Sign-ins, launches and changes on this account, newest first."
        actions={
          <Button variant="subtle" size="sm" icon={RefreshCw} onClick={activity.reload} loading={activity.loading && !!activity.data}>
            Refresh
          </Button>
        }
      >
        {!activity.data ? (
          activity.error ? (
            <LoadError error={activity.error} onRetry={activity.reload} />
          ) : (
            <SkeletonRows rows={4} className="h-11" />
          )
        ) : activity.data.events.length === 0 ? (
          <EmptyState icon={ShieldCheck} title="Nothing yet" description="Activity appears here once the account is used." />
        ) : (
          <ol className="space-y-1">
            {activity.data.events.map((event) => (
              <ActivityRow key={event.id} event={event} now={ctx.now} />
            ))}
          </ol>
        )}
      </Panel>

      <Panel title="How your account is protected">
        <ul className="grid grid-cols-1 gap-4 sm:grid-cols-2">
          {[
            { icon: LockKeyhole, title: "Hashed passwords", text: "Passwords are stored as salted PBKDF2 hashes. Nobody at Byte can read yours." },
            { icon: KeyRound, title: "Server-side checks", text: "Key status, expiry and PC binding are decided by the license server, never in your browser." },
            { icon: ShieldCheck, title: "Secure sessions", text: "The website uses an HttpOnly cookie scripts can't read; the app keeps its own sign-in you can revoke here." },
            { icon: Ban, title: "Rate-limited sign-in", text: "Repeated wrong passwords lock that username for 15 minutes." },
          ].map(({ icon: Icon, title, text }) => (
            <li key={title} className="flex gap-3 rounded-2xl border border-white/[0.06] bg-white/[0.015] p-4">
              <Icon className="mt-0.5 size-4.5 shrink-0 text-brand-300" />
              <span>
                <span className="block text-sm font-medium text-white">{title}</span>
                <span className="mt-1 block text-sm text-white/50">{text}</span>
              </span>
            </li>
          ))}
        </ul>
      </Panel>
    </div>
  );
}

function ActivityRow({ event, now }: { event: ActivityEvent; now: number }) {
  const meta = EVENT_LABELS[event.event] ?? { label: event.event.replace(/_/g, " "), tone: "neutral" as const };
  const label = event.event === "workink_redeem_ok" && event.via ? `${meta.label} (${event.via === "web" ? "website" : "app"})` : meta.label;
  return (
    <li className="flex items-center gap-3 rounded-xl px-3 py-2.5 transition-colors hover:bg-white/[0.03]">
      <span className={`size-2 shrink-0 rounded-full ${DOT[meta.tone]}`} />
      <span className="min-w-0 flex-1">
        <span className={`block truncate text-sm ${meta.tone === "danger" ? "text-rose-200" : "text-white/80"}`}>{label}</span>
        {event.key && <span className="block truncate font-mono text-xs text-white/35">{event.key}</span>}
      </span>
      <time dateTime={event.ts} title={formatDateTime(event.ts)} className="shrink-0 text-xs text-white/40">
        {formatRelative(event.ts, now)}
      </time>
    </li>
  );
}

function StatusBadge({ status }: { status: ServiceStatus }) {
  return (
    <Badge tone={status === "up" ? "success" : status === "down" ? "danger" : "neutral"} dot>
      {statusWord(status)}
    </Badge>
  );
}

export function UpdatesPanel() {
  const { release, loading } = useLatestRelease();

  return (
    <div className="space-y-5">
      <Panel title="Latest build" description="The app installs updates on its own when auto-update is on.">
        {loading ? (
          <SkeletonRows rows={1} />
        ) : release ? (
          <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
            <div className="rounded-2xl border border-white/[0.07] bg-white/[0.02] p-5">
              <p className="flex items-center justify-between text-xs text-white/45">
                Byte executor <StatusBadge status={release.status} />
              </p>
              <p className="mt-2 font-mono text-2xl font-semibold text-white">v{release.version}</p>
              {release.robloxFull && <p className="mt-1 truncate font-mono text-xs text-white/40" title={release.robloxFull}>Roblox {release.robloxFull}</p>}
              {release.notes && <p className="mt-3 text-sm text-white/55">{release.notes}</p>}
            </div>
            {release.external && (
              <div className="rounded-2xl border border-white/[0.07] bg-white/[0.02] p-5">
                <p className="flex items-center justify-between text-xs text-white/45">
                  Byte External <StatusBadge status={release.external.status} />
                </p>
                <p className="mt-2 font-mono text-2xl font-semibold text-white">{release.external.version ? `v${release.external.version}` : "Unreleased"}</p>
                {release.external.notes && <p className="mt-3 text-sm text-white/55">{release.external.notes}</p>}
              </div>
            )}
          </div>
        ) : (
          <Alert tone="warning">Couldn't reach the release manifest. The app will still update itself.</Alert>
        )}
      </Panel>
      <Panel title="Release notes">
        <ol className="relative space-y-10 border-l border-white/[0.08] pl-8">
          {CHANGELOG.map((entry) => (
            <li key={entry.version} className="relative">
              <ReleaseEntry entry={entry} latest={release?.version === entry.version} />
            </li>
          ))}
        </ol>
      </Panel>
    </div>
  );
}

export function SupportPanel() {
  return (
    <Panel
      title="Get help"
      description="Support runs through tickets in the Discord. Pick the type that matches and staff who handle it will reply there."
      actions={
        <Button href={DISCORD_URL} icon={DiscordIcon} size="sm">
          Open Discord
        </Button>
      }
    >
      <ul className="grid grid-cols-1 gap-3 sm:grid-cols-2">
        {TICKET_TYPES.map(({ id, label, description, icon: Icon }) => (
          <li key={id} className="flex gap-3 rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4">
            <Icon className="mt-0.5 size-4.5 shrink-0 text-brand-300" />
            <span>
              <span className="block text-sm font-medium text-white">{label}</span>
              <span className="mt-0.5 block text-sm text-white/50">{description}</span>
            </span>
          </li>
        ))}
      </ul>
      <p className="mt-6 text-sm text-white/45">
        Before opening a ticket, the{" "}
        <SmartLink href="/#faq" className="text-brand-300 hover:text-brand-200">
          FAQ
        </SmartLink>{" "}
        covers keys, expiry, HWID moves and updates. Staff will never ask for your password.
      </p>
    </Panel>
  );
}

export function SettingsPanel(ctx: PanelContext) {
  const { profile, data } = ctx;
  return (
    <div className="space-y-5">
      <Panel title="Profile" description="Your username and Discord are how you sign in and how staff find you in tickets.">
        <dl className="divide-y divide-white/[0.06] overflow-hidden rounded-2xl border border-white/[0.07]">
          <Row icon={UserRound} label="Username" value={profile.username} />
          <Row
            icon={DiscordIcon}
            label="Discord"
            value={
              profile.discord.id ? (
                <span className="flex items-center gap-2.5">
                  <Avatar src={profile.discord.avatar_url} name={profile.discord.username} className="size-6 rounded-full text-xs" />@
                  {profile.discord.username ?? "unknown"}
                  <span className="font-mono text-xs text-white/35">{profile.discord.id}</span>
                </span>
              ) : (
                <span className="text-white/45">Not linked</span>
              )
            }
          />
          <Row icon={CircleCheck} label="Member since" value={formatDate(profile.created_at)} />
          {data && <Row icon={LockKeyhole} label="Password changed" value={formatRelative(data.account.password_changed_at, ctx.now)} />}
        </dl>
        <p className="mt-4 text-xs text-white/40">
          Usernames and the linked Discord can't be changed here. Open a General ticket if you need either moved.
        </p>
      </Panel>

      <Panel title="Change password" description="Changing it signs out every other browser and the Byte app on every PC.">
        <PasswordForm username={profile.username} handleAuthError={ctx.handleAuthError} onChanged={ctx.reload} />
      </Panel>

      <Panel title="Your data" description="Want something removed or changed? Staff handle data requests through a General ticket.">
        <div className="flex flex-wrap gap-3">
          <Button href={DISCORD_URL} icon={DiscordIcon} variant="subtle" size="sm">
            Open a ticket
          </Button>
          <Button variant="danger" size="sm" icon={LogOut} onClick={ctx.signOut}>
            Sign out of this browser
          </Button>
        </div>
      </Panel>
    </div>
  );
}

function Row({ icon: Icon, label, value }: { icon: ComponentType<{ className?: string }>; label: string; value: ReactNode }) {
  return (
    <div className="flex flex-col gap-1 bg-white/[0.015] p-4 sm:flex-row sm:items-center">
      <dt className="flex w-44 shrink-0 items-center gap-2.5 text-sm text-white/45">
        <Icon className="size-4" />
        {label}
      </dt>
      <dd className="min-w-0 text-sm text-white/85">{value}</dd>
    </div>
  );
}

function PasswordForm({
  username,
  handleAuthError,
  onChanged,
}: {
  username: string;
  handleAuthError: (e: unknown) => boolean;
  onChanged: () => void;
}) {
  const toast = useToast();
  const [current, setCurrent] = useState("");
  const [next, setNext] = useState("");
  const [confirm, setConfirm] = useState("");
  const [errors, setErrors] = useState<{ current?: string; next?: string; confirm?: string }>({});
  const [busy, setBusy] = useState(false);
  const currentRef = useRef<HTMLInputElement>(null);
  const nextRef = useRef<HTMLInputElement>(null);
  const confirmRef = useRef<HTMLInputElement>(null);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    const found: typeof errors = {};
    if (!current) found.current = "Enter your current password.";
    if (next.length < 8) found.next = "Use at least 8 characters.";
    else if (next.toLowerCase() === username.toLowerCase()) found.next = "Your password can't be your username.";
    else if (next === current) found.next = "Pick a password you haven't been using.";
    if (!found.next && confirm !== next) found.confirm = "The passwords don't match.";
    setErrors(found);
    if (found.current) return currentRef.current?.focus();
    if (found.next) return nextRef.current?.focus();
    if (found.confirm) return confirmRef.current?.focus();

    setBusy(true);
    try {
      const res = await api.changePassword(current, next);
      setCurrent("");
      setNext("");
      setConfirm("");
      toast.show({
        tone: "success",
        title: "Password changed",
        description: res.signed_out ? `Signed out ${res.signed_out} other device${res.signed_out === 1 ? "" : "s"}.` : undefined,
      });
      onChanged();
    } catch (err) {
      if (handleAuthError(err)) return;
      if (err instanceof ApiError && err.code === "wrong_password") {
        setErrors({ current: err.message });
        currentRef.current?.select();
      } else if (err instanceof ApiError && err.code === "weak_password") {
        setErrors({ next: err.message });
        nextRef.current?.focus();
      } else {
        toast.show({ tone: "error", title: "Password not changed", description: err instanceof ApiError ? err.message : undefined });
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <form onSubmit={submit} noValidate className="grid max-w-md gap-5">
      <input type="text" name="username" autoComplete="username" value={username} readOnly hidden />
      <PasswordField
        ref={currentRef}
        label="Current password"
        autoComplete="current-password"
        value={current}
        onChange={(e) => {
          setCurrent(e.target.value);
          setErrors((x) => ({ ...x, current: undefined }));
        }}
        error={errors.current}
      />
      <div>
        <PasswordField
          ref={nextRef}
          label="New password"
          autoComplete="new-password"
          value={next}
          onChange={(e) => {
            setNext(e.target.value);
            setErrors((x) => ({ ...x, next: undefined }));
          }}
          error={errors.next}
        />
        {!errors.next && <StrengthMeter password={next} />}
      </div>
      <PasswordField
        ref={confirmRef}
        label="Confirm new password"
        autoComplete="new-password"
        value={confirm}
        onChange={(e) => {
          setConfirm(e.target.value);
          setErrors((x) => ({ ...x, confirm: undefined }));
        }}
        error={errors.confirm}
      />
      <div>
        <Button type="submit" icon={Save} loading={busy}>
          Change password
        </Button>
      </div>
    </form>
  );
}
