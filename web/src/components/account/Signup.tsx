import { ArrowLeft, ArrowRight, Check, Gift, KeyRound, UserRoundPlus, X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useRef, useState, type FormEvent } from "react";
import { api, ApiError, KEY_PATTERN, USERNAME_PATTERN, type LicenseBrief, type SessionInfo } from "@/lib/api";
import { formatDateTime } from "@/lib/format";
import { Alert } from "../ui/Alert";
import { Badge } from "../ui/Badge";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Field } from "../ui/Field";
import { Eyebrow } from "../ui/SectionHeading";
import { PasswordField, StrengthMeter } from "./PasswordField";
import { Avatar, STATUS_META, sourceLabel } from "./shared";

type SigningUp = SessionInfo & { registration: NonNullable<SessionInfo["registration"]> };

type SignupProps = {
  session: SigningUp;
  notice: string | null;
  onDismissNotice: () => void;
  onChange: (session: SessionInfo) => void;
  onCreated: (session: SessionInfo) => void;
  onCancelled: () => void;
};

const STEPS = ["Discord", "License", "Login"] as const;

export function Signup({ session, notice, onDismissNotice, onChange, onCreated, onCancelled }: SignupProps) {
  const { registration, features } = session;
  const [changingKey, setChangingKey] = useState(false);
  const [cancelling, setCancelling] = useState(false);
  const step = registration.license && !changingKey ? 2 : 1;

  const cancel = async () => {
    setCancelling(true);
    try {
      await api.registerCancel();
    } catch {

    }
    onCancelled();
  };

  const expired = (error: unknown) => {
    if (error instanceof ApiError && error.code === "signup_expired") {
      onCancelled();
      return true;
    }
    return false;
  };

  return (
    <div className="mx-auto max-w-2xl px-5 pt-32 pb-24 sm:px-6 lg:pt-40">
      <Eyebrow>Create your Byte account</Eyebrow>
      <div className="flex flex-wrap items-center justify-between gap-4">
        <div className="flex items-center gap-3.5">
          <Avatar src={registration.discord.avatar_url} name={registration.discord.username} className="size-12 rounded-full text-lg ring-2 ring-white/30" />
          <div>
            <p className="text-sm text-zinc-400">Signing up as</p>
            <p className="flex items-center gap-2 text-lg font-semibold text-white">
              <DiscordIcon className="size-4 text-zinc-300" />@{registration.discord.username}
            </p>
          </div>
        </div>
        <Button variant="subtle" size="sm" icon={X} onClick={cancel} loading={cancelling}>
          Cancel sign-up
        </Button>
      </div>

      <ol className="mt-10 grid grid-cols-3 gap-2" aria-label="Sign-up progress">
        {STEPS.map((label, i) => {
          const done = i < step;
          const active = i === step;
          return (
            <li key={label} aria-current={active ? "step" : undefined}>
              <span className={`block h-1 rounded-full ${done ? "bg-emerald-400/80" : active ? "bg-brand-400" : "bg-white/10"}`} />
              <span className={`mt-2.5 flex items-center gap-1.5 text-xs ${active ? "text-white" : done ? "text-emerald-200/80" : "text-white/40"}`}>
                {done && <Check className="size-3.5" />}
                <span className="font-mono text-white/35">0{i + 1}</span> {label}
              </span>
            </li>
          );
        })}
      </ol>

      {notice && (
        <Alert tone="danger" className="mt-8" onDismiss={onDismissNotice}>
          {notice}
        </Alert>
      )}

      <div className="glass mt-8 rounded-[2rem] bg-ink/60 p-6 sm:p-8">
        <AnimatePresence mode="wait" initial={false}>
          <motion.div
            key={step}
            initial={{ opacity: 0, y: 8 }}
            animate={{ opacity: 1, y: 0 }}
            exit={{ opacity: 0, y: -8 }}
            transition={{ duration: 0.2 }}
          >
            {step === 1 ? (
              <LicenseStep
                workinkUrl={features.workink_url}
                onBack={registration.license ? () => setChangingKey(false) : undefined}
                onExpired={expired}
                onAdded={(next) => {
                  setChangingKey(false);
                  onChange({ ...session, registration: next });
                }}
              />
            ) : (
              <CredentialsStep
                license={registration.license!}
                onChangeKey={() => setChangingKey(true)}
                onExpired={expired}
                onCreated={onCreated}
              />
            )}
          </motion.div>
        </AnimatePresence>
      </div>

      <p className="mt-6 text-center text-xs text-white/35">
        Finish by {formatDateTime(registration.expires_at)} or the sign-up resets and you'll start again with Discord.
      </p>
    </div>
  );
}

