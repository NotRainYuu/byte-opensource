import { FUNCTION_COUNT, LIBRARY_COUNT } from "@/content/environment";
import { BLOCKED_API_COUNT } from "@/content/features";
import { Reveal } from "../ui/Reveal";
import { SmartLink } from "../ui/SmartLink";
import { StatValue } from "../ui/StatValue";

const STATS = [
  { value: String(LIBRARY_COUNT), label: "Environment libraries", href: "/#environment" },
  { value: String(FUNCTION_COUNT), label: "Standard Luau functions", href: "/#environment" },
  { value: String(BLOCKED_API_COUNT), label: "Restricted Roblox APIs guarded", href: "/#features" },
  { value: "24h", label: "Instant free session key", href: "/#pricing" },
];

export function AtAGlance() {
  return (
    <section aria-label="Byte at a glance" className="relative mx-auto max-w-7xl px-5 sm:px-6">
      <Reveal>
        <dl className="surface grid grid-cols-2 overflow-hidden rounded-3xl border border-white/[0.08] bg-zinc-950/80 lg:grid-cols-4">
          {STATS.map(({ value, label, href }, i) => (
            <SmartLink
              key={label}
              href={href}
              className={`group relative flex flex-col gap-2 p-6 transition-colors hover:bg-white/[0.04] sm:p-8 ${
                i % 2 === 1 ? "border-l border-white/[0.07]" : ""
              } ${i > 1 ? "border-t border-white/[0.07] lg:border-t-0" : ""} ${i === 2 ? "lg:border-l" : ""}`}
            >
              <dt className="order-2 text-sm text-zinc-400 transition-colors group-hover:text-zinc-200">
                {label}
              </dt>
              <dd className="order-1 text-4xl font-semibold tracking-tight text-white sm:text-5xl">
                <StatValue value={value} />
              </dd>
            </SmartLink>
          ))}
        </dl>
      </Reveal>
    </section>
  );
}
