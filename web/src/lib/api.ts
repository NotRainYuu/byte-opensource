import { API_BASE } from "@/config/site";

// Accounts made in the Byte app may have no Discord linked: every field is null then.
export type DiscordIdentity = { id: string | null; username: string | null; avatar_url: string | null };

export type AccountSummary = {
  username: string;
  created_at: string;
  discord: DiscordIdentity;
};

export type Features = {
  discord: boolean;

  workink_url: string | null;

  lootlabs?: boolean;
};

export type LicenseStatus = "active" | "expired" | "disabled";

export type LicenseBrief = {
  key: string;
  tier: string;
  source: string;
  status: LicenseStatus;
  expires_at: string | null;
};

export type Registration = {
  discord: DiscordIdentity;
  license: LicenseBrief | null;
  expires_at: string;
};

export type SessionInfo = {
  authenticated: boolean;
  account: AccountSummary | null;
  registration: Registration | null;
  features: Features;
};

export type License = {
  ref: string;
  key: string;

  full_key: string | null;
  current: boolean;
  tier: string;
  source: string;
  status: LicenseStatus;
  expires_at: string | null;
  lifetime: boolean;

  duration_days: number | null;

  starts_on_activation: boolean;
  created_at: string;
  bound: boolean;
  bound_at: string | null;
  live_sessions: number;
  last_launch: string | null;
};

export type FreeKeyState = {

  available: boolean;
  eligible: boolean;
  reason: "active_key" | "key_disabled" | null;
};

export type AccountData = {
  account: AccountSummary & { password_changed_at: string; last_login_at: string | null };
  licenses: License[];
  free_key: FreeKeyState;

  is_admin?: boolean;
  is_reseller?: boolean;
  server_time: string;
  features: Features;
};

export type WebSession = {
  id: string;
  current: boolean;
  client: "web" | "app";
  device: string;
  country: string | null;
  created_at: string;
  last_seen_at: string;
  expires_at: string;
};

export type ActivityEvent = { id: string; ts: string; event: string; via: string | null; key: string | null };

export type ServiceStatus = {
  status: "up" | "down";
  message: string;
  updated_at: string | null;
};

export type AdminOverview = {
  licenses: number;
  active_licenses: number;
  blacklisted: number;
  workink_keys: number;
  lootlabs_keys?: number;
  accounts: number;
  live_sessions: number;
  live_app_sessions: number;
  service: ServiceStatus;
  server_time: string;
  me: { discord_id: string; discord_username: string | null; can_release: boolean };
};

export type AdminAccountLicense = {
  key: string;
  tier: string;
  source: string;
  disabled: boolean;
  blacklisted: boolean;
  expires_at: string | null;
  duration_days: number | null;
  hwid: string | null;
  status: string;
  tier_label: string;
};

export type AdminAccount = {
  id: string;
  username: string;
  discord_id: string | null;
  discord_username: string | null;
  discord_avatar: string | null;
  disabled: boolean;
  created_at: string;
  last_login_at: string | null;
  password_changed_at: string;
  hwid: string | null;
  web_sessions: number;
  app_sessions: number;
  last_ip: string | null;
  last_seen_at: string | null;
  license: AdminAccountLicense | null;
};

export type AdminAccountDetail = {
  account: AdminAccount;
  keys: { key: string; tier: string; source: string; current: boolean; status: string; expires_at: string | null; created_at: string }[];
  sessions: { id: string; client: string; created_at: string; last_seen_at: string; expires_at: string; ip: string | null; country: string | null; user_agent: string | null }[];
};

export type AdminAccountFilter = "" | "active" | "no_license" | "no_discord" | "online" | "disabled";
export type AdminAccountAction = "disable" | "enable" | "sign_out" | "unlink_discord" | "reset_hwid";

