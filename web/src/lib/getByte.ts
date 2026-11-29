import { useSyncExternalStore } from "react";

export type Product = "executor" | "external";



let open: Product | null = null;
const listeners = new Set<() => void>();

function set(next: Product | null) {
  if (open === next) return;
  open = next;
  listeners.forEach((l) => l());
}

export const openGetByte = (product: Product = "executor") => set(product);
export const closeGetByte = () => set(null);


export function useGetByteOpen() {
  return useSyncExternalStore(
    (l) => {
      listeners.add(l);
      return () => listeners.delete(l);
    },
    () => open,
  );
}
