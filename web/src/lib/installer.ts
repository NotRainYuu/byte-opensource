import { API_BASE } from "@/config/site";

export type TicketRequest = {
  purpose?: "installer";
  workinkToken?: string | null;
};

export type TicketResponse = {
  url: string;
  expires_at: string;
  purpose: "installer";
  filename: string | null;
  size: number | null;
  sha256: string | null;
  version: string | null;
};

export type TicketError =
  | { kind: "network" }
  | { kind: "unavailable" }
  | { kind: "misconfigured" }
  | { kind: "rate_limited"; retryAfterSeconds: number }
  | { kind: "workink_required" }
  | { kind: "workink_invalid" }
  | { kind: "unknown"; status: number; detail?: string };

function ticketUrl() {
  const base = (API_BASE ?? "/api").replace(/\/+$/, "");
  return `${base}/v1/download/ticket`;
}

export function isSafeTicketUrl(url: string): boolean {
  if (url.startsWith("/v1/download/fetch?t=")) return true;
  try {
    const parsed = new URL(url);
    return (
      (parsed.protocol === "https:" || parsed.protocol === "http:") &&
      parsed.pathname.startsWith("/v1/download/fetch") &&
      parsed.searchParams.has("t")
    );
  } catch {
    return false;
  }
}

function narrow(json: unknown): TicketResponse | null {
  if (!json || typeof json !== "object") return null;
  const r = json as Record<string, unknown>;
  if (typeof r.url !== "string" || !isSafeTicketUrl(r.url)) return null;
  return {
    url: r.url,
    expires_at: typeof r.expires_at === "string" ? r.expires_at : "",
    purpose: "installer",
    filename: typeof r.filename === "string" ? r.filename : null,
    size: typeof r.size === "number" ? r.size : null,
    sha256: typeof r.sha256 === "string" && /^[a-f0-9]{64}$/.test(r.sha256) ? r.sha256 : null,
    version: typeof r.version === "string" ? r.version : null,
  };
}

export async function mintInstallerTicket(req: TicketRequest = {}): Promise<TicketResponse | TicketError> {
  let res: Response;
  try {
    res = await fetch(ticketUrl(), {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        purpose: req.purpose ?? "installer",
        workink_token: req.workinkToken ?? undefined,
      }),
    });
  } catch {
    return { kind: "network" };
  }

  if (res.status === 502) return { kind: "unavailable" };
  if (res.status === 429) {
    const n = Number(res.headers.get("retry-after") ?? "60");
    return { kind: "rate_limited", retryAfterSeconds: Number.isFinite(n) && n > 0 ? n : 60 };
  }
  if (res.status === 500) return { kind: "misconfigured" };
  if (res.status === 403) return { kind: "workink_required" };
  if (res.status === 400) return { kind: "workink_invalid" };

  if (res.ok) {
    try {
      const data = narrow(await res.json());
      if (data) return data;
    } catch {

    }
  }

  let detail: string | undefined;
  try {
    const text = await res.text();
    if (text) detail = text.slice(0, 200);
  } catch {

  }
  return { kind: "unknown", status: res.status, detail };
}

export function formatBytes(n: number | null): string | null {
  if (n == null || !Number.isFinite(n) || n <= 0) return null;
  const units = ["B", "KB", "MB", "GB"];
  let v = n;
  let i = 0;
  while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
  return `${v.toFixed(v >= 10 || i === 0 ? 0 : 1)} ${units[i]}`;
}

export function shortHash(hex: string | null): string | null {
  if (!hex || hex.length !== 64) return null;
  return `${hex.slice(0, 8)}…${hex.slice(-6)}`;
}
