import { Check, Minus } from "lucide-react";
import { Fragment } from "react";
import { COMPARISON_COLUMNS, COMPARISON_GROUPS, type CellValue, type ComparisonColumn } from "@/content/comparison";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export function Comparison() {
  const hasExternal = COMPARISON_COLUMNS.some((c) => c.external);

  return (
    <section id="compare" aria-labelledby="compare-title" className="mx-auto max-w-5xl px-5 py-20 sm:px-6 sm:py-28">
      <SectionHeading
        id="compare-title"
        eyebrow="Matrix"
        title="Verified Plan Matrix"
        description="Specification capabilities across tiers. All verified against current build manifests."
      />

      <Reveal delay={0.1} className="mt-14">
        <div className="surface overflow-hidden rounded-3xl border border-white/[0.08] bg-zinc-950/80">
          <div className="scrollbar-none overflow-x-auto" tabIndex={0} role="region" aria-labelledby="compare-title">
            <table className="w-full min-w-[34rem] border-collapse text-left text-sm">
              <caption className="sr-only">Feature comparison between Byte plans</caption>
              <thead>
                <tr className="border-b border-white/[0.08]">
                  <th scope="col" className="sticky left-0 z-10 w-[42%] bg-zinc-950/95 px-5 py-5 font-normal text-zinc-500 backdrop-blur sm:px-7">
                    Feature
                  </th>
                  {COMPARISON_COLUMNS.map((col) => (
                    <th
                      key={col.id}
                      scope="col"
                      className={`px-4 py-5 text-center align-bottom ${col.highlight ? "bg-white/[0.04]" : ""}`}
                    >
                      <span className={`block text-base font-semibold ${col.highlight ? "text-white" : "text-zinc-300"}`}>{col.name}</span>
                      {col.caption && <span className="mt-0.5 block text-xs font-normal text-zinc-500">{col.caption}</span>}
                    </th>
                  ))}
                </tr>
              </thead>
              <tbody>
                {COMPARISON_GROUPS.map((group) => (
                  <Fragment key={group.label}>
                    <tr>
                      <th
                        scope="colgroup"
                        colSpan={COMPARISON_COLUMNS.length + 1}
                        className="sticky left-0 bg-white/[0.02] px-5 pt-6 pb-2 font-mono text-[0.68rem] font-medium tracking-[0.16em] text-zinc-400 uppercase sm:px-7"
                      >
                        {group.label}
                      </th>
                    </tr>
                    {group.rows.map((row) => (
                      <tr key={row.id} className="border-t border-white/[0.05] transition-colors hover:bg-white/[0.02]">
                        <th scope="row" className="sticky left-0 z-10 bg-zinc-950/95 px-5 py-3.5 font-normal text-zinc-300 backdrop-blur sm:px-7">
                          {row.label}
                          {row.hint && <span className="mt-0.5 block text-xs text-zinc-500">{row.hint}</span>}
                        </th>
                        {COMPARISON_COLUMNS.map((col) => (
                          <td key={col.id} className={`px-4 py-3.5 text-center ${col.highlight ? "bg-white/[0.03]" : ""}`}>
                            <Cell value={col.values[row.id]} column={col} />
                          </td>
                        ))}
                      </tr>
                    ))}
                  </Fragment>
                ))}
              </tbody>
            </table>
          </div>
        </div>
        {hasExternal && (
          <p className="mt-4 text-center text-xs text-zinc-500">
            Third-party metrics list confirmed empirical tests only.
          </p>
        )}
      </Reveal>
    </section>
  );
}

function Cell({ value, column }: { value: CellValue | undefined; column: ComparisonColumn }) {
  if (value === undefined) {
    return <span className="text-xs text-zinc-600 italic">Not verified</span>;
  }
  if (value === true) {
    return (
      <span className="inline-grid size-6 place-items-center rounded-full bg-white/10 text-white shadow-[0_0_8px_rgba(255,255,255,0.15)]">
        <Check className="size-3.5" strokeWidth={3} aria-hidden />
        <span className="sr-only">Included</span>
      </span>
    );
  }
  if (value === false) {
    return (
      <span className="inline-grid size-6 place-items-center text-zinc-600">
        <Minus className="size-4" aria-hidden />
        <span className="sr-only">Not included</span>
      </span>
    );
  }
  return <span className={column.highlight ? "text-white font-medium" : "text-zinc-400"}>{value}</span>;
}
