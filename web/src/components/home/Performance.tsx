import { ExternalLink, FlaskConical } from "lucide-react";
import { BENCHMARKS, SPEC_FACTS, type Benchmark } from "@/content/performance";
import { formatDate } from "@/lib/format";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export function Performance() {
  return (
    <section id="performance" aria-labelledby="performance-title" className="mx-auto max-w-7xl px-5 py-28 sm:px-6 sm:py-36">
      <SectionHeading
        id="performance-title"
        eyebrow="Verification"
        title="Measured Metrics & Constants"
        description="Empirical benchmark results alongside kernel and architecture constants extracted directly from runtime source code."
      />

      <div className="mt-16 grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
        {BENCHMARKS.map((benchmark, i) => (
          <Reveal key={benchmark.id} delay={i * 0.06}>
            <BenchmarkCard benchmark={benchmark} />
          </Reveal>
        ))}
      </div>

      <Reveal delay={0.1} className="mt-16">
        <div className="surface rounded-3xl border border-white/[0.08] bg-zinc-950/80 p-6 sm:p-8">
          <div className="flex flex-col gap-2 sm:flex-row sm:items-baseline sm:justify-between">
            <h3 className="text-lg font-semibold text-white">Runtime Architecture Specs</h3>
            <p className="text-sm text-zinc-400">Hardcoded constants from C++ source files.</p>
          </div>
          <dl className="mt-6 grid grid-cols-1 gap-px overflow-hidden rounded-2xl border border-white/[0.07] bg-white/[0.07] sm:grid-cols-2 lg:grid-cols-4">
            {SPEC_FACTS.map((fact) => (
              <div key={fact.label} className="flex flex-col bg-black/90 p-5 transition-colors hover:bg-zinc-900/60">
                <dt className="text-sm text-zinc-400">{fact.label}</dt>
                <dd className="mt-2 text-3xl font-semibold tracking-tight text-white font-mono">
                  {fact.value}
                </dd>
                <dd className="mt-3 text-sm leading-relaxed text-zinc-400">{fact.detail}</dd>
                <dd className="mt-auto pt-4 font-mono text-[0.68rem] text-zinc-500">{fact.source}</dd>
              </div>
            ))}
          </dl>
        </div>
      </Reveal>
    </section>
  );
}

function BenchmarkCard({ benchmark }: { benchmark: Benchmark }) {
  const { label, method, result, badge } = benchmark;

  return (
    <div className="flex h-full flex-col rounded-2xl border border-white/[0.08] bg-white/[0.015] p-6">
      <div className="flex items-center justify-between gap-3">
        <h3 className="font-medium text-zinc-200">{label}</h3>
        {badge ? (
          <img src={badge} alt="" className="h-5 w-auto opacity-80 invert filter" />
        ) : (
          <FlaskConical className="size-4.5 text-zinc-500" aria-hidden />
        )}
      </div>

      {result ? (
        <p className="mt-6 text-5xl font-semibold tracking-tight text-white">
          {result.value}
          {result.unit && <span className="ml-1 text-2xl text-zinc-400">{result.unit}</span>}
        </p>
      ) : (
        <div className="mt-6">
          <p className="text-sm font-medium text-zinc-300">
            Queued for test suite
          </p>
          <div className="mt-3 flex gap-1.5" aria-hidden>
            {[60, 40, 75].map((w) => (
              <span key={w} className="h-8 rounded-md border border-dashed border-white/10" style={{ width: `${w}px` }} />
            ))}
          </div>
        </div>
      )}

      <p className="mt-5 text-sm leading-relaxed text-zinc-400">{method}</p>

      {result && (
        <p className="mt-auto pt-5 font-mono text-[0.7rem] text-zinc-500">
          {result.testedOn} · {formatDate(result.date)}
          {result.sourceUrl && (
            <a
              href={result.sourceUrl}
              target="_blank"
              rel="noopener noreferrer"
              className="ml-2 inline-flex items-center gap-1 text-zinc-300 hover:text-white"
            >
              Source <ExternalLink className="size-3" />
            </a>
          )}
        </p>
      )}
    </div>
  );
}
