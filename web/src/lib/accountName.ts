import { useEffect, useSyncExternalStore } from "react";
import { ACCOUNTS_ENABLED } from "@/config/site";
import { api, type SessionInfo } from "./api";

// Signed-in username for the navbar. undefined = not checked yet, null = signed out.
let name: string | null | undefined = undefined;
const listeners = new Set<() => void>();

export function setAccountName(next: string | null) {
  if (next === name) return;
  name = next;
  for (const l of listeners) l();
}

// The navbar and the Account page both need the session on first load; share one request.
let inflight: Promise<SessionInfo> | null = null;

export function fetchSession(): Promise<SessionInfo> {
  if (!inflight) {
    inflight = api.session().finally(() => {
      inflight = null;
    });
  }
  return inflight;
}

export function useAccountName() {
  const value = useSyncExternalStore(
    (l) => {
      listeners.add(l);
      return () => listeners.delete(l);
    },
    () => name,
  );

  useEffect(() => {
    if (!ACCOUNTS_ENABLED || name !== undefined) return;
    fetchSession()
      .then((s) => setAccountName(s.authenticated && s.account ? s.account.username : null))
      .catch(() => {
        if (name === undefined) setAccountName(null);
      });
  }, []);

  return value;
}
