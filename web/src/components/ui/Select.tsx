import { CheckCircle2, ChevronDown } from "lucide-react";
import { useEffect, useRef, useState } from "react";

export type Opt = { value: string; label: string };

export function Select({
  value, onChange, options, placeholder, className = "",
}: {
  value: string;
  onChange: (v: string) => void;
  options: Opt[];
  placeholder?: string;
  className?: string;
}) {
  const [open, setOpen] = useState(false);
  const [hover, setHover] = useState<number>(-1);
  const ref = useRef<HTMLDivElement | null>(null);
  const current = options.find((o) => o.value === value);

  useEffect(() => {
    if (!open) return;
    const onDown = (e: MouseEvent) => {
      if (!ref.current?.contains(e.target as Node)) setOpen(false);
    };
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") setOpen(false);
      if (e.key === "ArrowDown") { e.preventDefault(); setHover((i) => Math.min(options.length - 1, i + 1)); }
      if (e.key === "ArrowUp")   { e.preventDefault(); setHover((i) => Math.max(0, i - 1)); }
      if (e.key === "Enter" && hover >= 0) { e.preventDefault(); onChange(options[hover].value); setOpen(false); }
    };
    window.addEventListener("mousedown", onDown);
    window.addEventListener("keydown", onKey);
    return () => {
      window.removeEventListener("mousedown", onDown);
      window.removeEventListener("keydown", onKey);
    };
  }, [open, hover, options, onChange]);

  return (
    <div ref={ref} className={`relative ${className}`}>
      <button
        type="button"
        onClick={() => { setOpen((v) => !v); setHover(options.findIndex((o) => o.value === value)); }}
        className={`inline-flex min-w-[160px] items-center justify-between gap-2 rounded-md border bg-black/40 px-3 py-2 text-left text-sm text-white transition-colors ${open ? "border-white/30" : "border-white/10 hover:border-white/20"}`}
      >
        <span className={current ? "text-white" : "text-white/40"}>
          {current ? current.label : placeholder ?? "Select…"}
        </span>
        <ChevronDown className={`size-4 text-white/50 transition-transform ${open ? "rotate-180" : ""}`} />
      </button>
      {open ? (
        <div
          role="listbox"
          className="absolute left-0 top-[calc(100%+4px)] z-30 min-w-full overflow-hidden rounded-md border border-white/10 bg-neutral-950 shadow-2xl"
        >
          {options.map((o, i) => {
            const selected = o.value === value;
            const highlighted = i === hover;
            return (
              <button
                key={o.value || "__blank"}
                type="button"
                role="option"
                aria-selected={selected}
                onMouseEnter={() => setHover(i)}
                onClick={() => { onChange(o.value); setOpen(false); }}
                className={`flex w-full items-center justify-between gap-3 px-3 py-2 text-left text-sm transition-colors ${
                  highlighted ? "bg-white/10 text-white" : "text-white/80"
                } ${selected ? "font-medium text-white" : ""}`}
              >
                <span>{o.label}</span>
                {selected ? <CheckCircle2 className="size-3.5 text-emerald-300" /> : null}
              </button>
            );
          })}
        </div>
      ) : null}
    </div>
  );
}
