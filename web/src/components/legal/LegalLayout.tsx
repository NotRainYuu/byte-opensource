import type { ReactNode } from "react";

type Section = { id: string; title: string; body: ReactNode };

export function LegalLayout({
  title, subtitle, updated, sections,
}: {
  title: string;
  subtitle: string;
  updated: string;
  sections: Section[];
}) {
  return (
    <main className="mx-auto max-w-3xl px-6 pt-28 pb-24 lg:pt-32">
      <header className="mb-10">
        <p className="text-xs tracking-widest text-white/40 uppercase">Legal</p>
        <h1 className="mt-2 text-3xl font-semibold tracking-tight text-white sm:text-4xl">{title}</h1>
        <p className="mt-3 text-base text-white/60">{subtitle}</p>
        <p className="mt-4 text-xs text-white/35">Last updated: {updated}</p>
      </header>

      <nav aria-label="Table of contents" className="mb-10 rounded-xl border border-white/10 bg-white/[0.02] p-4">
        <p className="text-xs tracking-widest text-white/40 uppercase">On this page</p>
        <ol className="mt-3 space-y-1.5 text-sm text-white/70">
          {sections.map((s, i) => (
            <li key={s.id}>
              <a href={`#${s.id}`} className="hover:text-white">
                {String(i + 1).padStart(2, "0")}. {s.title}
              </a>
            </li>
          ))}
        </ol>
      </nav>

      <article className="space-y-10">
        {sections.map((s, i) => (
          <section key={s.id} id={s.id} className="scroll-mt-28">
            <h2 className="text-xl font-semibold text-white">
              <span className="mr-2 font-mono text-xs text-white/40">{String(i + 1).padStart(2, "0")}.</span>
              {s.title}
            </h2>
            <div className="mt-3 space-y-3 text-sm leading-relaxed text-white/70 [&_a]:text-brand-300 [&_a:hover]:text-brand-200 [&_a]:underline [&_code]:rounded [&_code]:bg-white/5 [&_code]:px-1.5 [&_code]:py-0.5 [&_code]:text-[0.825em] [&_code]:text-white/85 [&_ul]:ml-5 [&_ul]:list-disc [&_ul]:space-y-1.5 [&_li]:marker:text-white/30">
              {s.body}
            </div>
          </section>
        ))}
      </article>

      <footer className="mt-14 rounded-xl border border-white/5 bg-white/[0.02] px-5 py-4 text-sm text-white/50">
        Questions? Open a ticket in our Discord at <a href="https://discord.gg/xbyte" className="text-brand-300 hover:text-brand-200">discord.gg/xbyte</a>.
      </footer>
    </main>
  );
}
