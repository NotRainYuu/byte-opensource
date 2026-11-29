import { Check, Copy, Search, X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useEffect, useRef, useState, type ReactNode } from "react";
import { createPortal } from "react-dom";
import { Badge, type BadgeTone } from "@/components/ui/Badge";
import { Button } from "@/components/ui/Button";

export async function copyText(text: string) {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch {
    return false;
  }
}

// Focus, Escape and scroll lock shared by Modal and Drawer.
function useOverlay(open: boolean, onClose: () => void, ref: React.RefObject<HTMLDivElement | null>) {
  useEffect(() => {
    if (!open) return;
    const opener = document.activeElement as HTMLElement | null;
    const previousOverflow = document.documentElement.style.overflow;
    document.documentElement.style.overflow = "hidden";
    requestAnimationFrame(() => ref.current?.querySelector<HTMLElement>("[data-autofocus], input, button:not([disabled])")?.focus());
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") onClose();
    };
    window.addEventListener("keydown", onKey);
    return () => {
      window.removeEventListener("keydown", onKey);
      document.documentElement.style.overflow = previousOverflow;
      opener?.focus?.();
    };
  }, [open, onClose, ref]);
}

function CloseButton({ onClick }: { onClick: () => void }) {
  return (
    <button
      type="button"
      onClick={onClick}
      aria-label="Close"
      className="grid size-9 shrink-0 place-items-center rounded-full border border-white/10 bg-white/5 text-white/70 transition-colors hover:bg-white/15 hover:text-white"
    >
      <X className="size-4" />
    </button>
  );
}

export function Modal({
  open,
  onClose,
  title,
  subtitle,
  children,
  wide = false,
}: {
  open: boolean;
  onClose: () => void;
  title: ReactNode;
  subtitle?: ReactNode;
  children: ReactNode;
  wide?: boolean;
}) {
  const ref = useRef<HTMLDivElement>(null);
  useOverlay(open, onClose, ref);
  return createPortal(
    <AnimatePresence>
      {open && (
        <motion.div
          className="fixed inset-0 z-[90] flex items-center justify-center bg-black/60 p-4 backdrop-blur-xl"
          initial={{ opacity: 0 }}
          animate={{ opacity: 1 }}
          exit={{ opacity: 0 }}
          transition={{ duration: 0.2 }}
          onClick={onClose}
        >
          <motion.div
            ref={ref}
            role="dialog"
            aria-modal="true"
            className={`surface relative max-h-[90svh] w-full overflow-y-auto rounded-3xl border border-white/10 bg-zinc-950/90 p-6 shadow-2xl shadow-black/80 backdrop-blur-2xl sm:p-7 ${wide ? "max-w-2xl" : "max-w-lg"}`}
            initial={{ opacity: 0, scale: 0.95, y: 12 }}
            animate={{ opacity: 1, scale: 1, y: 0 }}
            exit={{ opacity: 0, scale: 0.96, y: 8 }}
            transition={{ type: "spring", damping: 26, stiffness: 340, mass: 0.7 }}
            onClick={(e) => e.stopPropagation()}
          >
            <div className="mb-5 flex items-start justify-between gap-4">
              <div className="min-w-0">
                <h2 className="text-lg font-semibold text-white">{title}</h2>
                {subtitle && <p className="mt-1 text-sm text-white/50">{subtitle}</p>}
              </div>
              <CloseButton onClick={onClose} />
            </div>
            {children}
          </motion.div>
        </motion.div>
      )}
    </AnimatePresence>,
    document.body,
  );
}

