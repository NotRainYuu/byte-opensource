import { useEffect, useRef, useState } from "react";
import { ClaimError, Claiming, ClaimShell, IssuedKey } from "@/components/get/KeyResult";
import { api, ApiError, type KeyClaim } from "@/lib/api";






type Phase =
  | { kind: "claiming" }
  | { kind: "ok"; claim: KeyClaim }
  | { kind: "error"; title: string; message: string };

const TOKEN = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

export default function ExternalWorkinkClaim() {
  const [phase, setPhase] = useState<Phase>({ kind: "claiming" });
  const started = useRef(false);

  useEffect(() => {
    if (started.current) return;
    started.current = true;

    const url = new URL(window.location.href);
    const token = url.searchParams.get("token") ?? "";
    
    window.history.replaceState(null, "", url.pathname);

    if (!TOKEN.test(token)) {
      setPhase({
        kind: "error",
        title: "Nothing to claim",
        message: "This page gives a key once, right after work.ink sends you back. If you refreshed, that key is gone. Start again from Get Byte External.",
      });
      return;
    }

    api.externalWorkinkClaim(token).then(
      (claim) => setPhase({ kind: "ok", claim }),
      (e) => {
        const err = e instanceof ApiError ? e : null;
        const title =
          err?.code === "invalid_token" ? "This checkpoint was already used"
          : err?.code === "wrong_link" ? "That checkpoint wasn't for Byte External"
          : err?.code === "daily_limit" ? "Daily limit reached"
          : err?.code === "rate_limited" ? "Too many attempts"
          : "Couldn't issue your key";
        setPhase({ kind: "error", title, message: err?.message ?? "Something went wrong. Start again from Get Byte External." });
      },
    );
  }, []);

  return (
    <ClaimShell eyebrow="BYTE EXTERNAL · WORK.INK · FREE 24H KEY">
      {phase.kind === "claiming" && <Claiming />}
      {phase.kind === "ok" && <IssuedKey claim={phase.claim} product="external" />}
      {phase.kind === "error" && <ClaimError title={phase.title} message={phase.message} product="external" />}
    </ClaimShell>
  );
}
