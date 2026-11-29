import type { ReactNode } from "react";
import logo from "@assets/logo.png";

type WindowFrameProps = {
  title?: string;
  children: ReactNode;
  className?: string;

  actions?: ReactNode;
  glow?: boolean;

  bare?: boolean;
};

export function WindowFrame({ title = "Byte", children, className = "", actions, glow = true, bare = false }: WindowFrameProps) {
  return (
    <div className={`relative ${className}`}>
      {glow && <div className="pointer-events-none absolute -inset-8 rounded-[3rem] bg-brand-600/25 blur-3xl" aria-hidden />}
      <div
        className={`relative overflow-hidden border border-white/10 bg-ink-800/90 shadow-[0_30px_80px_-20px_rgb(0_0_0/0.8),inset_0_1px_0_rgb(255_255_255/0.08)] backdrop-blur-xl ${
          bare ? "rounded-xl sm:rounded-2xl" : "rounded-2xl sm:rounded-3xl"
        }`}
      >
        {!bare && (
          <div className="flex h-10 items-center gap-2.5 border-b border-white/[0.06] bg-white/[0.02] px-4">
            <img src={logo} alt="" className="size-5 scale-[1.6] object-contain" />
            <span className="text-xs font-medium text-white/60">{title}</span>
            <div className="ml-auto flex items-center gap-3">
              {actions}
              <span className="flex gap-2" aria-hidden>
                <span className="h-0.5 w-2.5 self-center rounded-full bg-white/25" />
                <span className="size-2.5 rounded-[3px] border border-white/25" />
                <span className="relative size-2.5">
                  <span className="absolute inset-x-0 top-1/2 h-px rotate-45 bg-white/30" />
                  <span className="absolute inset-x-0 top-1/2 h-px -rotate-45 bg-white/30" />
                </span>
              </span>
            </div>
          </div>
        )}
        {children}
      </div>
    </div>
  );
}
