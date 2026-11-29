import { X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useEffect, useRef } from "react";
import { createPortal } from "react-dom";
import { closeGetByte, useGetByteOpen, type Product } from "@/lib/getByte";
import { ProviderPicker } from "./ProviderPicker";

export function GetByteModal() {
  const openProduct = useGetByteOpen();
  const open = openProduct !== null;
  
  const lastProduct = useRef<Product>("executor");
  if (openProduct) lastProduct.current = openProduct;
  const product = lastProduct.current;
  const dialogRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) return;
    const opener = document.activeElement as HTMLElement | null;
    const previousOverflow = document.documentElement.style.overflow;
    document.documentElement.style.overflow = "hidden";
    requestAnimationFrame(() => dialogRef.current?.querySelector<HTMLElement>("a, button:not([disabled])")?.focus());

    const onKey = (event: KeyboardEvent) => {
      if (event.key === "Escape") closeGetByte();
      else if (event.key === "Tab" && dialogRef.current) {
        const focusable = dialogRef.current.querySelectorAll<HTMLElement>("a, button:not([disabled])");
        const first = focusable[0];
        const last = focusable[focusable.length - 1];
        if (event.shiftKey && document.activeElement === first) {
          event.preventDefault();
          last.focus();
        } else if (!event.shiftKey && document.activeElement === last) {
          event.preventDefault();
          first.focus();
        }
      }
    };
    window.addEventListener("keydown", onKey);

    return () => {
      window.removeEventListener("keydown", onKey);
      document.documentElement.style.overflow = previousOverflow;
      opener?.focus?.();
    };
  }, [open]);

  return createPortal(
    <AnimatePresence>
      {open && (
        <motion.div
          className="fixed inset-0 z-[80] flex items-center justify-center bg-black/60 backdrop-blur-xl p-4"
          initial={{ opacity: 0 }}
          animate={{ opacity: 1 }}
          exit={{ opacity: 0 }}
          transition={{ duration: 0.3, ease: "easeOut" }}
          onClick={closeGetByte}
        >
          <motion.div
            ref={dialogRef}
            role="dialog"
            aria-modal="true"
            aria-labelledby="get-byte-title"
            className="surface relative w-full max-w-lg rounded-3xl bg-zinc-950/90 backdrop-blur-2xl border border-white/10 p-6 shadow-2xl shadow-black/80 sm:p-8"
            initial={{ opacity: 0, scale: 0.92, y: 20 }}
            animate={{ opacity: 1, scale: 1, y: 0 }}
            exit={{ opacity: 0, scale: 0.94, y: 15 }}
            transition={{ type: "spring", damping: 25, stiffness: 320, mass: 0.7 }}
            onClick={(e) => e.stopPropagation()}
          >
            <div className="mb-6 flex items-start justify-between gap-4">
              <div>
                <h2 id="get-byte-title" className="text-xl font-semibold text-white">
                  {product === "external" ? "Get Byte External" : "Get Byte"}
                </h2>
                <p className="mt-1 text-sm text-white/50">Pick an ad provider to continue.</p>
              </div>
              <button
                type="button"
                onClick={closeGetByte}
                aria-label="Close"
                className="grid size-9 shrink-0 place-items-center rounded-full border border-white/10 bg-white/5 text-white/70 transition-colors hover:bg-white/15 hover:text-white"
              >
                <X className="size-4" />
              </button>
            </div>
            <ProviderPicker product={product} onLeave={closeGetByte} />
          </motion.div>
        </motion.div>
      )}
    </AnimatePresence>,
    document.body,
  );
}
