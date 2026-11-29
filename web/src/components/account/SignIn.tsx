import { ArrowRight, Gift, KeyRound, LogIn, MonitorDown, ShieldCheck, Timer, UserRound } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useId, useRef, useState, type FormEvent } from "react";
import { api, ApiError, type Features, type SessionInfo } from "@/lib/api";
import { Alert } from "../ui/Alert";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Eyebrow } from "../ui/SectionHeading";
import { Field } from "../ui/Field";
import { SmartLink } from "../ui/SmartLink";
import { TabList } from "../ui/TabList";
import { PasswordField } from "./PasswordField";

const PERKS = [
  { icon: MonitorDown, text: "One login for the website and the Byte app" },
  { icon: KeyRound, text: "Your key, its tier and exactly when it expires" },
  { icon: Gift, text: "A free 24h key when yours runs out" },
  { icon: ShieldCheck, text: "Sessions, launches and security activity" },
];

type SignInProps = {
  features: Features;

  redirectError: string | null;
  onSignedIn: (session: SessionInfo) => void;
};

export function SignIn({ features, redirectError, onSignedIn }: SignInProps) {
  const [tab, setTab] = useState<"signin" | "register">("signin");
  const idBase = useId();

  return (
    <div className="mx-auto grid max-w-6xl grid-cols-1 items-start gap-12 px-5 pt-32 pb-24 sm:px-6 lg:grid-cols-[minmax(0,1fr)_minmax(0,1.05fr)] lg:gap-20 lg:pt-40">
      <div className="lg:pt-8">
        <Eyebrow>Byte account</Eyebrow>
        <h1 className="text-gradient text-4xl font-semibold tracking-tight sm:text-5xl">Your Byte, in one place</h1>
        <p className="mt-5 max-w-md text-lg text-white/55">
          Sign in with the same username and password you use in the Byte app. Anything you change here shows up there, and the other way round.
        </p>
        <ul className="mt-10 space-y-4">
          {PERKS.map(({ icon: Icon, text }) => (
            <li key={text} className="flex items-center gap-3.5 text-white/70">
              <span className="grid size-9 shrink-0 place-items-center rounded-xl border border-white/10 bg-white/[0.04] text-brand-300">
                <Icon className="size-4" />
              </span>
              {text}
            </li>
          ))}
        </ul>
      </div>

      <div className="relative">
        <div className="pointer-events-none absolute -inset-8 rounded-[3rem] bg-brand-600/15 blur-3xl" aria-hidden />
        <div className="glass relative rounded-[2rem] bg-ink/60 p-6 sm:p-8">
          <TabList
            label="Account access"
            items={[
              { id: "signin", label: "Sign in" },
              { id: "register", label: "Create account" },
            ]}
            value={tab}
            onChange={(id) => setTab(id as typeof tab)}
            idBase={idBase}
            className="rounded-2xl border border-white/[0.07] bg-white/[0.02] p-1 [&>button]:flex-1 [&>button]:justify-center"
          />

          {redirectError && (
            <Alert tone="danger" className="mt-6">
              {redirectError}
            </Alert>
          )}

          <AnimatePresence mode="wait" initial={false}>
            <motion.div
              key={tab}
              role="tabpanel"
              id={`${idBase}-panel-${tab}`}
              aria-labelledby={`${idBase}-tab-${tab}`}
              initial={{ opacity: 0, y: 8 }}
              animate={{ opacity: 1, y: 0 }}
              exit={{ opacity: 0, y: -8 }}
              transition={{ duration: 0.2 }}
              className="mt-7"
            >
              {tab === "signin" ? (
                <SignInForm features={features} onSignedIn={onSignedIn} onRegister={() => setTab("register")} />
              ) : (
                <RegisterStart features={features} onSignIn={() => setTab("signin")} />
              )}
            </motion.div>
          </AnimatePresence>
        </div>
      </div>
    </div>
  );
}

function DiscordButton({ label }: { label: string }) {
  return (
    <a
      href={api.discordUrl()}
      className="flex h-12 w-full items-center justify-center gap-2.5 rounded-full bg-white font-semibold text-black shadow-[0_0_20px_rgba(255,255,255,0.25)] transition-[background-color,transform] hover:bg-zinc-200 active:scale-[0.98]"
    >
      <DiscordIcon className="size-5" />
      {label}
    </a>
  );
}

