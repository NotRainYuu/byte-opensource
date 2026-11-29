import { Search, X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useDeferredValue, useId, useMemo, useState } from "react";
import { ENVIRONMENT, FUNCTION_COUNT, LIBRARY_COUNT, NAME_COUNT, type EnvFunction, type EnvLibrary } from "@/content/environment";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";
import { TabList } from "../ui/TabList";

const matches = (f: EnvFunction, q: string) => f.name.toLowerCase().includes(q) || f.aliases?.some((a) => a.toLowerCase().includes(q));

export function Environment() {
  const [selected, setSelected] = useState(ENVIRONMENT[0].id);
  const [query, setQuery] = useState("");
  const deferred = useDeferredValue(query.trim().toLowerCase());
  const idBase = useId();

  const results = useMemo(() => {
    if (!deferred) return null;
    return ENVIRONMENT.map((lib) => ({ lib, hits: lib.functions.filter((f) => matches(f, deferred)) })).filter((r) => r.hits.length);
  }, [deferred]);

  const library = ENVIRONMENT.find((lib) => lib.id === selected) ?? ENVIRONMENT[0];
  const resultCount = results?.reduce((n, r) => n + r.hits.length, 0) ?? 0;

  return (
    <section id="environment" aria-labelledby="environment-title" className="relative py-28 sm:py-36">
      <div className="bg-grid pointer-events-none absolute inset-0 opacity-70" aria-hidden />
      <div className="relative mx-auto max-w-7xl px-5 sm:px-6">
        <div className="flex flex-col gap-10 lg:flex-row lg:items-end lg:justify-between">
          <SectionHeading
            id="environment-title"
            align="left"
            eyebrow="Environment"
            title="Complete Luau API Specification"
            description={`Every function Byte registers, mapped straight to implementation: ${LIBRARY_COUNT} libraries, ${FUNCTION_COUNT} functions, and ${NAME_COUNT} callable symbols with aliases.`}
          />

          <Reveal className="w-full lg:max-w-sm">
            <label htmlFor={`${idBase}-search`} className="sr-only">
              Search functions
            </label>
            <div className="relative">
              <Search className="pointer-events-none absolute top-1/2 left-4 size-4 -translate-y-1/2 text-zinc-500" />
              <input
                id={`${idBase}-search`}
                type="search"
                value={query}
                onChange={(e) => setQuery(e.target.value)}
                placeholder="Search functions (e.g. hookfunction)"
                autoComplete="off"
                spellCheck={false}
                className="h-12 w-full rounded-full border border-white/10 bg-zinc-950/90 pr-11 pl-11 font-mono text-sm text-white placeholder:font-sans placeholder:text-zinc-500 transition-[border-color,box-shadow] outline-none hover:border-white/20 focus:border-white focus:shadow-[0_0_0_4px_rgba(255,255,255,0.12)] [&::-webkit-search-cancel-button]:hidden"
              />
              {query && (
                <button
                  type="button"
                  onClick={() => setQuery("")}
                  aria-label="Clear search"
                  className="absolute top-1/2 right-2 grid size-8 -translate-y-1/2 place-items-center rounded-full text-white/45 hover:bg-white/10 hover:text-white"
                >
                  <X className="size-4" />
                </button>
              )}
            </div>
          </Reveal>
        </div>

        <Reveal delay={0.1} className="mt-12">
          <div className="surface overflow-hidden rounded-3xl bg-zinc-950/80 backdrop-blur-sm lg:grid lg:grid-cols-[17rem_minmax(0,1fr)]">
            <div className="border-b border-white/[0.07] p-2 lg:border-r lg:border-b-0 lg:p-3">
              <TabList
                label="Libraries"
                items={ENVIRONMENT.map((lib) => ({ id: lib.id, label: lib.name, meta: lib.functions.length }))}
                value={results ? "" : selected}
                onChange={(id) => {
                  setQuery("");
                  setSelected(id);
                }}
                idBase={idBase}
                size="sm"
                className="scrollbar-none overflow-x-auto lg:flex-col lg:overflow-visible lg:[&>button]:w-full"
              />
            </div>

            <div className="min-h-[24rem] p-6 sm:p-8" aria-live="polite">
              <AnimatePresence mode="wait" initial={false}>
                {results ? (
                  <motion.div
                    key="results"
                    initial={{ opacity: 0, y: 8 }}
                    animate={{ opacity: 1, y: 0 }}
                    exit={{ opacity: 0, y: -8 }}
                    transition={{ duration: 0.2 }}
                  >
                    <p className="font-mono text-xs text-zinc-400">
                      {resultCount} {resultCount === 1 ? "match" : "matches"} for “{query.trim()}”
                    </p>
                    {results.length === 0 ? (
                      <div className="mt-10 text-center">
                        <p className="text-zinc-300">No function by that name.</p>
                        <p className="mt-1 text-sm text-zinc-500">
                          If a script requires this symbol, Byte doesn't register it yet. Report it in Discord.
                        </p>
                      </div>
                    ) : (
                      <div className="mt-6 space-y-7">
                        {results.map(({ lib, hits }) => (
                          <div key={lib.id}>
                            <h3 className="text-sm font-medium text-white">{lib.name}</h3>
                            <FunctionList functions={hits} highlight={deferred} />
                          </div>
                        ))}
                      </div>
                    )}
                  </motion.div>
                ) : (
                  <motion.div
                    key={library.id}
                    role="tabpanel"
                    id={`${idBase}-panel-${library.id}`}
                    aria-labelledby={`${idBase}-tab-${library.id}`}
                    initial={{ opacity: 0, y: 8 }}
                    animate={{ opacity: 1, y: 0 }}
                    exit={{ opacity: 0, y: -8 }}
                    transition={{ duration: 0.22 }}
                  >
                    <LibraryPanel library={library} />
                  </motion.div>
                )}
              </AnimatePresence>
            </div>
          </div>
        </Reveal>
      </div>
    </section>
  );
}

