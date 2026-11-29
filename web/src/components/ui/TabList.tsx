import { motion } from "motion/react";
import { useId, useRef, type ComponentType, type KeyboardEvent, type ReactNode } from "react";

export type TabItem = {
  id: string;
  label: ReactNode;
  icon?: ComponentType<{ className?: string }>;

  meta?: ReactNode;
};

type TabListProps = {
  items: TabItem[];
  value: string;
  onChange: (id: string) => void;

  label: string;
  orientation?: "horizontal" | "vertical";

  idBase?: string;
  className?: string;
  size?: "sm" | "md";
};

export function TabList({
  items,
  value,
  onChange,
  label,
  orientation = "horizontal",
  idBase,
  className = "",
  size = "md",
}: TabListProps) {
  const pillId = useId();
  const refs = useRef<Record<string, HTMLButtonElement | null>>({});
  const vertical = orientation === "vertical";

  const onKeyDown = (event: KeyboardEvent) => {

    const index = Math.max(0, items.findIndex((item) => item.id === value));
    let next: number | null = null;
    if (event.key === "ArrowLeft" || event.key === "ArrowUp") next = (index - 1 + items.length) % items.length;
    if (event.key === "ArrowRight" || event.key === "ArrowDown") next = (index + 1) % items.length;
    if (event.key === "Home") next = 0;
    if (event.key === "End") next = items.length - 1;
    if (next === null) return;
    event.preventDefault();
    const id = items[next].id;
    onChange(id);
    refs.current[id]?.focus();
  };

  return (
    <div
      role="tablist"
      aria-label={label}
      aria-orientation={orientation}
      onKeyDown={onKeyDown}
      className={`${vertical ? "flex flex-col gap-1" : "flex gap-1"} ${className}`}
    >
      {items.map(({ id, label: itemLabel, icon: Icon, meta }) => {
        const selected = id === value;
        return (
          <button
            key={id}
            ref={(el) => {
              refs.current[id] = el;
            }}
            type="button"
            role="tab"
            id={idBase ? `${idBase}-tab-${id}` : undefined}
            aria-selected={selected}
            aria-controls={idBase ? `${idBase}-panel-${id}` : undefined}
            tabIndex={selected || (!items.some((item) => item.id === value) && id === items[0]?.id) ? 0 : -1}
            onClick={() => onChange(id)}
            className={`relative flex shrink-0 items-center gap-2.5 rounded-xl text-left font-medium transition-colors ${
              size === "sm" ? "px-3 py-1.5 text-[0.8rem]" : "px-4 py-2.5 text-sm"
            } ${vertical ? "w-full" : ""} ${selected ? "text-white" : "text-white/50 hover:text-white/85"}`}
          >
            {selected && (
              <motion.span
                layoutId={pillId}
                className="absolute inset-0 rounded-xl border border-white/10 bg-white/[0.07] shadow-[inset_0_1px_0_rgb(255_255_255/0.06)]"
                transition={{ type: "spring", stiffness: 500, damping: 40 }}
              />
            )}
            {Icon && <Icon className={`relative size-4 shrink-0 ${selected ? "text-brand-300" : ""}`} />}
            <span className="relative flex-1 truncate">{itemLabel}</span>
            {meta !== undefined && (
              <span className={`relative font-mono text-[0.7rem] ${selected ? "text-brand-200" : "text-white/35"}`}>{meta}</span>
            )}
          </button>
        );
      })}
    </div>
  );
}