function LicenseStep({
  workinkUrl,
  onBack,
  onExpired,
  onAdded,
}: {
  workinkUrl: string | null;
  onBack?: () => void;
  onExpired: (error: unknown) => boolean;
  onAdded: (registration: SigningUp["registration"]) => void;
}) {
  const [key, setKey] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const inputRef = useRef<HTMLInputElement>(null);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    const value = key.trim();
    if (!KEY_PATTERN.test(value)) {
      setError("Enter a key like BYTE-XXXX-XXXX-XXXX-XXXX.");
      inputRef.current?.focus();
      return;
    }
    setBusy(true);
    setError(null);
    try {
      onAdded((await api.registerLicense(value)).registration);
    } catch (err) {
      if (onExpired(err)) return;
      setError(err instanceof ApiError ? err.message : "That key couldn't be checked. Try again.");
      inputRef.current?.select();
    } finally {
      setBusy(false);
    }
  };

  return (
    <div>
      <h2 className="flex items-center gap-2.5 text-xl font-semibold text-white">
        <KeyRound className="size-5 text-brand-300" /> Add your Byte license
      </h2>
      <p className="mt-2 text-sm text-white/55">
        Use the key you activated in the Byte app. It's linked to your Discord and becomes your account's key.
      </p>

      <form onSubmit={submit} noValidate className="mt-6">
        <Field
          ref={inputRef}
          label="License key"
          name="license_key"
          value={key}
          onChange={(e) => {
            setKey(e.target.value.toUpperCase().replace(/\s+/g, "-"));
            setError(null);
          }}
          placeholder="BYTE-XXXX-XXXX-XXXX-XXXX"
          autoComplete="off"
          autoCapitalize="characters"
          spellCheck={false}
          maxLength={128}
          error={error}
          className="[&_input]:font-mono [&_input]:tracking-wide"
        />
        <div className="mt-6 flex flex-col-reverse gap-3 sm:flex-row sm:justify-between">
          {onBack ? (
            <Button variant="subtle" icon={ArrowLeft} onClick={onBack}>
              Keep the previous key
            </Button>
          ) : (
            <span />
          )}
          <Button type="submit" loading={busy} trailingIcon={ArrowRight}>
            Use this key
          </Button>
        </div>
      </form>

      <div className="my-7 flex items-center gap-4 text-xs text-white/35" role="separator">
        <span className="h-px flex-1 bg-white/10" />
        no key yet?
        <span className="h-px flex-1 bg-white/10" />
      </div>

      {workinkUrl ? (
        <div className="flex flex-col gap-3 rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4 sm:flex-row sm:items-center">
          <Gift className="size-5 shrink-0 text-brand-300" />
          <p className="flex-1 text-sm text-white/60">Complete one work.ink checkpoint for a free 24h key. You'll come straight back here.</p>
          <Button href={workinkUrl} variant="subtle" size="sm" trailingIcon={ArrowRight}>
            Get a free key
          </Button>
        </div>
      ) : (
        <p className="flex gap-3 rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4 text-sm text-white/60">
          <Gift className="mt-0.5 size-5 shrink-0 text-brand-300" />
          Open the Byte app and choose Get a free 24-hour key on the activation screen, then paste that key here.
        </p>
      )}
    </div>
  );
}

