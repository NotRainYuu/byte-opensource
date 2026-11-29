import { RefreshCw, ServerOff } from "lucide-react";
import { useCallback, useEffect, useRef, useState } from "react";
import { AccountComingSoon } from "@/components/account/ComingSoon";
import { Dashboard } from "@/components/account/Dashboard";
import { SignIn } from "@/components/account/SignIn";
import { Signup } from "@/components/account/Signup";
import { Button } from "@/components/ui/Button";
import { DiscordIcon } from "@/components/ui/DiscordIcon";
import { Spinner } from "@/components/ui/Spinner";
import { useToast } from "@/components/ui/Toast";
import { ACCOUNTS_ENABLED, DISCORD_URL } from "@/config/site";
import { fetchSession, setAccountName } from "@/lib/accountName";
import { api, ApiError, REDIRECT_ERRORS, type Features, type SessionInfo } from "@/lib/api";
import { consumeSearchParams } from "@/lib/router";

type SignedIn = SessionInfo & { account: NonNullable<SessionInfo["account"]> };
type SigningUp = SessionInfo & { registration: NonNullable<SessionInfo["registration"]> };

type State =
  | { status: "loading" }
  | { status: "signed-out"; features: Features }
  | { status: "signing-up"; session: SigningUp }
  | { status: "signed-in"; session: SignedIn }
  | { status: "unavailable"; message: string };

const WORKINK_TOKEN = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

function toState(session: SessionInfo): State {
  if (session.authenticated && session.account) return { status: "signed-in", session: session as SignedIn };
  if (session.registration) return { status: "signing-up", session: session as SigningUp };
  return { status: "signed-out", features: session.features };
}

export default function Account() {
  return ACCOUNTS_ENABLED ? <AccountLive /> : <AccountComingSoon />;
}

function AccountLive() {
  const toast = useToast();
  const [state, setState] = useState<State>({ status: "loading" });
  const [redirectError, setRedirectError] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const once = useRef<{ workink?: string } | null>(null);

  useEffect(() => {
    if (state.status === "signed-in") setAccountName(state.session.account.username);
    else if (state.status === "signed-out" || state.status === "signing-up") setAccountName(null);
  }, [state]);

  const [slow, setSlow] = useState(false);
  useEffect(() => {
    if (state.status !== "loading") return;
    setSlow(false);
    const t = window.setTimeout(() => setSlow(true), 4000);
    return () => window.clearTimeout(t);
  }, [state.status]);

  const load = useCallback(async () => {
    setState({ status: "loading" });
    try {
      const session = await fetchSession();

      const token = once.current?.workink;
      if (token && once.current) {
        once.current.workink = undefined;
        if (!WORKINK_TOKEN.test(token)) {
          setNotice("That free key link isn't valid. Start the free key again.");
        } else if (!session.authenticated && !session.registration) {
          setNotice("Sign in first, then get your free key again. The checkpoint link only works once you're signed in.");
        } else {
          try {
            const res = await api.redeemFreeKey(token);
            toast.show({
              tone: "success",
              title: res.reused ? "You already have a free key" : "Free 24h key added",
              description: res.license.key,
            });
            setState(toState(await api.session()));
            return;
          } catch (error) {
            setNotice(error instanceof ApiError ? error.message : "The free key didn't go through. Try again.");
          }
        }
      }

      setState(toState(session));
    } catch (error) {
      setState({
        status: "unavailable",
        message: error instanceof ApiError ? error.message : "Byte's account service isn't responding right now.",
      });
    }
  }, [toast]);

  useEffect(() => {

    if (!once.current) {
      const params = consumeSearchParams(["error", "signed_in", "signup", "workink"]);
      once.current = { workink: params.workink };
      if (params.error) setRedirectError(REDIRECT_ERRORS[params.error] ?? "Discord sign-in didn't complete. Try again.");
      if (params.signed_in === "discord") toast.show({ tone: "success", title: "Signed in with Discord" });
      if (params.signup === "license") toast.show({ tone: "success", title: "Discord connected", description: "Next, add your Byte license." });
    }
    void load();
  }, [load, toast]);

  const onSessionExpired = useCallback(() => {
    toast.show({ tone: "info", title: "Your session ended", description: "Sign in again to continue." });
    void load();
  }, [load, toast]);

  if (state.status === "loading") {
    return (
      <div className="grid min-h-[80svh] place-items-center pt-24" aria-busy="true">
        <div className="flex flex-col items-center gap-4 text-white/45">
          <Spinner className="size-6" />
          <p className="text-sm">{slow ? "Still connecting to Byte's account service…" : "Checking your session…"}</p>
        </div>
      </div>
    );
  }

  if (state.status === "unavailable") {
    return (
      <div className="mx-auto flex min-h-[80svh] max-w-lg flex-col items-center justify-center px-5 pt-28 text-center">
        <span className="grid size-14 place-items-center rounded-2xl border border-white/10 bg-white/[0.04] text-white/55">
          <ServerOff className="size-6" />
        </span>
        <h1 className="mt-6 text-3xl font-semibold tracking-tight text-white">Accounts are offline</h1>
        <p className="mt-3 text-white/55">{state.message} Your key keeps working in Byte; this only affects the website.</p>
        <div className="mt-8 flex flex-col gap-3 sm:flex-row">
          <Button icon={RefreshCw} onClick={() => void load()}>
            Try again
          </Button>
          <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost">
            Check status in Discord
          </Button>
        </div>
      </div>
    );
  }

  if (state.status === "signed-out") {
    return (
      <SignIn
        features={state.features}
        redirectError={redirectError ?? notice}
        onSignedIn={(session) => {
          setRedirectError(null);
          setNotice(null);
          toast.show({ tone: "success", title: `Welcome back, ${session.account?.username ?? ""}`.trim() });
          setState(toState(session));
        }}
      />
    );
  }

  if (state.status === "signing-up") {
    return (
      <Signup
        session={state.session}
        notice={notice ?? redirectError}
        onDismissNotice={() => {
          setNotice(null);
          setRedirectError(null);
        }}
        onChange={(session) => setState(toState(session))}
        onCreated={(session) => {
          setNotice(null);
          toast.show({ tone: "success", title: "Account created", description: `Signed in as ${session.account?.username}. Use the same login in Byte.` });
          setState(toState(session));
        }}
        onCancelled={() => {
          setNotice(null);
          void load();
        }}
      />
    );
  }

  return (
    <Dashboard
      session={state.session}
      notice={notice ?? redirectError}
      onDismissNotice={() => {
        setNotice(null);
        setRedirectError(null);
      }}
      onSignedOut={() => {
        toast.show({ tone: "success", title: "Signed out" });
        setState({ status: "signed-out", features: state.session.features });
      }}
      onSessionExpired={onSessionExpired}
    />
  );
}
