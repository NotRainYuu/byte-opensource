import { useEffect, useState } from "react";
import { VERSION_MANIFEST_URL } from "@/config/site";
import { CHANGELOG } from "@/content/changelog";

export type ServiceStatus = "up" | "down" | null;

export type Release = {
  version: string;

  roblox: string | null;

  robloxFull: string | null;
  notes: string | null;
  status: ServiceStatus;
  external: { version: string | null; status: ServiceStatus; notes: string | null } | null;

  source: "manifest" | "changelog";
};

const fallback: Release | null = CHANGELOG[0]
  ? {
      version: CHANGELOG[0].version,
      roblox: CHANGELOG[0].roblox ?? null,
      robloxFull: CHANGELOG[0].roblox ?? null,
      notes: CHANGELOG[0].title,
      status: null,
      external: null,
      source: "changelog",
    }
  : null;

let pending: Promise<Release | null> | null = null;

const str = (v: unknown, max: number) => (typeof v === "string" && v.trim() ? v.trim().slice(0, max) : null);

const changelog = (v: unknown) => {
  const s = str(v, 500);
  return s && s.toLowerCase() !== "none" ? s : null;
};
const status = (v: unknown): ServiceStatus => (v === "up" || v === "down" ? v : null);
const shortRoblox = (v: string | null) => (v && /^version-[0-9a-f]{16}$/.test(v) ? v.slice(0, 16) : v);

function parseManifest(data: unknown): Release | null {
  if (!data || typeof data !== "object") return null;
  const m = data as Record<string, unknown>;
  if (typeof m.executor_version !== "string" || !/^[\w.-]{1,32}$/.test(m.executor_version)) return null;
  const roblox = str(m.roblox_version, 64);
  return {
    version: m.executor_version,
    roblox: shortRoblox(roblox),
    robloxFull: roblox,
    notes: changelog(m.executor_changelogs),
    status: status(m.executor_status),
    external:
      m.external_version || m.external_status
        ? { version: str(m.external_version, 32), status: status(m.external_status), notes: changelog(m.external_changelogs) }
        : null,
    source: "manifest",
  };
}

function loadRelease() {
  pending ??= fetch(VERSION_MANIFEST_URL, { cache: "no-cache" })
    .then((res) => (res.ok ? res.json() : null))
    .then(parseManifest)
    .catch(() => null)
    .then((live) => live ?? fallback);
  return pending;
}

export function useLatestRelease() {
  const [release, setRelease] = useState<Release | null>(null);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    let alive = true;
    loadRelease().then((r) => {
      if (!alive) return;
      setRelease(r);
      setLoading(false);
    });
    return () => {
      alive = false;
    };
  }, []);

  return { release, loading };
}