export type ReleaseFieldKind = "semver" | "status" | "text" | "url" | "sha256" | "roblox";
export type AdminRelease = {
  fields: Record<string, string>;
  updated_at: string | null;
  updated_by: string | null;
  can_edit: boolean;
  schema: Record<string, ReleaseFieldKind>;
};

export type AdminLicense = {
  key: string;
  masked_key: string;
  hwid: string | null;
  tier: string;
  source: string;
  disabled: boolean;
  blacklisted: boolean;
  status: string;
  tier_label: string;
  expires_at: string | null;
  duration_days: number | null;
  notes: string | null;
  created_at: string;
  bound_at: string | null;
  discord_id: string | null;
  discord_username: string | null;
  account_id: string | null;
  account_username: string | null;
  last_seen: string | null;
  last_ip: string | null;
};

export type AdminSession = {
  token: string;
  license: string;
  key: string;
  hwid: string;
  issued_at: string;
  expires_at: string;
  last_heartbeat: string;
};

export type AdminAuditRow = {
  ts: string;
  actor_discord: string;
  actor_name: string | null;
  action: string;
  target: string | null;
  detail: unknown;
};

export type AdminResetPasswordResponse = {
  ok: true;
  username: string;
  signed_out: number;
  delivery: "discord_dm" | "none";
  dm_error: string | null;
  manual_link: string;
  expires_at: string;
};

export type ResellerFilter =
  | "all"
  | "fresh"
  | "given"
  | "unredeemed"
  | "redeemed"
  | "active"
  | "expired"
  | "blacklisted"
  | "disabled";

export type StockState = "fresh" | "given" | "redeemed";

export type ResellerOverview = {
  reseller: {
    discord_id: string;
    username: string | null;
    since: string;
    can_reset_hwid: boolean;
    can_reclaim: boolean;
    hwid_resets_per_day: number;
    hwid_resets_left: number;
  };
  stats: {
    total: number;
    fresh: number;
    given: number;
    redeemed: number;
    active: number;
    expired: number;
    blacklisted: number;
    disabled: number;
    customers: number;
    given_7d: number;
    redeemed_7d: number;
  };
  stock: { tier: string; duration_days: number | null; duration_label: string; count: number }[];
  server_time: string;
};

export type ResellerLicense = {
  key: string;
  tier: string;
  state: StockState;
  status: LicenseStatus;
  tier_label: string;
  duration_days: number | null;
  expires_at: string | null;
  lifetime: boolean;
  starts_on_activation: boolean;
  blacklisted: boolean;
  blacklist_reason: string | null;
  disabled: boolean;
  hwid_bound: boolean;
  on_account: boolean;
  customer: { id: string; username: string | null } | null;
  given_at: string | null;
  redeemed_at: string | null;
  created_at: string;
  note: string | null;
  live_sessions: number;
  last_launch: string | null;
};

export type ResellerCustomer = {
  id: string;
  username: string | null;
  keys: number;
  redeemed: number;
  active: number;
  last_given: string | null;
};

export type ResellerEvent = {
  id: string;
  ts: string;
  actor_id: string | null;
  action: string;
  license_key: string | null;
  target_id: string | null;
  detail: Record<string, unknown> | null;
};

export type ResellerGiveInput = {
  discord_id: string;
  count: number;

  tier?: string;

  duration_days?: number | "lifetime";
  note?: string;
  dm?: boolean;
};

export type ResellerGiveResult = {
  ok: true;
  keys: string[];
  requested: number;
  customer: { id: string; username: string | null };
  dm: "sent" | "failed" | "off";
};

export type ResellerKeyAction = "note" | "reset_hwid" | "reclaim" | "resend";

export class ApiError extends Error {
  readonly status: number;
  readonly code: string;
  readonly retryAfter?: number;

  readonly details?: Record<string, unknown>;

  constructor(status: number, code: string, message: string, retryAfter?: number, details?: Record<string, unknown>) {
    super(message);
    this.name = "ApiError";
    this.status = status;
    this.code = code;
    this.retryAfter = retryAfter;
    this.details = details;
  }