export function Drawer({
  open,
  onClose,
  title,
  subtitle,
  children,
}: {
  open: boolean;
  onClose: () => void;
  title: ReactNode;
  subtitle?: ReactNode;
  children: ReactNode;
}) {
  const ref = useRef<HTMLDivElement>(null);
  useOverlay(open, onClose, ref);
  return createPortal(
    <AnimatePresence>
      {open && (
        <motion.div
          className="fixed inset-0 z-[85] bg-black/50 backdrop-blur-sm"
          initial={{ opacity: 0 }}
          animate={{ opacity: 1 }}
          exit={{ opacity: 0 }}
          transition={{ duration: 0.2 }}
          onClick={onClose}
        >
          <motion.aside
            ref={ref}
            role="dialog"
            aria-modal="true"
            className="absolute inset-y-0 right-0 flex w-full max-w-xl flex-col border-l border-white/10 bg-zinc-950/95 shadow-2xl shadow-black/80 backdrop-blur-2xl"
            initial={{ x: "100%" }}
            animate={{ x: 0 }}
            exit={{ x: "100%" }}
            transition={{ type: "spring", damping: 32, stiffness: 320 }}
            onClick={(e) => e.stopPropagation()}
          >
            <div className="flex items-start justify-between gap-4 border-b border-white/[0.08] px-5 py-5 sm:px-7">
              <div className="min-w-0">
                <h2 className="truncate text-lg font-semibold text-white">{title}</h2>
                {subtitle && <div className="mt-1 text-sm text-white/50">{subtitle}</div>}
              </div>
              <CloseButton onClick={onClose} />
            </div>
            <div className="flex-1 overflow-y-auto px-5 py-6 sm:px-7">{children}</div>
          </motion.aside>
        </motion.div>
      )}
    </AnimatePresence>,
    document.body,
  );
}

export type ConfirmRequest = {
  title: string;
  body: ReactNode;
  confirmLabel: string;
  danger?: boolean;
  run: () => Promise<void> | void;
};

export function ConfirmDialog({ request, onClose }: { request: ConfirmRequest | null; onClose: () => void }) {
  const [busy, setBusy] = useState(false);
  return (
    <Modal open={request !== null} onClose={() => !busy && onClose()} title={request?.title ?? ""}>
      <div className="text-sm text-white/65">{request?.body}</div>
      <div className="mt-6 flex flex-wrap justify-end gap-2">
        <Button variant="subtle" size="sm" onClick={onClose} disabled={busy}>
          Cancel
        </Button>
        <Button
          size="sm"
          variant={request?.danger ? "danger" : "primary"}
          loading={busy}
          onClick={async () => {
            if (!request) return;
            setBusy(true);
            try {
              await request.run();
            } finally {
              setBusy(false);
              onClose();
            }
          }}
        >
          {request?.confirmLabel ?? "Confirm"}
        </Button>
      </div>
    </Modal>
  );
}

export function CopyButton({ text, label = "Copy" }: { text: string; label?: string }) {
  const [copied, setCopied] = useState(false);
  return (
    <button
      type="button"
      aria-label={label}
      title={label}
      onClick={async (e) => {
        e.stopPropagation();
        if (await copyText(text)) {
          setCopied(true);
          window.setTimeout(() => setCopied(false), 1500);
        }
      }}
      className="grid size-7 shrink-0 place-items-center rounded-lg text-white/45 transition-colors hover:bg-white/10 hover:text-white"
    >
      {copied ? <Check className="size-3.5 text-emerald-300" /> : <Copy className="size-3.5" />}
    </button>
  );
}

/** Read-only value with a full-width copy button; used for reset links and keys. */
export function CopyField({ value, mono = true }: { value: string; mono?: boolean }) {
  const [copied, setCopied] = useState(false);
  return (
    <div className="flex items-stretch gap-2">
      <input
        readOnly
        value={value}
        onFocus={(e) => e.currentTarget.select()}
        className={`h-11 min-w-0 flex-1 rounded-xl border border-white/10 bg-black/40 px-3 text-sm text-white outline-none focus:border-white/30 ${mono ? "font-mono text-xs" : ""}`}
      />
      <Button
        size="md"
        icon={copied ? Check : Copy}
        onClick={async () => {
          if (await copyText(value)) {
            setCopied(true);
            window.setTimeout(() => setCopied(false), 2000);
          }
        }}
      >
        {copied ? "Copied" : "Copy"}
      </Button>
    </div>
  );
}

export function InfoGrid({ items }: { items: [string, ReactNode, string?][] }) {
  return (
    <dl className="grid grid-cols-1 gap-x-6 gap-y-3 sm:grid-cols-2">
      {items.map(([label, value, copy]) => (
        <div key={label} className="min-w-0">
          <dt className="text-xs text-white/40">{label}</dt>
          <dd className="mt-0.5 flex min-w-0 items-center gap-1 text-sm text-white/85">
            <span className="min-w-0 truncate">{value}</span>
            {copy ? <CopyButton text={copy} label={`Copy ${label.toLowerCase()}`} /> : null}
          </dd>
        </div>
      ))}
    </dl>
  );
}

