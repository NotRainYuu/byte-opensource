import { ProviderPicker } from "@/components/get/ProviderPicker";
import type { Product } from "@/lib/getByte";

export default function GetByte({ product = "executor" }: { product?: Product }) {
  return (
    <section className="relative flex min-h-[80svh] items-center justify-center overflow-hidden px-5 pt-28 pb-16">
      <div className="bg-grid pointer-events-none absolute inset-0" aria-hidden />
      <div className="relative w-full max-w-lg">
        <p className="text-center font-mono text-xs tracking-widest text-zinc-400 uppercase">
          {product === "external" ? "GET BYTE EXTERNAL" : "GET BYTE"}
        </p>
        <h1 className="text-gradient mt-3 text-center text-4xl font-semibold tracking-tight sm:text-5xl">Pick an ad provider</h1>
        <div className="surface mt-9 rounded-3xl p-6 sm:p-8">
          <ProviderPicker product={product} />
        </div>
      </div>
    </section>
  );
}