function SignInForm({ features, onSignedIn, onRegister }: { features: Features; onSignedIn: SignInProps["onSignedIn"]; onRegister: () => void }) {
  const [username, setUsername] = useState("");
  const [password, setPassword] = useState("");
  const [errors, setErrors] = useState<{ username?: string; password?: string }>({});
  const [error, setError] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);
  const userRef = useRef<HTMLInputElement>(null);
  const passRef = useRef<HTMLInputElement>(null);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    setError(null);
    const next: typeof errors = {};
    if (!username.trim()) next.username = "Enter your username.";
    if (!password) next.password = "Enter your password.";
    setErrors(next);
    if (next.username) return userRef.current?.focus();
    if (next.password) return passRef.current?.focus();

    setSubmitting(true);
    try {
      onSignedIn(await api.login(username.trim(), password));
    } catch (err) {
      if (err instanceof ApiError && err.code === "rate_limited" && err.retryAfter) {
        setError(`Too many attempts. Try again in ${Math.ceil(err.retryAfter / 60)} minute${err.retryAfter > 60 ? "s" : ""}.`);
      } else {
        setError(err instanceof ApiError ? err.message : "Something went wrong. Try again.");
      }
      setPassword("");
      passRef.current?.focus();
    } finally {
      setSubmitting(false);
    }
  };

  return (
    <div>
      {error && (
        <Alert tone="danger" className="mb-6" onDismiss={() => setError(null)}>
          {error}
        </Alert>
      )}

      <form onSubmit={submit} noValidate className="space-y-5">
        <Field
          ref={userRef}
          label="Username"
          name="username"
          value={username}
          onChange={(e) => {
            setUsername(e.target.value);
            if (errors.username) setErrors((x) => ({ ...x, username: undefined }));
          }}
          autoComplete="username"
          autoCapitalize="none"
          spellCheck={false}
          maxLength={20}
          error={errors.username}
        />
        <PasswordField
          ref={passRef}
          label="Password"
          name="password"
          value={password}
          onChange={(e) => {
            setPassword(e.target.value);
            if (errors.password) setErrors((x) => ({ ...x, password: undefined }));
          }}
          autoComplete="current-password"
          error={errors.password}
        />
        <Button type="submit" loading={submitting} icon={LogIn} trailingIcon={ArrowRight} className="w-full">
          {submitting ? "Signing in" : "Sign in"}
        </Button>
      </form>

      {features.discord && (
        <>
          <div className="my-7 flex items-center gap-4 text-xs text-white/35" role="separator">
            <span className="h-px flex-1 bg-white/10" />
            or
            <span className="h-px flex-1 bg-white/10" />
          </div>
          <DiscordButton label="Continue with Discord" />
          <p className="mt-2.5 text-center text-xs text-white/40">Signs you in if your Discord already has a Byte account.</p>
        </>
      )}

      <p className="mt-7 text-center text-sm text-white/45">
        New to Byte accounts?{" "}
        <button type="button" onClick={onRegister} className="text-brand-300 underline-offset-4 hover:text-brand-200 hover:underline">
          Create one
        </button>
        . Forgot your password? Sign in with Discord, then change it under Settings.
      </p>
    </div>
  );
}

const STEPS = [
  { icon: DiscordIcon, title: "Connect Discord", text: "Proves who you are. Byte only reads your Discord ID and username." },
  { icon: KeyRound, title: "Add your Byte license", text: "The key you activated in the app, or a free 24h key." },
  { icon: UserRound, title: "Pick a username and password", text: "Use them to sign in here and in the Byte app." },
];

function RegisterStart({ features, onSignIn }: { features: Features; onSignIn: () => void }) {
  return (
    <div>
      <ol className="space-y-3">
        {STEPS.map(({ icon: Icon, title, text }, i) => (
          <li key={title} className="flex gap-4 rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4">
            <span className="grid size-10 shrink-0 place-items-center rounded-xl border border-brand-400/20 bg-brand-500/10 text-brand-300">
              <Icon className="size-4.5" />
            </span>
            <span className="min-w-0">
              <span className="block text-sm font-medium text-white">
                <span className="mr-2 font-mono text-xs text-white/35">0{i + 1}</span>
                {title}
              </span>
              <span className="mt-0.5 block text-sm text-white/50">{text}</span>
            </span>
          </li>
        ))}
      </ol>

      <div className="mt-7">
        {features.discord ? (
          <DiscordButton label="Start with Discord" />
        ) : (
          <Alert tone="warning">Sign-up is unavailable right now because Discord can't be reached. Try again shortly.</Alert>
        )}
      </div>

      <p className="mt-6 flex items-start gap-2 text-sm text-white/45">
        <Timer className="mt-0.5 size-4 shrink-0 text-white/35" />
        <span>
          No key yet?{" "}
          {features.workink_url
            ? "You can get a free 24h key during sign-up, or "
            : "Get a free 24h key from the Get Key button in the Byte app first, or "}
          <SmartLink href="/#pricing" className="text-brand-300 underline-offset-4 hover:text-brand-200 hover:underline">
            see plans
          </SmartLink>
          .
        </span>
      </p>
      <p className="mt-4 text-center text-sm text-white/45">
        Already have an account?{" "}
        <button type="button" onClick={onSignIn} className="text-brand-300 underline-offset-4 hover:text-brand-200 hover:underline">
          Sign in
        </button>
      </p>
    </div>
  );
}
