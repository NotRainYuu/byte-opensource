import { History, KeyRound, LayoutDashboard, LifeBuoy, LogOut, MonitorSmartphone, Settings, ShieldCheck, Store } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useCallback, useEffect, useId, useMemo, useState, type JSX } from "react";
import { useNow } from "@/hooks/useNow";
import { useResource } from "@/hooks/useResource";
import { api, ApiError, type SessionInfo } from "@/lib/api";
import { formatDate } from "@/lib/format";
import { Alert } from "../ui/Alert";
import { Badge } from "../ui/Badge";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { TabList } from "../ui/TabList";
import {
  LicensesPanel,
  OverviewPanel,
  SecurityPanel,
  SessionsPanel,
  SettingsPanel,
  SupportPanel,
  UpdatesPanel,
  type PanelContext,
} from "./panels";
import { Avatar } from "./shared";

const TABS = [
  { id: "overview", label: "Overview", icon: LayoutDashboard },
  { id: "licenses", label: "Keys", icon: KeyRound },
  { id: "sessions", label: "Sessions", icon: MonitorSmartphone },
  { id: "security", label: "Security", icon: ShieldCheck },
  { id: "updates", label: "Updates", icon: History },
  { id: "support", label: "Support", icon: LifeBuoy },
  { id: "settings", label: "Settings", icon: Settings },
] as const;

type TabId = (typeof TABS)[number]["id"];

const PANELS: Record<TabId, (ctx: PanelContext) => JSX.Element> = {
  overview: OverviewPanel,
  licenses: LicensesPanel,
  sessions: SessionsPanel,
  security: SecurityPanel,
  updates: UpdatesPanel,
  support: SupportPanel,
  settings: SettingsPanel,
};

const readTab = (): TabId => {
  const id = new URLSearchParams(window.location.search).get("tab");
  return TABS.some((t) => t.id === id) ? (id as TabId) : "overview";
};

type DashboardProps = {
  session: SessionInfo & { account: NonNullable<SessionInfo["account"]> };
  initialTab?: TabId;

  notice?: string | null;
  onDismissNotice?: () => void;
  onSignedOut: () => void;
  onSessionExpired: () => void;
};

