import { CircleAlert, CircleCheck, Info, TriangleAlert, X } from "lucide-react";
import type { ReactNode } from "react";

type Tone = "info" | "success" | "warning" | "danger";

const STYLES: Record<Tone, { box: string; icon: string; Icon: typeof Info }> = {
  info: { box: "border-brand-400/25 bg-brand-500/[0.08]", icon: "text-brand-300", Icon: Info },
  success: { box: "border-emerald-400/25 bg-emerald-400/[0.07]", icon: "text-emerald-300", Icon: CircleCheck },
  warning: { box: "border-amber-400/25 bg-amber-400/[0.07]", icon: "text-amber-300", Icon: TriangleAlert },
  danger: { box: "border-rose-400/25 bg-rose-500/[0.08]", icon: "text-rose-300", Icon: CircleAlert },
};

type AlertProps = {
  tone?: Tone;
  title?: ReactNode;
  children?: ReactNode;
  action?: ReactNode;
  onDismiss?: () => void;
  className?: string;
};

export function Alert({ tone = "info", title, children, action, onDismiss, className = "" }: AlertProps) {
  const { box, icon, Icon } = STYLES[tone];

  return (
    <div
      role={tone === "danger" || tone === "warning" ? "alert" : "status"}
      className={`flex gap-3 rounded-2xl border p-4 text-sm ${box} ${className}`}
    >
      <Icon className={`mt-0.5 size-4.5 shrink-0 ${icon}`} aria-hidden />
      <div className="min-w-0 flex-1">
        {title && <p className="font-medium text-white">{title}</p>}
        {children && <div className={`text-white/65 ${title ? "mt-1" : ""}`}>{children}</div>}
        {action && <div className="mt-3 flex flex-wrap gap-2">{action}</div>}
      </div>
      {onDismiss && (
        <button
          type="button"
          onClick={onDismiss}
          aria-label="Dismiss"
          className="-m-1 grid size-7 shrink-0 place-items-center rounded-lg text-white/40 transition-colors hover:bg-white/10 hover:text-white"
        >
          <X className="size-4" />
        </button>
      )}
    </div>
  );
}
