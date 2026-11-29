import { Activity, Gauge, KeyRound, Radio, RefreshCw, Rocket, Shield, Users } from "lucide-react";
import { useCallback, useEffect, useState, type ReactNode } from "react";
import { AdminProvider } from "@/components/admin/context";
import { KeyDrawer, KeysView } from "@/components/admin/KeysView";
import { ActivityView, OverviewView, SessionsView } from "@/components/admin/OtherViews";
import { ReleasesView } from "@/components/admin/ReleasesView";
import { UserDrawer, UsersView } from "@/components/admin/UsersView";
import { Button } from "@/components/ui/Button";
import { Spinner } from "@/components/ui/Spinner";
import { TabList } from "@/components/ui/TabList";
import { api, ApiError, type AdminOverview } from "@/lib/api";

type Gate =
  | { kind: "loading" }
  | { kind: "ready" }
  | { kind: "signed-out" }
  | { kind: "forbidden"; reason: string }
  | { kind: "error"; message: string };

const VIEWS = [
  { id: "overview", label: "Overview", icon: Gauge },
  { id: "users", label: "Users", icon: Users },
  { id: "keys", label: "Keys", icon: KeyRound },
  { id: "sessions", label: "Live", icon: Radio },
  { id: "releases", label: "Releases", icon: Rocket },
  { id: "activity", label: "Activity", icon: Activity },
] as const;
type View = (typeof VIEWS)[number]["id"];

function initialView(): View {
  const v = new URLSearchParams(window.location.search).get("tab");
  return VIEWS.some((x) => x.id === v) ? (v as View) : "overview";
}

function forbiddenText(reason: string) {
  if (reason === "missing_role") return "Your Discord account doesn't have a staff role in the Byte Discord.";
  if (reason === "not_in_guild") return "The Discord account linked to this Byte account isn't in the Byte Discord.";
  return "The admin panel couldn't check your Discord roles right now. Try again in a minute.";
}

