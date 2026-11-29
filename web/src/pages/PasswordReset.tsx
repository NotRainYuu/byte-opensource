import { useEffect, useMemo, useRef, useState, type FormEvent } from "react";
import { KeyRound, LockKeyhole, ShieldCheck } from "lucide-react";
import { PasswordField, StrengthMeter } from "@/components/account/PasswordField";
import { Alert } from "@/components/ui/Alert";
import { Button } from "@/components/ui/Button";
import { useToast } from "@/components/ui/Toast";
import { api, ApiError } from "@/lib/api";
import { useRouter } from "@/lib/router";

const TOKEN_RE = /^[a-f0-9]{64}$/;

export default function PasswordReset() {
  const router = useRouter();
  const toast = useToast();

  const token = useMemo(() => {
    const url = new URL(window.location.href);
    return (url.searchParams.get("token") ?? "").trim();
  }, []);
  const tokenValid = TOKEN_RE.test(token);

  const [next, setNext] = useState("");
  const [confirm, setConfirm] = useState("");
  const [errors, setErrors] = useState<{ next?: string; confirm?: string; token?: string }>({});
  const [busy, setBusy] = useState(false);
  const [done, setDone] = useState(false);
  const nextRef = useRef<HTMLInputElement>(null);
  const confirmRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (tokenValid && !done) nextRef.current?.focus();
  }, [tokenValid, done]);

  if (!tokenValid) {
    return (
      <section className="mx-auto flex min-h-[70svh] max-w-md flex-col items-center justify-center px-5 pt-28 text-center">
        <span className="grid size-14 place-items-center rounded-2xl border border-white/10 bg-white/[0.04] text-white/55">
          <LockKeyhole className="size-6" />
        </span>
        <h1 className="mt-6 text-2xl font-semibold tracking-tight text-white">Reset link invalid</h1>
        <p className="mt-3 text-sm text-white/55">
          The link is missing a token or the token's format is wrong. Open the latest reset DM from the Byte bot or ask
          staff to send a new one.
        </p>
        <Button className="mt-6" href="/account">
          Back to account
        </Button>
      </section>
    );
  }

  if (done) {
    return (
      <section className="mx-auto flex min-h-[70svh] max-w-md flex-col items-center justify-center px-5 pt-28 text-center">
        <span className="grid size-14 place-items-center rounded-2xl border border-emerald-400/30 bg-emerald-500/10 text-emerald-300">
          <ShieldCheck className="size-6" />
        </span>
        <h1 className="mt-6 text-2xl font-semibold tracking-tight text-white">Password changed</h1>
        <p className="mt-3 text-sm text-white/55">
          You've been signed out of every device. Sign in with your new password to continue.
        </p>
        <Button className="mt-6" icon={KeyRound} onClick={() => router.navigate("/account")}>
          Go to sign in
        </Button>
      </section>
    );
  }

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    const found: typeof errors = {};
    if (next.length < 8) found.next = "Use at least 8 characters.";
    if (!found.next && confirm !== next) found.confirm = "The passwords don't match.";
    setErrors(found);
    if (found.next) return nextRef.current?.focus();
    if (found.confirm) return confirmRef.current?.focus();

    setBusy(true);
    try {
      const r = await api.resetPassword(token, next);
      toast.show({
        tone: "success",
        title: "Password changed",
        description: r.signed_out ? `Signed out ${r.signed_out} device${r.signed_out === 1 ? "" : "s"}.` : undefined,
      });
      setDone(true);
    } catch (err) {
      if (err instanceof ApiError) {
        if (err.code === "expired_token" || err.code === "bad_token") {
          setErrors({ token: err.message });
        } else if (err.code === "weak_password") {
          setErrors({ next: err.message });
          nextRef.current?.focus();
        } else {
          toast.show({ tone: "error", title: "Password not changed", description: err.message });
        }
      } else {
        toast.show({ tone: "error", title: "Password not changed" });
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <section className="mx-auto max-w-md px-5 pt-28 pb-24">
      <header className="mb-8 text-center">
        <span className="inline-grid size-14 place-items-center rounded-2xl border border-white/10 bg-white/[0.04] text-white/55">
          <LockKeyhole className="size-6" />
        </span>
        <h1 className="mt-4 text-2xl font-semibold tracking-tight text-white">Set a new password</h1>
        <p className="mt-3 text-sm text-white/55">
          A Byte admin or staff member started this reset. Choose a new password and we'll sign you back in on every
          device.
        </p>
      </header>

      {errors.token && (
        <Alert tone="danger" className="mb-5">
          {errors.token}
        </Alert>
      )}

      <form onSubmit={submit} noValidate className="grid gap-5">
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
          <Button type="submit" icon={LockKeyhole} loading={busy} className="w-full justify-center">
            Change password
          </Button>
        </div>
      </form>

      <p className="mt-6 text-center text-xs text-white/35">
        The link stops working after 30 minutes or once you've used it.
      </p>
    </section>
  );
}
