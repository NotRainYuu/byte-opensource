import { motion, useReducedMotion } from "motion/react";
import { ENVIRONMENT, RAKNET_PACKET_API } from "@/content/environment";
import { FEATURES, type Feature } from "@/content/features";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

const SIZE_CLASSES: Record<NonNullable<Feature["size"]>, string> = {
  wide: "md:col-span-2",
  tall: "md:row-span-2",
  normal: "",
};

export function Features() {
  return (
    <section id="features" aria-labelledby="features-title" className="mx-auto max-w-7xl px-5 py-28 sm:px-6 sm:py-36">
      <SectionHeading
        id="features-title"
        eyebrow="Architecture"
        title="Complete Luau runtime. Zero bloat."
        description="Direct memory hooks, comprehensive specification libraries, and a silent launcher that manages updates and injection automatically."
      />

      <div className="mt-16 grid grid-cols-1 auto-rows-[minmax(15rem,auto)] grid-flow-row-dense gap-4 md:grid-cols-3">
        {FEATURES.map((feature, index) => (
          <Reveal key={feature.id} delay={(index % 3) * 0.06} className={SIZE_CLASSES[feature.size ?? "normal"]}>
            <FeatureCard feature={feature} />
          </Reveal>
        ))}
      </div>
    </section>
  );
}

function FeatureCard({ feature }: { feature: Feature }) {
  const { eyebrow, title, description, tags, id } = feature;

  return (
    <div className="flex h-full flex-col overflow-hidden rounded-2xl border border-white/[0.08] bg-white/[0.015] p-7">
      <div className="flex items-center gap-3">
        <span className="font-mono text-[0.68rem] tracking-[0.16em] text-zinc-400 uppercase">{eyebrow}</span>
      </div>
      <h3 className="mt-6 text-xl font-semibold tracking-tight text-white sm:text-[1.35rem]">{title}</h3>
      <p className="mt-3 max-w-xl text-[0.95rem] leading-relaxed text-zinc-400">{description}</p>

      {id === "environment" && <FunctionMarquee />}
      {id === "raknet" && <PacketMembers />}
      {tags && id !== "environment" && (
        <ul className="mt-auto flex flex-wrap gap-2 pt-6">
          {tags.map((tag) => (
            <li key={tag} className="rounded-lg border border-white/[0.08] bg-white/[0.03] px-2.5 py-1 font-mono text-xs text-zinc-300 transition-colors hover:border-white/20 hover:text-white">
              {tag}
            </li>
          ))}
        </ul>
      )}
    </div>
  );
}

function FunctionMarquee() {
  const reduce = useReducedMotion();
  const names = ENVIRONMENT.flatMap((lib) => lib.functions.map((f) => f.name));
  const rows = [names.filter((_, i) => i % 2 === 0), names.filter((_, i) => i % 2 === 1)];

  return (
    <div
      className="mt-auto -mx-7 space-y-2.5 overflow-hidden pt-7 [mask-image:linear-gradient(to_right,transparent,black_12%,black_88%,transparent)]"
      aria-hidden
    >
      {rows.map((row, r) => (
        <motion.div
          key={r}
          className="flex w-max gap-2"
          animate={reduce ? undefined : { x: r === 0 ? ["0%", "-50%"] : ["-50%", "0%"] }}
          transition={{ duration: 90, ease: "linear", repeat: Infinity }}
        >
          {[...row, ...row].map((name, i) => (
            <span
              key={`${name}-${i}`}
              className="rounded-lg border border-white/[0.07] bg-white/[0.025] px-2.5 py-1 font-mono text-xs whitespace-nowrap text-zinc-400"
            >
              {name}
            </span>
          ))}
        </motion.div>
      ))}
    </div>
  );
}

function PacketMembers() {
  return (
    <div className="mt-auto pt-7">
      <div className="rounded-2xl border border-white/[0.07] bg-black/60 p-4 font-mono text-xs">
        <p className="text-zinc-500">-- packet instance passed into send hook</p>
        <ul className="mt-3 grid grid-cols-2 gap-x-3 gap-y-2">
          {RAKNET_PACKET_API.map(({ name, kind }) => (
            <li key={name} className="flex items-center gap-2 truncate">
              <span className={`size-1.5 shrink-0 rounded-full ${kind === "method" ? "bg-white" : "bg-zinc-400"}`} />
              <span className={kind === "method" ? "text-white font-medium" : "text-zinc-400"}>
                {kind === "method" ? `:${name}()` : `.${name}`}
              </span>
            </li>
          ))}
        </ul>
      </div>
    </div>
  );
}
