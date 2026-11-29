import { Plus } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useId, useMemo, useState } from "react";
import { DISCORD_URL } from "@/config/site";
import { FAQ_GROUPS } from "@/content/faq";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";
import { TabList } from "../ui/TabList";

export function Faq() {
  const [group, setGroup] = useState(FAQ_GROUPS[0].id);
  const [open, setOpen] = useState<string | null>(`${FAQ_GROUPS[0].id}:0`);
  const idBase = useId();
  const current = FAQ_GROUPS.find((g) => g.id === group) ?? FAQ_GROUPS[0];

  const jsonLd = useMemo(
    () =>
      JSON.stringify({
        "@context": "https://schema.org",
        "@type": "FAQPage",
        mainEntity: FAQ_GROUPS.flatMap((g) =>
          g.items.map((item) => ({ "@type": "Question", name: item.question, acceptedAnswer: { "@type": "Answer", text: item.answer } })),
        ),
      })
        .replace(/</g, "\\u003c")
        .replace(/>/g, "\\u003e")
        .replace(/\u2028/g, "\\u2028")
        .replace(/\u2029/g, "\\u2029"),
    [],
  );

  return (
    <section id="faq" aria-labelledby="faq-title" className="mx-auto max-w-6xl px-5 py-28 sm:px-6 sm:py-36">
      <script type="application/ld+json" dangerouslySetInnerHTML={{ __html: jsonLd }} />
      <div className="grid grid-cols-1 gap-12 lg:grid-cols-[minmax(0,1fr)_minmax(0,1.8fr)] lg:gap-16">
        <div className="lg:sticky lg:top-28 lg:self-start">
          <SectionHeading
            id="faq-title"
            align="left"
            eyebrow="FAQ"
            title="Questions, answered straight"
            description="Licensing, updates, purchases and safety. If yours isn't here, the Discord is."
          />
          <Reveal delay={0.1} className="mt-8">
            <TabList
              label="FAQ topics"
              items={FAQ_GROUPS.map((g) => ({ id: g.id, label: g.label, meta: g.items.length }))}
              value={group}
              onChange={(id) => {
                setGroup(id);
                setOpen(`${id}:0`);
              }}
              idBase={idBase}
              size="sm"
              className="scrollbar-none -mx-1 overflow-x-auto px-1 lg:mx-0 lg:flex-col lg:overflow-visible lg:px-0 lg:[&>button]:w-full"
            />
            <div className="mt-8 hidden lg:block">
              <Button href={DISCORD_URL} icon={DiscordIcon} variant="subtle" size="sm">
                Ask in Discord
              </Button>
            </div>
          </Reveal>
        </div>

        <Reveal delay={0.12}>
          <AnimatePresence mode="wait" initial={false}>
            <motion.div
              key={current.id}
              role="tabpanel"
              id={`${idBase}-panel-${current.id}`}
              aria-labelledby={`${idBase}-tab-${current.id}`}
              initial={{ opacity: 0, y: 10 }}
              animate={{ opacity: 1, y: 0 }}
              exit={{ opacity: 0, y: -10 }}
              transition={{ duration: 0.25 }}
              className="divide-y divide-white/[0.08] border-y border-white/[0.08]"
            >
              {current.items.map(({ question, answer }, index) => {
                const key = `${current.id}:${index}`;
                const isOpen = open === key;
                const panelId = `${idBase}-answer-${key.replace(":", "-")}`;

                return (
                  <div key={question}>
                    <h3>
                      <button
                        type="button"
                        aria-expanded={isOpen}
                        aria-controls={panelId}
                        onClick={() => setOpen(isOpen ? null : key)}
                        className="group flex w-full items-center justify-between gap-6 py-5 text-left text-base font-medium text-white/90 transition-colors hover:text-white sm:text-lg"
                      >
                        {question}
                        <span
                          className={`grid size-8 shrink-0 place-items-center rounded-full border transition-[transform,background-color,border-color] duration-300 ${
                            isOpen ? "rotate-45 border-white/40 bg-white/15 text-white" : "border-white/10 text-zinc-400 group-hover:border-white/20"
                          }`}
                        >
                          <Plus className="size-4" />
                        </span>
                      </button>
                    </h3>
                    <AnimatePresence initial={false}>
                      {isOpen && (
                        <motion.div
                          id={panelId}
                          initial={{ height: 0, opacity: 0 }}
                          animate={{ height: "auto", opacity: 1 }}
                          exit={{ height: 0, opacity: 0 }}
                          transition={{ duration: 0.35, ease: [0.16, 1, 0.3, 1] }}
                          className="overflow-hidden"
                        >
                          <p className="max-w-2xl pb-6 leading-relaxed text-zinc-400">{answer}</p>
                        </motion.div>
                      )}
                    </AnimatePresence>
                  </div>
                );
              })}
            </motion.div>
          </AnimatePresence>
        </Reveal>
      </div>
    </section>
  );
}