export function Dashboard({ session, initialTab, notice, onDismissNotice, onSignedOut, onSessionExpired }: DashboardProps) {
  const [tab, setTabState] = useState<TabId>(initialTab ?? readTab);
  const [signingOut, setSigningOut] = useState(false);
  const idBase = useId();

  const handleAuthError = useCallback(
    (error: unknown) => {
      if (error instanceof ApiError && error.status === 401) {
        onSessionExpired();
        return true;
      }
      return false;
    },
    [onSessionExpired],
  );

  const data = useResource(() => api.account(), handleAuthError);

  const skew = useMemo(() => (data.data ? new Date(data.data.server_time).getTime() - Date.now() : 0), [data.data]);
  const now = useNow(1000) + skew;

  const nextExpiry = useMemo(() => {
    const times = (data.data?.licenses ?? [])
      .filter((l) => l.status === "active" && l.expires_at)
      .map((l) => new Date(l.expires_at!).getTime());
    return times.length ? Math.min(...times) : null;
  }, [data.data]);
  const { reload, loading } = data;
  useEffect(() => {
    if (nextExpiry !== null && now >= nextExpiry && !loading) void reload();
  }, [now, nextExpiry, loading, reload]);

  const setTab = (id: TabId) => {
    setTabState(id);
    const url = new URL(window.location.href);
    if (id === "overview") url.searchParams.delete("tab");
    else url.searchParams.set("tab", id);
    window.history.replaceState(null, "", url.pathname + url.search);
    if (window.scrollY > 300) window.scrollTo({ top: 0 });
  };

  const signOut = async () => {
    setSigningOut(true);
    try {
      await api.logout();
    } catch {

    }

    const url = new URL(window.location.href);
    url.searchParams.delete("tab");
    window.history.replaceState(null, "", url.pathname + url.search);
    onSignedOut();
  };

  const profile = data.data?.account ?? session.account;
  const ctx: PanelContext = {
    profile,
    features: data.data?.features ?? session.features,
    data: data.data,
    dataError: data.error,
    dataLoading: data.loading,
    reload: () => void data.reload(),
    now,
    handleAuthError,
    goTo: (id) => setTab(id as TabId),
    signOut,
  };
  const Panel = PANELS[tab];

  return (
    <div className="mx-auto max-w-7xl px-5 pt-28 pb-24 sm:px-6 lg:pt-32">
      <header className="flex flex-col gap-6 sm:flex-row sm:items-center sm:justify-between">
        <div className="flex items-center gap-4">
          <Avatar src={profile.discord.avatar_url} name={profile.username} className="size-14 rounded-2xl text-xl ring-1 ring-white/10" />
          <div className="min-w-0">
            <p className="text-sm text-white/45">Signed in as</p>
            <h1 className="truncate text-2xl font-semibold tracking-tight text-white sm:text-3xl">{profile.username}</h1>
            <div className="mt-1.5 flex flex-wrap gap-2">
              {profile.discord.username && (
                <Badge tone="brand">
                  <DiscordIcon className="size-3" /> @{profile.discord.username}
                </Badge>
              )}
              <Badge tone="neutral">Member since {formatDate(profile.created_at)}</Badge>
            </div>
          </div>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          {data.data?.is_admin ? (
            <Button
              variant="primary"
              size="sm"
              icon={ShieldCheck}
              onClick={() => { window.location.href = "/admin"; }}
            >
              Admin dashboard
            </Button>
          ) : null}
          {data.data?.is_reseller ? (
            <Button variant="primary" size="sm" icon={Store} href="/reseller">
              Reseller panel
            </Button>
          ) : null}
          <Button variant="subtle" size="sm" icon={LogOut} onClick={signOut} loading={signingOut}>
            Sign out
          </Button>
        </div>
      </header>

      {notice && (
        <Alert tone="danger" className="mt-8" onDismiss={onDismissNotice}>
          {notice}
        </Alert>
      )}

      <div className="mt-10 grid grid-cols-1 gap-6 lg:grid-cols-[15rem_minmax(0,1fr)] lg:gap-10">
        <nav aria-label="Account sections" className="lg:sticky lg:top-28 lg:self-start space-y-2">
          <TabList
            label="Account sections"
            items={TABS.map(({ id, label, icon }) => ({ id, label, icon }))}
            value={tab}
            onChange={(id) => setTab(id as TabId)}
            idBase={idBase}
            className="scrollbar-none surface -mx-1 overflow-x-auto rounded-2xl p-1.5 lg:mx-0 lg:flex-col lg:[&>button]:w-full"
          />
          {data.data?.is_admin ? (
            <a
              href="/admin"
              className="surface -mx-1 flex items-center gap-2 rounded-2xl p-3 text-sm font-medium text-brand-200 ring-1 ring-brand-400/20 transition-colors hover:bg-brand-500/10 hover:text-brand-100 lg:mx-0"
            >
              <ShieldCheck className="size-4" />
              Admin dashboard
            </a>
          ) : null}
          {data.data?.is_reseller ? (
            <a
              href="/reseller"
              className="surface -mx-1 flex items-center gap-2 rounded-2xl p-3 text-sm font-medium text-white/70 transition-colors hover:bg-white/[0.04] hover:text-white lg:mx-0"
            >
              <Store className="size-4" />
              Reseller panel
            </a>
          ) : null}
        </nav>

        <AnimatePresence mode="wait" initial={false}>
          <motion.div
            key={tab}
            role="tabpanel"
            id={`${idBase}-panel-${tab}`}
            aria-labelledby={`${idBase}-tab-${tab}`}
            tabIndex={-1}
            initial={{ opacity: 0, y: 10 }}
            animate={{ opacity: 1, y: 0 }}
            exit={{ opacity: 0, y: -6 }}
            transition={{ duration: 0.25, ease: [0.16, 1, 0.3, 1] }}
            className="min-w-0 outline-none"
          >
            <Panel {...ctx} />
          </motion.div>
        </AnimatePresence>
      </div>
    </div>
  );
}
