import { useEffect, useRef, useState } from "react";
import { ClaimError, Claiming, ClaimShell, IssuedKey } from "@/components/get/KeyResult";
import { api, ApiError, type KeyClaim } from "@/lib/api";
import type { Product } from "@/lib/getByte";

type Phase =
  | { kind: "claiming" }
  | { kind: "ok"; claim: KeyClaim }
  | { kind: "error"; title: string; message: string };

const CLAIM_CODE = /^[A-Za-z0-9_-]{43}$/;


function returnErrors(start: string): Record<string, { title: string; message: string }> {
  return {
    no_session: {
      title: `Start from ${start}`,
      message: `This link only works in the browser that started the LootLabs steps. Click ${start}, pick LootLabs, and finish the steps there.`,
    },
    used: {
      title: "This link was already used",
      message: `Each LootLabs run gives one key, once. Refreshing or reopening the page burns it. Start again from ${start}.`,
    },
    expired: {
      title: "That run expired",
      message: `LootLabs runs are valid for 30 minutes. Start again from ${start}.`,
    },
    too_fast: {
      title: "The ad steps weren't finished",
      message: "You came back before the LootLabs steps could be completed, so this run was cancelled. Start again and finish every step.",
    },
    wrong_link: {
      title: "That was the other product's link",
      message: `This run was started for a different product than the link you finished, so it was cancelled. Start again from ${start}.`,
    },
  };
}

export default function LootlabsClaim({ product = "executor" }: { product?: Product }) {
  const [phase, setPhase] = useState<Phase>({ kind: "claiming" });
  const started = useRef(false);
  const start = product === "external" ? "Get Byte External" : "Get Byte";

  useEffect(() => {
    if (started.current) return;
    started.current = true;

    const noClaim = {
      title: "Nothing to claim",
      message: `This page shows a key once, right after LootLabs sends you back. If you refreshed, that key is gone. Start again from ${start}.`,
    };
    const url = new URL(window.location.href);
    const code = url.hash.slice(1);
    const error = url.searchParams.get("error");
    
    
    window.history.replaceState(null, "", url.pathname);

    if (error) {
      setPhase({ kind: "error", ...(returnErrors(start)[error] ?? noClaim) });
      return;
    }
    if (!CLAIM_CODE.test(code)) {
      setPhase({ kind: "error", ...noClaim });
      return;
    }

    api.lootlabsClaim(code).then(
      (claim) => setPhase({ kind: "ok", claim }),
      (e) => {
        const err = e instanceof ApiError ? e : null;
        const title =
          err?.code === "claim_used" ? "This key link was already used"
          : err?.code === "daily_limit" ? "Daily limit reached"
          : err?.code === "rate_limited" ? "Too many attempts"
          : "Couldn't issue your key";
        setPhase({ kind: "error", title, message: err?.message ?? `Something went wrong. Start again from ${start}.` });
      },
    );
  }, [start]);

  return (
    <ClaimShell eyebrow={product === "external" ? "BYTE EXTERNAL · LOOTLABS · FREE 24H KEY" : "LOOTLABS · FREE 24H KEY"}>
      {phase.kind === "claiming" && <Claiming />}
      {phase.kind === "ok" && <IssuedKey claim={phase.claim} product={product} />}
      {phase.kind === "error" && <ClaimError title={phase.title} message={phase.message} product={product} />}
    </ClaimShell>
  );
}
