import { RefreshCw } from "lucide-react";
import { useState, type ComponentType, type ReactNode } from "react";
import { ApiError, type License, type LicenseStatus } from "@/lib/api";
import { Alert } from "../ui/Alert";
import type { BadgeTone } from "../ui/Badge";
import { Button } from "../ui/Button";

export function Panel({
  title,
  description,
  actions,
  children,
  className = "",
}: {
  title?: ReactNode;
  description?: ReactNode;
  actions?: ReactNode;
  children: ReactNode;
  className?: string;
}) {
  return (
    <section className={`surface rounded-3xl p-5 sm:p-7 ${className}`}>
      {(title || actions) && (
        <header className="mb-6 flex flex-col gap-3 sm:flex-row sm:items-start sm:justify-between">
          <div>
            {title && <h2 className="text-lg font-semibold text-white">{title}</h2>}
            {description && <p className="mt-1 text-sm text-white/50">{description}</p>}
          </div>
          {actions && <div className="flex shrink-0 flex-wrap gap-2">{actions}</div>}
        </header>
      )}
      {children}
    </section>
  );
}

export function EmptyState({
  icon: Icon,
  title,
  description,
  action,
}: {
  icon: ComponentType<{ className?: string }>;
  title: string;
  description?: ReactNode;
  action?: ReactNode;
}) {
  return (
    <div className="flex flex-col items-center rounded-2xl border border-dashed border-white/10 px-6 py-12 text-center">
      <span className="grid size-12 place-items-center rounded-2xl border border-white/10 bg-white/[0.04] text-white/50">
        <Icon className="size-5" />
      </span>
      <p className="mt-4 font-medium text-white/85">{title}</p>
      {description && <p className="mt-1.5 max-w-sm text-sm text-white/45">{description}</p>}
      {action && <div className="mt-6">{action}</div>}
    </div>
  );
}

export function LoadError({ error, onRetry }: { error: unknown; onRetry: () => void }) {
  const message = error instanceof ApiError ? error.message : "Something went wrong loading this.";
  return (
    <Alert
      tone="danger"
      title="Couldn't load this"
      action={
        <Button variant="subtle" size="sm" icon={RefreshCw} onClick={onRetry}>
          Try again
        </Button>
      }
    >
      {message}
    </Alert>
  );
}

export function SkeletonRows({ rows = 3, className = "h-16" }: { rows?: number; className?: string }) {
  return (
    <div className="space-y-3" aria-busy="true" aria-label="Loading">
      {Array.from({ length: rows }, (_, i) => (
        <div key={i} className={`skeleton rounded-2xl ${className}`} />
      ))}
    </div>
  );
}

export const STATUS_META: Record<LicenseStatus, { label: string; tone: BadgeTone; description: string }> = {
  active: { label: "Active", tone: "success", description: "This key is accepted by the license server." },
  expired: { label: "Expired", tone: "danger", description: "The license server no longer accepts this key." },
  disabled: { label: "Disabled", tone: "danger", description: "Staff have disabled this key. Open a ticket if you think that's a mistake." },
};

export const sourceLabel = (license: Pick<License, "source">) => (license.source === "workink" || license.source === "lootlabs" ? "Free 24h" : "Paid");

export const EXPIRING_SOON_MS = 48 * 3600 * 1000;

export function Avatar({ src, name, className = "" }: { src: string | null | undefined; name: string | null | undefined; className?: string }) {
  const [failed, setFailed] = useState(false);
  if (!src || failed) {
    return (
      <span className={`grid place-items-center bg-brand-500/15 font-semibold text-brand-200 ${className}`} aria-hidden>
        {(name || "?").slice(0, 1).toUpperCase()}
      </span>
    );
  }
  return <img src={src} alt="" referrerPolicy="no-referrer" onError={() => setFailed(true)} className={className} />;
}