export default function Admin() {
  const [gate, setGate] = useState<Gate>({ kind: "loading" });
  const [overview, setOverview] = useState<AdminOverview | null>(null);
  const [view, setViewState] = useState<View>(initialView);
  const [openUser, setOpenUser] = useState<string | null>(null);
  const [openKey, setOpenKey] = useState<string | null>(null);
  const [reloadToken, setReloadToken] = useState(0);

  const setView = (v: View) => {
    setViewState(v);
    const url = new URL(window.location.href);
    url.searchParams.delete("linked");
    url.searchParams.set("tab", v);
    window.history.replaceState(null, "", url);
  };

  const loadOverview = useCallback(async () => {
    try {
      setOverview(await api.adminOverview());
      setGate({ kind: "ready" });
    } catch (e) {
      if (!(e instanceof ApiError)) setGate({ kind: "error", message: "Something went wrong loading the panel." });
      else if (e.status === 401) setGate({ kind: "signed-out" });
      else if (e.status === 403) {
        const reason = typeof e.details?.reason === "string" ? e.details.reason : e.code;
        setGate({ kind: "forbidden", reason });
      } else setGate({ kind: "error", message: e.message });
    }
  }, []);

  useEffect(() => {
    void loadOverview();
    const url = new URL(window.location.href);
    if (url.searchParams.has("linked")) {
      url.searchParams.delete("linked");
      window.history.replaceState(null, "", url);
    }
  }, [loadOverview]);

  useEffect(() => {
    if (gate.kind !== "ready") return;
    const t = window.setInterval(() => void loadOverview(), 30000);
    return () => window.clearInterval(t);
  }, [gate.kind, loadOverview]);

  const changed = useCallback(() => {
    setReloadToken((n) => n + 1);
    void loadOverview();
  }, [loadOverview]);

  if (gate.kind === "loading") {
    return (
      <div className="grid min-h-[70svh] place-items-center text-white/40">
        <Spinner className="size-6" />
      </div>
    );
  }

  if (gate.kind === "signed-out") {
    return (
      <GateMessage title="Sign in to continue">
        <p>Sign in with the Byte account that has your Discord linked.</p>
        <Button className="mt-6" href="/account">Sign in</Button>
      </GateMessage>
    );
  }

  if (gate.kind === "forbidden" && gate.reason === "no_discord") {
    return (
      <GateMessage title="Link Discord to continue">
        <p>Admin access comes from your roles in the Byte Discord, and this account has no Discord linked yet.</p>
        <Button className="mt-6" onClick={() => (window.location.href = api.discordUrl("/admin"))}>
          Link Discord
        </Button>
      </GateMessage>
    );
  }

  if (gate.kind === "forbidden") {
    return (
      <GateMessage title="No access">
        <p>{forbiddenText(gate.reason)}</p>
        <Button className="mt-6" variant="subtle" href="/account">Back to your account</Button>
      </GateMessage>
    );
  }

  if (gate.kind === "error" || !overview) {
    return (
      <GateMessage title="Couldn't load the admin panel">
        <p>{gate.kind === "error" ? gate.message : "Something went wrong loading the panel."}</p>
        <Button className="mt-6" icon={RefreshCw} onClick={() => window.location.reload()}>Try again</Button>
      </GateMessage>
    );
  }

  const openKeyFromAnywhere = (key: string) => setOpenKey(key);
  const openUserFromAnywhere = (id: string) => {
    setOpenKey(null);
    setOpenUser(id);
  };

  return (
    <AdminProvider canRelease={overview.me.can_release}>
      <div className="mx-auto max-w-7xl px-5 pt-28 pb-24 sm:px-6 lg:pt-32">
        <header className="flex flex-col gap-4 sm:flex-row sm:items-end sm:justify-between">
          <div>
            <p className="flex items-center gap-2 text-sm text-white/45">
              <Shield className="size-4" /> Admin
            </p>
            <h1 className="mt-1 text-2xl font-semibold tracking-tight text-white sm:text-3xl">Byte control panel</h1>
            <p className="mt-1 text-sm text-white/50">
              Signed in as {overview.me.discord_username ? `@${overview.me.discord_username}` : overview.me.discord_id}
              {overview.me.can_release ? " · developer" : ""}
            </p>
          </div>
          <div className="flex flex-wrap gap-2">
            <Button variant="subtle" size="sm" icon={RefreshCw} onClick={changed}>
              Refresh
            </Button>
            <Button variant="subtle" size="sm" href="/account">
              Account
            </Button>
          </div>
        </header>

        <section className="surface mt-8 rounded-3xl p-5 sm:p-7">
          <TabList
            label="Admin views"
            items={VIEWS.map(({ id, label, icon }) => ({
              id,
              label,
              icon,
              meta:
                id === "users" ? overview.accounts : id === "keys" ? overview.licenses : id === "sessions" ? overview.live_sessions : undefined,
            }))}
            value={view}
            onChange={(id) => setView(id as View)}
            size="sm"
            className="scrollbar-none -mx-1 overflow-x-auto"
          />

          {view === "overview" && <OverviewView overview={overview} onChanged={changed} onJump={setView} />}
          {view === "users" && <UsersView onOpenUser={openUserFromAnywhere} reloadToken={reloadToken} />}
          {view === "keys" && <KeysView onOpenKey={openKeyFromAnywhere} onChanged={changed} reloadToken={reloadToken} />}
          {view === "sessions" && <SessionsView onOpenKey={openKeyFromAnywhere} reloadToken={reloadToken} />}
          {view === "releases" && <ReleasesView />}
          {view === "activity" && <ActivityView reloadToken={reloadToken} />}
        </section>
      </div>

      <UserDrawer id={openUser} onClose={() => setOpenUser(null)} onChanged={changed} onOpenKey={openKeyFromAnywhere} />
      <KeyDrawer keyId={openKey} onClose={() => setOpenKey(null)} onChanged={changed} onOpenUser={openUserFromAnywhere} />
    </AdminProvider>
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
