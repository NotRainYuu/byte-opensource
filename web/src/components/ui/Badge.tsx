import type { ReactNode } from "react";

export type BadgeTone = "neutral" | "brand" | "success" | "warning" | "danger";

const TONES: Record<BadgeTone, string> = {
  neutral: "border-white/10 bg-white/[0.05] text-white/70",
  brand: "border-white/20 bg-white/10 text-white",
  success: "border-zinc-700 bg-zinc-800/60 text-zinc-200",
  warning: "border-zinc-700 bg-zinc-800/60 text-zinc-300",
  danger: "border-zinc-700 bg-zinc-900/80 text-zinc-400",
};

const DOTS: Record<BadgeTone, string> = {
  neutral: "bg-white/50",
  brand: "bg-white",
  success: "bg-zinc-200",
  warning: "bg-zinc-300",
  danger: "bg-zinc-400",
};

type BadgeProps = { tone?: BadgeTone; children: ReactNode; dot?: boolean; pulse?: boolean; className?: string };

export function Badge({ tone = "neutral", children, dot = false, pulse = false, className = "" }: BadgeProps) {
  return (
    <span
      className={`inline-flex items-center gap-1.5 rounded-full border px-2.5 py-0.5 text-xs font-medium whitespace-nowrap ${TONES[tone]} ${className}`}
    >
      {dot && (
        <span className="relative flex size-1.5">
          {pulse && <span className={`absolute inset-0 animate-ping rounded-full opacity-60 ${DOTS[tone]}`} />}
          <span className={`relative size-1.5 rounded-full ${DOTS[tone]}`} />
        </span>
      )}
      {children}
    </span>
  );
}