function LicensePreview({ license, onChange }: { license: LicenseBrief; onChange: () => void }) {
  const status = STATUS_META[license.status];
  return (
    <div className="flex flex-wrap items-center gap-3 rounded-2xl border border-white/[0.08] bg-white/[0.025] p-4">
      <KeyRound className="size-4 text-white/40" />
      <span className="font-mono text-sm tracking-wide text-white">{license.key}</span>
      <Badge tone={status.tone} dot>
        {status.label}
      </Badge>
      <Badge tone="neutral">{sourceLabel(license)}</Badge>
      <Badge tone="brand">{license.tier}</Badge>
      <button type="button" onClick={onChange} className="ml-auto text-sm text-brand-300 hover:text-brand-200">
        Change
      </button>
      {license.status === "expired" && (
        <p className="w-full text-xs text-amber-200/80">
          This key has expired. You can still create the account and renew from your dashboard.
        </p>
      )}
      {license.status === "active" && license.expires_at && (
        <p className="w-full text-xs text-white/40">Runs until {formatDateTime(license.expires_at)}.</p>
      )}
    </div>
  );
}

function CredentialsStep({
  license,
  onChangeKey,
  onExpired,
  onCreated,
}: {
  license: LicenseBrief;
  onChangeKey: () => void;
  onExpired: (error: unknown) => boolean;
  onCreated: (session: SessionInfo) => void;
}) {
  const [username, setUsername] = useState("");
  const [password, setPassword] = useState("");
  const [confirm, setConfirm] = useState("");
  const [errors, setErrors] = useState<{ username?: string; password?: string; confirm?: string }>({});
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const userRef = useRef<HTMLInputElement>(null);
  const passRef = useRef<HTMLInputElement>(null);
  const confirmRef = useRef<HTMLInputElement>(null);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    setError(null);
    const name = username.trim();
    const next: typeof errors = {};
    if (!USERNAME_PATTERN.test(name)) next.username = "3 to 20 characters: letters, numbers and underscores.";
    if (password.length < 8) next.password = "Use at least 8 characters.";
    else if (password.toLowerCase() === name.toLowerCase()) next.password = "Your password can't be your username.";
    if (!next.password && confirm !== password) next.confirm = "The passwords don't match.";
    setErrors(next);
    if (next.username) return userRef.current?.focus();
    if (next.password) return passRef.current?.focus();
    if (next.confirm) return confirmRef.current?.focus();

    setBusy(true);
    try {
      onCreated(await api.registerComplete(name, password));
    } catch (err) {
      if (onExpired(err)) return;
      if (err instanceof ApiError && (err.code === "username_taken" || err.code === "invalid_username")) {
        setErrors({ username: err.message });
        userRef.current?.focus();
      } else if (err instanceof ApiError && err.code === "weak_password") {
        setErrors({ password: err.message });
        passRef.current?.focus();
      } else {
        setError(err instanceof ApiError ? err.message : "The account couldn't be created. Try again.");
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <div>
      <h2 className="flex items-center gap-2.5 text-xl font-semibold text-white">
        <UserRoundPlus className="size-5 text-brand-300" /> Choose how you sign in
      </h2>
      <p className="mt-2 text-sm text-white/55">You'll use this username and password on this website and in the Byte app.</p>

      <div className="mt-6">
        <LicensePreview license={license} onChange={onChangeKey} />
      </div>

      {error && (
        <Alert tone="danger" className="mt-6" onDismiss={() => setError(null)}>
          {error}
        </Alert>
      )}

      <form onSubmit={submit} noValidate className="mt-6 space-y-5">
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
          hint="Letters, numbers and underscores. Not case-sensitive when you sign in."
        />
        <div>
          <PasswordField
            ref={passRef}
            label="Password"
            name="new-password"
            value={password}
            onChange={(e) => {
              setPassword(e.target.value);
              if (errors.password) setErrors((x) => ({ ...x, password: undefined }));
            }}
            autoComplete="new-password"
            error={errors.password}
          />
          {!errors.password && <StrengthMeter password={password} />}
        </div>
        <PasswordField
          ref={confirmRef}
          label="Confirm password"
          name="confirm-password"
          value={confirm}
          onChange={(e) => {
            setConfirm(e.target.value);
            if (errors.confirm) setErrors((x) => ({ ...x, confirm: undefined }));
          }}
          autoComplete="new-password"
          error={errors.confirm}
        />
        <Button type="submit" loading={busy} icon={UserRoundPlus} trailingIcon={ArrowRight} className="w-full">
          {busy ? "Creating your account" : "Create account"}
        </Button>
      </form>
    </div>
  );
}