export function SectionTitle({ children, action }: { children: ReactNode; action?: ReactNode }) {
  return (
    <div className="mb-3 flex items-center justify-between gap-3">
      <h3 className="text-sm font-semibold text-white">{children}</h3>
      {action}
    </div>
  );
}

export function SearchBox({ value, onChange, placeholder }: { value: string; onChange: (v: string) => void; placeholder: string }) {
  return (
    <label className="relative block min-w-0 flex-1 lg:w-80 lg:flex-none">
      <Search className="pointer-events-none absolute top-1/2 left-3 size-4 -translate-y-1/2 text-white/35" />
      <span className="sr-only">{placeholder}</span>
      <input
        type="search"
        value={value}
        onChange={(e) => onChange(e.target.value)}
        placeholder={placeholder}
        className="h-9 w-full rounded-full border border-white/10 bg-black/40 pr-3 pl-9 text-sm text-white placeholder:text-white/30 outline-none focus:border-white/30"
      />
    </label>
  );
}

export function FilterChips<T extends string>({
  items,
  value,
  onChange,
}: {
  items: { id: T; label: string; count?: number }[];
  value: T;
  onChange: (id: T) => void;
}) {
  return (
    <div className="scrollbar-none -mx-1 flex gap-1 overflow-x-auto px-1">
      {items.map((f) => {
        const selected = f.id === value;
        return (
          <button
            key={f.id}
            type="button"
            onClick={() => onChange(f.id)}
            aria-pressed={selected}
            className={`inline-flex shrink-0 items-center gap-1.5 rounded-full border px-3 py-1.5 text-xs font-medium transition-colors ${
              selected ? "border-white/25 bg-white/10 text-white" : "border-white/10 text-white/55 hover:border-white/20 hover:text-white"
            }`}
          >
            {f.label}
            {f.count !== undefined && <span className="text-white/40">{f.count}</span>}
          </button>
        );
      })}
    </div>
  );
}

export function Pager({
  offset,
  pageSize,
  total,
  loading,
  onChange,
}: {
  offset: number;
  pageSize: number;
  total: number;
  loading: boolean;
  onChange: (offset: number) => void;
}) {
  const from = total === 0 ? 0 : offset + 1;
  const to = Math.min(offset + pageSize, total);
  return (
    <div className="mt-4 flex items-center justify-between gap-3 text-sm text-white/50">
      <span>{total === 0 ? "Nothing here" : `${from}-${to} of ${total}`}</span>
      <div className="flex gap-2">
        <Button variant="subtle" size="sm" disabled={offset === 0 || loading} onClick={() => onChange(Math.max(0, offset - pageSize))}>
          Previous
        </Button>
        <Button variant="subtle" size="sm" disabled={offset + pageSize >= total || loading} onClick={() => onChange(offset + pageSize)}>
          Next
        </Button>
      </div>
    </div>
  );
}

export function EmptyRow({ colSpan, children }: { colSpan: number; children: ReactNode }) {
  return (
    <tr>
      <td colSpan={colSpan} className="px-4 py-10 text-center text-sm text-white/40">
        {children}
      </td>
    </tr>
  );
}

const STATUS_TONES: Record<string, BadgeTone> = {
  active: "success",
  expired: "warning",
  disabled: "danger",
  blacklisted: "danger",
};

export function StatusBadge({ status, blacklisted }: { status: string; blacklisted?: boolean }) {
  const label = blacklisted ? "blacklisted" : status;
  return (
    <Badge tone={STATUS_TONES[label] ?? "neutral"} dot>
      {label.charAt(0).toUpperCase() + label.slice(1)}
    </Badge>
  );
}

export const tableWrap = "-mx-5 mt-5 overflow-x-auto sm:-mx-7";
export const tableCls = "w-full min-w-[760px] text-left text-sm";
export const thCls = "px-5 py-3 text-xs font-medium text-white/40 first:pl-5 sm:first:pl-7";
export const tdCls = "px-5 py-3.5 align-middle first:pl-5 sm:first:pl-7";
export const rowCls = "cursor-pointer border-t border-white/[0.06] transition-colors hover:bg-white/[0.03]";