  get isUnavailable() {
    return this.code === "network" || this.code === "unavailable" || this.status >= 500;
  }
}

type Method = "GET" | "POST" | "DELETE" | "PATCH";

// Long enough for a cold start, short enough that a stuck request ends in a retry screen.
const REQUEST_TIMEOUT_MS = 25_000;

async function request<T>(path: string, method: Method = "GET", body?: unknown): Promise<T> {
  if (!API_BASE) throw new ApiError(0, "disabled", "Accounts aren't available yet.");

  const headers: Record<string, string> = { Accept: "application/json" };
  if (method !== "GET") headers["X-Byte-Web"] = "1";
  if (body !== undefined) headers["Content-Type"] = "application/json";

  let res: Response;
  const controller = new AbortController();
  const timer = window.setTimeout(() => controller.abort(), REQUEST_TIMEOUT_MS);
  try {
    res = await fetch(`${API_BASE}${path}`, {
      method,
      headers,
      credentials: "include",
      body: body === undefined ? undefined : JSON.stringify(body),
      signal: controller.signal,
    });
  } catch {
    throw controller.signal.aborted
      ? new ApiError(0, "network", "Byte's account service is taking too long to answer. Try again in a moment.")
      : new ApiError(0, "network", "Couldn't reach Byte's account service. Check your connection and try again.");
  } finally {
    window.clearTimeout(timer);
  }

  if (!(res.headers.get("content-type") ?? "").includes("application/json")) {
    throw new ApiError(res.status, "unavailable", "Byte's account service isn't responding right now.");
  }

  const data = (await res.json().catch(() => null)) as (T & { error?: string; message?: string }) | null;
  if (!res.ok || data === null) {
    const retry = Number(res.headers.get("retry-after"));
    throw new ApiError(
      res.status,
      data?.error ?? "error",
      data?.message ?? "Something went wrong. Try again.",
      Number.isFinite(retry) && retry > 0 ? retry : undefined,
      data ?? undefined,
    );
  }
  return data;
}

async function requestBlob(path: string): Promise<Blob> {
  if (!API_BASE) throw new ApiError(0, "disabled", "Accounts aren't available yet.");
  let res: Response;
  try {
    res = await fetch(`${API_BASE}${path}`, { credentials: "include" });
  } catch {
    throw new ApiError(0, "network", "Couldn't reach Byte's account service. Check your connection and try again.");
  }
  if (!res.ok) {
    const data = (await res.json().catch(() => null)) as { error?: string; message?: string } | null;
    throw new ApiError(res.status, data?.error ?? "error", data?.message ?? "Something went wrong. Try again.");
  }
  return res.blob();
}


export type KeyClaim = {
  ok: true;
  product?: "executor" | "external";
  license: { key: string; tier: "free"; source: "lootlabs" | "workink"; expires_at: string };
  download: { url: string; filename?: string; size?: number; sha256?: string; version?: string } | null;
};
export type LootlabsClaim = KeyClaim;