function LibraryPanel({ library }: { library: EnvLibrary }) {
  const aliasCount = library.functions.reduce((n, f) => n + (f.aliases?.length ?? 0), 0);

  return (
    <>
      <div className="flex flex-wrap items-center gap-3">
        <h3 className="text-2xl font-semibold tracking-tight text-white">{library.name}</h3>
        {library.namespace && (
          <span className="rounded-md border border-white/20 bg-white/10 px-2 py-0.5 font-mono text-xs text-white">
            {library.namespace}.*
          </span>
        )}
      </div>
      <p className="mt-3 max-w-2xl text-zinc-400">{library.summary}</p>
      <p className="mt-4 font-mono text-xs text-zinc-500">
        {library.functions.length} functions{aliasCount ? ` · ${aliasCount} aliases` : ""}
      </p>
      <FunctionList functions={library.functions} />
    </>
  );
}

function FunctionList({ functions, highlight }: { functions: EnvFunction[]; highlight?: string }) {
  return (
    <ul className="mt-4 flex flex-wrap gap-2">
      {functions.map((f) => (
        <li
          key={f.name}
          title={f.aliases ? `Also: ${f.aliases.join(", ")}` : undefined}
          className="group rounded-xl border border-white/[0.08] bg-white/[0.03] px-3 py-2 font-mono text-[0.8rem] transition-colors hover:border-white/25 hover:bg-white/[0.07]"
        >
          <Highlighted text={f.name} query={highlight} />
          {f.aliases && (
            <span className="ml-2 text-[0.7rem] text-zinc-500">
              {highlight && f.aliases.some((a) => a.toLowerCase().includes(highlight)) ? (
                <>
                  aka <Highlighted text={f.aliases.find((a) => a.toLowerCase().includes(highlight)) ?? ""} query={highlight} />
                </>
              ) : (
                `+${f.aliases.length}`
              )}
            </span>
          )}
        </li>
      ))}
    </ul>
  );
}

function Highlighted({ text, query }: { text: string; query?: string }) {
  const index = query ? text.toLowerCase().indexOf(query) : -1;
  if (!query || index < 0) return <span className="text-zinc-300">{text}</span>;
  return (
    <span className="text-zinc-400">
      {text.slice(0, index)}
      <mark className="rounded bg-white/30 px-0.5 text-white">{text.slice(index, index + query.length)}</mark>
      {text.slice(index + query.length)}
    </span>
  );
}
