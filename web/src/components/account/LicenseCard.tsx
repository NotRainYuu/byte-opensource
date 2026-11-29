import { CalendarClock, Check, Copy, Cpu, Eye, EyeOff, Hourglass, Infinity as InfinityIcon, KeyRound, MonitorPlay } from "lucide-react";
import { useState } from "react";
import type { License } from "@/lib/api";
import { formatDate, formatDateTime, formatDuration, formatRelative, formatRemaining } from "@/lib/format";
import { Badge } from "../ui/Badge";
import { EXPIRING_SOON_MS, STATUS_META, sourceLabel } from "./shared";

type LicenseCardProps = {
  license: License;

  now: number;

  featured?: boolean;
};

export function LicenseCard({ license, now, featured = false }: LicenseCardProps) {
  const status = STATUS_META[license.status];
  const expiresAt = license.expires_at ? new Date(license.expires_at).getTime() : null;
  const remaining = expiresAt !== null ? expiresAt - now : null;
  const total = expiresAt !== null ? expiresAt - new Date(license.created_at).getTime() : null;
  const progress = remaining !== null && total ? Math.min(1, Math.max(0, remaining / total)) : null;
  const soon = license.status === "active" && remaining !== null && remaining < EXPIRING_SOON_MS;

  return (
    <article className={`rounded-2xl border border-white/[0.08] bg-white/[0.025] ${featured ? "p-6 sm:p-7" : "p-5"}`}>
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div className="min-w-0">
          <div className="flex flex-wrap items-center gap-2">
            <Badge tone={soon ? "warning" : status.tone} dot pulse={license.status === "active"}>
              {soon ? "Expiring soon" : status.label}
            </Badge>
            <Badge tone="neutral">{sourceLabel(license)}</Badge>
            <Badge tone="brand">{license.tier}</Badge>
            {license.current && <Badge tone="neutral">Current key</Badge>}
          </div>
          <KeyLine license={license} featured={featured} />
        </div>

        {license.live_sessions > 0 && (
          <span className="flex items-center gap-2 rounded-full border border-emerald-400/20 bg-emerald-400/10 px-3 py-1 text-xs text-emerald-200">
            <MonitorPlay className="size-3.5" />
            Running now
          </span>
        )}
      </div>

      <div className={featured ? "mt-7" : "mt-5"}>
        {license.lifetime ? (
          <p className="flex items-center gap-2 text-sm text-white/70">
            <InfinityIcon className="size-4 text-brand-300" />
            Lifetime key, never expires
          </p>
        ) : license.starts_on_activation && license.status === "active" ? (
          <p className="flex items-center gap-2 text-sm text-white/70">
            <Hourglass className="size-4 text-brand-300" />
            {formatDuration(license.duration_days)} key. The timer starts the first time you activate it in Byte.
          </p>
        ) : remaining !== null && remaining > 0 && license.status !== "disabled" ? (
          <>
            <div className="flex items-baseline justify-between gap-3">
              <p className={`font-semibold tracking-tight text-white ${featured ? "text-3xl" : "text-xl"}`}>
                {formatRemaining(remaining)}
                <span className="ml-2 text-sm font-normal text-white/45">left</span>
              </p>
              <p className="text-right text-xs text-white/45">Expires {formatDateTime(expiresAt!)}</p>
            </div>
            {progress !== null && (
              <div
                className="mt-3 h-1.5 overflow-hidden rounded-full bg-white/[0.07]"
                role="progressbar"
                aria-label="Time remaining"
                aria-valuemin={0}
                aria-valuemax={100}
                aria-valuenow={Math.round(progress * 100)}
              >
                <div
                  className={`h-full rounded-full transition-[width] duration-1000 ${
                    soon ? "bg-amber-300" : "bg-linear-to-r from-brand-500 to-brand-300"
                  }`}
                  style={{ width: `${Math.max(progress * 100, 2)}%` }}
                />
              </div>
            )}
          </>
        ) : expiresAt !== null ? (
          <p className="text-sm text-rose-200/80">
            {license.status === "disabled" ? "Disabled" : "Expired"} · {license.status === "disabled" ? "was due to expire" : "ended"}{" "}
            {formatDateTime(expiresAt)}
          </p>
        ) : (
          <p className="text-sm text-white/55">{status.description}</p>
        )}
      </div>

      <dl className={`grid grid-cols-2 gap-4 border-t border-white/[0.06] text-sm sm:grid-cols-3 ${featured ? "mt-7 pt-6" : "mt-5 pt-5"}`}>
        <Detail icon={CalendarClock} label="Issued" value={formatDate(license.created_at)} />
        <Detail
          icon={Cpu}
          label="Machine"
          value={license.bound ? `Bound${license.bound_at ? ` ${formatDate(license.bound_at)}` : ""}` : "Not bound yet"}
        />
        <Detail
          icon={MonitorPlay}
          label="Last launch"
          value={license.last_launch ? formatRelative(license.last_launch, now) : "Never"}
          title={license.last_launch ? formatDateTime(license.last_launch) : undefined}
        />
      </dl>
    </article>
  );
}

function Detail({ icon: Icon, label, value, title }: { icon: typeof Cpu; label: string; value: string; title?: string }) {
  return (
    <div className="min-w-0">
      <dt className="flex items-center gap-1.5 text-xs text-white/40">
        <Icon className="size-3.5" />
        {label}
      </dt>
      <dd className="mt-1 truncate text-white/80" title={title}>
        {value}
      </dd>
    </div>
  );
}

function KeyLine({ license, featured }: { license: License; featured: boolean }) {
  const [reveal, setReveal] = useState(false);
  const [copied, setCopied] = useState(false);
  const full = license.full_key;

  const copy = async () => {
    if (!full) return;
    try {
      await navigator.clipboard.writeText(full);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1600);
    } catch {

      setReveal(true);
    }
  };

  const iconBtn = "grid size-8 shrink-0 place-items-center rounded-lg text-white/40 transition-colors hover:bg-white/10 hover:text-white";
  return (
    <p className={`mt-3 flex items-center gap-2 font-mono tracking-wide text-white ${featured ? "text-lg sm:text-xl" : "text-[0.95rem]"}`}>
      <KeyRound className="size-4 shrink-0 text-white/35" />
      <span className={`truncate ${reveal ? "select-all" : ""}`}>{reveal && full ? full : license.key}</span>
      {full && (
        <>
          <button type="button" onClick={() => setReveal((r) => !r)} className={iconBtn} aria-label={reveal ? "Hide key" : "Show key"} aria-pressed={reveal}>
            {reveal ? <EyeOff className="size-4" /> : <Eye className="size-4" />}
          </button>
          <button type="button" onClick={copy} className={iconBtn} aria-label="Copy key">
            {copied ? <Check className="size-4 text-emerald-300" /> : <Copy className="size-4" />}
          </button>
        </>
      )}
    </p>
  );
}