export const api = {
  session: () => request<SessionInfo>("/v1/web/session"),
  login: (username: string, password: string) => request<SessionInfo>("/v1/web/login", "POST", { username, password }),
  logout: () => request<{ ok: true }>("/v1/web/logout", "POST"),

  registerLicense: (licenseKey: string) =>
    request<{ registration: Registration }>("/v1/web/register/license", "POST", { license_key: licenseKey }),
  registerComplete: (username: string, password: string) =>
    request<SessionInfo>("/v1/web/register/complete", "POST", { username, password }),
  registerCancel: () => request<{ ok: true }>("/v1/web/register/cancel", "POST"),

  account: () => request<AccountData>("/v1/web/account"),
  redeemKey: (licenseKey: string) =>
    request<{ ok: true; license: LicenseBrief }>("/v1/web/license/redeem", "POST", { license_key: licenseKey }),
  redeemFreeKey: (token: string) =>
    request<{ ok: true; reused: boolean; license: LicenseBrief }>("/v1/web/workink/redeem", "POST", { token }),
  changePassword: (currentPassword: string, newPassword: string) =>
    request<{ ok: true; signed_out: number }>("/v1/web/password", "POST", {
      current_password: currentPassword,
      new_password: newPassword,
    }),
  resetPassword: (token: string, newPassword: string) =>
    request<{ ok: true; signed_out: number }>("/v1/web/password/reset", "POST", {
      token,
      new_password: newPassword,
    }),

  sessions: () => request<{ sessions: WebSession[] }>("/v1/web/sessions"),
  revokeSession: (id: string) =>
    request<{ ok: true; revoked: number; signed_out: boolean }>(`/v1/web/sessions/${encodeURIComponent(id)}`, "DELETE"),
  revokeOtherSessions: () => request<{ ok: true; revoked: number }>("/v1/web/sessions/revoke-others", "POST"),
  activity: () => request<{ events: ActivityEvent[] }>("/v1/web/activity"),

  lootlabsStart: (product: "executor" | "external" = "executor") =>
    request<{ ok: true; url: string }>("/v1/web/lootlabs/start", "POST", { product }),
  lootlabsClaim: (claim: string) => request<KeyClaim>("/v1/web/lootlabs/claim", "POST", { claim }),
  externalWorkinkClaim: (token: string) => request<KeyClaim>("/v1/web/external/workink/claim", "POST", { token }),

  discordUrl: (returnTo = "/account") => {
    const safeReturn = returnTo.startsWith("/") && !returnTo.startsWith("//") ? returnTo : "/account";
    return `${API_BASE}/v1/web/discord/start?return=${encodeURIComponent(safeReturn)}`;
  },

  adminOverview: () => request<AdminOverview>("/v1/web/admin/overview"),
  adminLicenses: (params: { q?: string; status?: string; source?: string; limit?: number; offset?: number } = {}) => {
    const qs = new URLSearchParams();
    for (const [k, v] of Object.entries(params)) if (v !== undefined && v !== "") qs.set(k, String(v));
    const path = `/v1/web/admin/licenses${qs.toString() ? `?${qs}` : ""}`;
    return request<{ rows: AdminLicense[]; total: number; limit: number; offset: number }>(path);
  },
  adminGenerateKeys: (count: number, tier: string, durationDays: number | null, notes?: string) =>
    request<{ ok: true; keys: string[] }>("/v1/web/admin/licenses", "POST", {
      count, tier, duration_days: durationDays, notes: notes ?? null,
    }),
  adminUpdateLicense: (key: string, body: Record<string, unknown>) =>
    request<{ ok: true }>(`/v1/web/admin/licenses/${encodeURIComponent(key)}`, "PATCH", body),
  adminDeleteLicense: (key: string) =>
    request<{ ok: true }>(`/v1/web/admin/licenses/${encodeURIComponent(key)}`, "DELETE"),
  adminResetPassword: (key: string) =>
    request<AdminResetPasswordResponse>(
      `/v1/web/admin/licenses/${encodeURIComponent(key)}/reset-password`,
      "POST",
    ),
  adminSessions: (limit = 100) =>
    request<{ rows: AdminSession[] }>(`/v1/web/admin/sessions?limit=${limit}`),
  adminService: () => request<ServiceStatus>("/v1/web/admin/service"),
  adminSetService: (status: "up" | "down", message: string) =>
    request<{ ok: true; status: "up" | "down"; message: string }>("/v1/web/admin/service", "POST", { status, message }),
  adminAudit: (limit = 50) =>
    request<{ rows: AdminAuditRow[] }>(`/v1/web/admin/audit?limit=${limit}`),
  adminAccounts: (params: { q?: string; filter?: AdminAccountFilter; limit?: number; offset?: number } = {}) => {
    const qs = new URLSearchParams();
    for (const [k, v] of Object.entries(params)) if (v !== undefined && v !== "") qs.set(k, String(v));
    return request<{ rows: AdminAccount[]; total: number; limit: number; offset: number }>(
      `/v1/web/admin/accounts${qs.toString() ? `?${qs}` : ""}`,
    );
  },
  adminAccount: (id: string) => request<AdminAccountDetail>(`/v1/web/admin/accounts/${encodeURIComponent(id)}`),
  adminUpdateAccount: (id: string, action: AdminAccountAction) =>
    request<{ ok: true }>(`/v1/web/admin/accounts/${encodeURIComponent(id)}`, "PATCH", { action }),
  adminAccountResetPassword: (id: string, dm = true) =>
    request<AdminResetPasswordResponse>(`/v1/web/admin/accounts/${encodeURIComponent(id)}/reset-password`, "POST", { dm }),
  adminRevokeSession: (tokenPrefix: string) =>
    request<{ ok: true; revoked: number }>(`/v1/web/admin/sessions/${encodeURIComponent(tokenPrefix)}`, "DELETE"),
  adminRelease: () => request<AdminRelease>("/v1/web/admin/release"),
  adminSetRelease: (fields: Record<string, string | null>) =>
    request<{ ok: true; fields: Record<string, string>; changed: number }>("/v1/web/admin/release", "POST", { fields }),
  resellerOverview: () => request<ResellerOverview>("/v1/web/reseller/overview"),
  resellerLicenses: (params: { filter?: ResellerFilter; q?: string; limit?: number; offset?: number } = {}) => {
    const qs = new URLSearchParams();
    for (const [k, v] of Object.entries(params)) if (v !== undefined && v !== "") qs.set(k, String(v));
    return request<{ rows: ResellerLicense[]; total: number; limit: number; offset: number; filter: ResellerFilter }>(
      `/v1/web/reseller/licenses${qs.toString() ? `?${qs}` : ""}`,
    );
  },
  resellerCustomers: () => request<{ customers: ResellerCustomer[] }>("/v1/web/reseller/customers"),
  resellerActivity: (limit = 50) => request<{ events: ResellerEvent[] }>(`/v1/web/reseller/activity?limit=${limit}`),
  resellerExport: (filter: ResellerFilter) => requestBlob(`/v1/web/reseller/export?filter=${encodeURIComponent(filter)}`),
  resellerGive: (input: ResellerGiveInput) => request<ResellerGiveResult>("/v1/web/reseller/give", "POST", input),
  resellerKeyAction: (key: string, action: ResellerKeyAction, note?: string) =>
    request<{ ok: true; resets_left?: number }>(`/v1/web/reseller/licenses/${encodeURIComponent(key)}`, "POST", {
      action,
      ...(note !== undefined ? { note } : {}),
    }),

  adminRunCleanup: () =>
    request<{ ok: true; summary: {
      free_keys_deleted: number;
      paid_keys_deleted: number;
      sessions_deleted: number;
      oauth_deleted: number;
      registrations_deleted: number;
      tickets_deleted: number;
      rate_limits_deleted: number;
      ran_at: string;
      ms: number;
    } }>("/v1/web/admin/cleanup/run", "POST"),
};

export const REDIRECT_ERRORS: Record<string, string> = {
  discord_unavailable: "Discord sign-in isn't available right now. Use your username and password instead.",
  rate_limited: "Too many attempts. Wait a few minutes and try again.",
  oauth_state: "That Discord link expired or was already used. Start again from this page.",
  discord_denied: "Discord access was cancelled, so nothing was changed.",
  discord_failed: "Discord didn't confirm your account. Try again in a moment.",
  account_disabled: "This account has been disabled. Open a ticket in the Discord.",
};

export const USERNAME_PATTERN = /^[A-Za-z0-9_]{3,20}$/;
export const KEY_PATTERN = /^[A-Z0-9-]{4,128}$/;
