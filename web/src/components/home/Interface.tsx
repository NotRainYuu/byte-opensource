import { Check, Expand } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useEffect, useId, useMemo, useRef, useState } from "react";
import { SCREENSHOTS, type Screenshot } from "@/content/media";
import { InterfaceWireframe } from "../ui/InterfaceWireframe";
import { Lightbox, type LightboxImage } from "../ui/Lightbox";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";
import { TabList } from "../ui/TabList";
import { WindowFrame } from "../ui/WindowFrame";

const EASE = [0.16, 1, 0.3, 1] as const;

export function Interface() {
  const [active, setActive] = useState(SCREENSHOTS[0].id);
  const [lightbox, setLightbox] = useState<number | null>(null);
  const idBase = useId();
  const sectionRef = useRef<HTMLElement>(null);

  useEffect(() => {
    const el = sectionRef.current;
    if (!el) return;
    const io = new IntersectionObserver(
      (entries) => {
        if (!entries.some((e) => e.isIntersecting)) return;
        io.disconnect();
        for (const s of SCREENSHOTS) {
          if (!s.src) continue;
          const img = new Image();
          img.decoding = "async";
          img.src = s.src;
        }
      },
      { rootMargin: "600px 0px" },
    );
    io.observe(el);
    return () => io.disconnect();
  }, []);

  const shot = SCREENSHOTS.find((s) => s.id === active) ?? SCREENSHOTS[0];

  const images = useMemo<(LightboxImage & { id: string })[]>(
    () =>
      SCREENSHOTS.filter((s) => s.src).map((s) => ({ id: s.id, src: s.src!, alt: s.alt ?? s.title, caption: s.description })),
    [],
  );
  const imageIndex = images.findIndex((img) => img.id === shot.id);

  return (
    <section ref={sectionRef} id="interface" aria-labelledby="interface-title" className="mx-auto max-w-7xl px-5 py-28 sm:px-6 sm:py-36">
      <SectionHeading
        id="interface-title"
        eyebrow="Interface"
        title="A launcher that feels like a tool, not a toy"
        description="Five screens, each doing one job: write, browse, activate, check your key, adjust settings."
      />

      <Reveal delay={0.1} className="mt-12 flex justify-center">
        <TabList
          label="Launcher pages"
          items={SCREENSHOTS.map((s) => ({ id: s.id, label: s.label }))}
          value={active}
          onChange={setActive}
          idBase={idBase}
          className="scrollbar-none surface max-w-full overflow-x-auto rounded-2xl p-1.5"
        />
      </Reveal>

      <Reveal delay={0.15} className="mt-10">
        <div
          role="tabpanel"
          id={`${idBase}-panel-${shot.id}`}
          aria-labelledby={`${idBase}-tab-${shot.id}`}
          className="grid grid-cols-1 items-center gap-10 lg:grid-cols-[minmax(0,1.6fr)_minmax(0,1fr)] lg:gap-14"
        >
          <WindowFrame title={`Byte · ${shot.label}`} bare={Boolean(shot.src)}>
            <AnimatePresence mode="wait" initial={false}>
              <motion.div
                key={shot.id}
                initial={{ opacity: 0, scale: 0.985 }}
                animate={{ opacity: 1, scale: 1 }}
                exit={{ opacity: 0, scale: 0.985 }}
                transition={{ duration: 0.35, ease: EASE }}
              >
                {shot.src ? (
                  <ScreenshotImage shot={shot} onOpen={() => setLightbox(imageIndex)} />
                ) : shot.wireframe ? (
                  <InterfaceWireframe kind={shot.wireframe} />
                ) : null}
              </motion.div>
            </AnimatePresence>
          </WindowFrame>

          <AnimatePresence mode="wait" initial={false}>
            <motion.div
              key={shot.id}
              initial={{ opacity: 0, x: 16 }}
              animate={{ opacity: 1, x: 0 }}
              exit={{ opacity: 0, x: -16 }}
              transition={{ duration: 0.35, ease: EASE }}
            >
              <p className="font-mono text-xs tracking-[0.16em] text-zinc-400 uppercase">{shot.label}</p>
              <h3 className="mt-3 text-2xl font-semibold tracking-tight text-white sm:text-3xl">{shot.title}</h3>
              <p className="mt-4 text-zinc-400">{shot.description}</p>
              <ul className="mt-7 space-y-3">
                {shot.points.map((point) => (
                  <li key={point} className="flex items-start gap-3 text-sm text-zinc-300">
                    <span className="mt-0.5 grid size-5 shrink-0 place-items-center rounded-full bg-white/10 text-white">
                      <Check className="size-3" strokeWidth={3} />
                    </span>
                    {point}
                  </li>
                ))}
              </ul>
              {shot.src && shot.callouts && (
                <ol className="mt-7 space-y-2 border-t border-white/[0.07] pt-6">
                  {shot.callouts.map((c, i) => (
                    <li key={c.label} className="flex items-center gap-3 text-sm text-zinc-400">
                      <CalloutMarker n={i + 1} />
                      {c.label}
                    </li>
                  ))}
                </ol>
              )}
            </motion.div>
          </AnimatePresence>
        </div>
      </Reveal>

      <Lightbox images={images} index={lightbox} onChange={setLightbox} />
    </section>
  );
}

function ScreenshotImage({ shot, onOpen }: { shot: Screenshot; onOpen: () => void }) {
  return (
    <button type="button" onClick={onOpen} className="group relative block w-full cursor-zoom-in" aria-label={`Enlarge: ${shot.title}`}>

      <span className="block aspect-[14/9] w-full">
        <img src={shot.src} alt={shot.alt ?? shot.title} loading="lazy" decoding="async" className="block size-full object-cover object-top" />
      </span>
      {shot.callouts?.map((c, i) => (
        <span key={c.label} className="absolute -translate-x-1/2 -translate-y-1/2" style={{ left: `${c.x}%`, top: `${c.y}%` }}>
          <CalloutMarker n={i + 1} pulse />
        </span>
      ))}
      <span className="absolute right-3 bottom-3 flex items-center gap-1.5 rounded-full border border-white/10 bg-black/80 px-3 py-1.5 text-xs text-white/70 opacity-0 backdrop-blur transition-opacity group-hover:opacity-100 group-focus-visible:opacity-100">
        <Expand className="size-3.5" />
        Enlarge
      </span>
    </button>
  );
}

function CalloutMarker({ n, pulse = false }: { n: number; pulse?: boolean }) {
  return (
    <span className="relative grid size-6 shrink-0 place-items-center rounded-full bg-white font-mono text-[0.7rem] font-bold text-black shadow-[0_0_0_4px_rgba(255,255,255,0.25)]">
      {pulse && <span className="absolute inset-0 animate-ping rounded-full bg-white/50" />}
      <span className="relative">{n}</span>
    </span>
  );
}
