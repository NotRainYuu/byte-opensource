import { ArrowRight, Check, Info } from "lucide-react";
import { DISCORD_URL } from "@/config/site";
import { BOOSTER_PERKS, PAID_INCLUDES, PLANS, PRICING_NOTES, type Plan } from "@/content/pricing";
import { GET_BYTE_URL } from "@/lib/links";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export function Pricing() {
  return (
    <section id="pricing" aria-labelledby="pricing-title" className="relative py-28 sm:py-36">
      <div className="relative mx-auto max-w-7xl px-5 sm:px-6">
        <SectionHeading
          id="pricing-title"
          eyebrow="Tiers"
          title="Predictable Access. Identical Runtime."
          description="Every license executes the same unified Byte core engine. Paid keys eliminate ad checkpoints and provide extended duration."
        />

        <div className="mt-16 grid grid-cols-1 gap-4 sm:grid-cols-2 xl:grid-cols-4">
          {PLANS.map((plan, i) => (
            <Reveal key={plan.id} delay={i * 0.06} className={plan.featured ? "xl:-my-3" : ""}>
              <PlanCard plan={plan} />
            </Reveal>
          ))}
        </div>

        <Reveal delay={0.1} className="mt-10">
          <div className="surface grid grid-cols-1 gap-8 rounded-3xl border border-white/[0.08] bg-zinc-950/80 p-6 sm:p-8 lg:grid-cols-[minmax(0,1fr)_minmax(0,2fr)] lg:items-center">
            <div>
              <h3 className="text-lg font-semibold text-white">Included in Every License</h3>
              <p className="mt-2 text-sm text-zinc-400">Zero artificial feature gates or runtime throttles.</p>
            </div>
            <ul className="grid grid-cols-1 gap-x-6 gap-y-3 sm:grid-cols-2">
              {PAID_INCLUDES.map((item) => (
                <li key={item} className="flex items-start gap-3 text-sm text-zinc-300">
                  <Check className="mt-0.5 size-4 shrink-0 text-white" strokeWidth={2.5} />
                  {item}
                </li>
              ))}
            </ul>
          </div>
        </Reveal>

        <Reveal delay={0.12} className="mt-6">
          <div className="relative overflow-hidden rounded-3xl border border-white/15 bg-linear-to-br from-white/[0.06] via-zinc-900/30 to-black p-6 sm:p-8">
            <div className="flex flex-col gap-6 lg:flex-row lg:items-center lg:justify-between">
              <div>
                <h3 className="text-lg font-semibold text-white">{BOOSTER_PERKS.name}</h3>
                <p className="mt-1.5 max-w-md text-sm text-zinc-400">{BOOSTER_PERKS.blurb}</p>
              </div>
              <ul className="grid grid-cols-1 gap-y-2 gap-x-6 sm:grid-cols-2 lg:max-w-xl">
                {BOOSTER_PERKS.benefits.map((perk) => (
                  <li key={perk} className="flex items-start gap-2.5 text-sm text-zinc-200">
                    <Check className="mt-0.5 size-4 shrink-0 text-white" strokeWidth={2.5} />
                    {perk}
                  </li>
                ))}
              </ul>
            </div>
            <p className="mt-5 border-t border-white/[0.06] pt-4 text-xs text-zinc-500">{BOOSTER_PERKS.note}</p>
          </div>
        </Reveal>

        <Reveal delay={0.15}>
          <ul className="mx-auto mt-8 max-w-3xl space-y-2">
            {PRICING_NOTES.map((note) => (
              <li key={note} className="flex items-start justify-center gap-2 text-center text-sm text-zinc-500">
                <Info className="mt-0.5 size-4 shrink-0 text-zinc-600" />
                {note}
              </li>
            ))}
          </ul>
        </Reveal>
      </div>
    </section>
  );
}

function PlanCard({ plan }: { plan: Plan }) {
  const { name, duration, blurb, price, priceNote, featured, badge, benefits, action } = plan;
  const href = action.target === "discord" ? DISCORD_URL : GET_BYTE_URL;

  return (
    <div className={`relative h-full rounded-2xl border p-7 ${featured ? "border-white/25 bg-zinc-950" : "border-white/10 bg-black/80"}`}>
      <div className="flex h-full flex-col">
        <div className="flex items-center justify-between gap-3">
          <h3 className="text-lg font-semibold text-white">{name}</h3>
          {badge && (
            <span className="rounded-full bg-white px-2.5 py-0.5 text-xs font-bold text-black">
              {badge}
            </span>
          )}
        </div>
        <p className="mt-1.5 text-sm text-zinc-400">{blurb}</p>

        <div className="mt-7 min-h-[4.5rem]">
          {price ? (
            <>
              <p className="text-4xl font-semibold tracking-tight text-white font-mono">
                {price}
              </p>
              <p className="mt-1 text-sm text-zinc-500">
                {priceNote ? `${priceNote} · ` : ""}
                {duration}
              </p>
            </>
          ) : (
            <>
              <p className="text-4xl font-semibold tracking-tight text-white font-mono">{duration}</p>
              <p className="mt-1 text-sm text-zinc-500">Pricing in Discord{priceNote ? ` · ${priceNote}` : ""}</p>
            </>
          )}
        </div>

        <ul className="mt-7 space-y-3 border-t border-white/[0.07] pt-6">
          {benefits.map((benefit) => (
            <li key={benefit} className="flex items-start gap-3 text-sm text-zinc-300">
              <Check className={`mt-0.5 size-4 shrink-0 ${featured ? "text-white" : "text-zinc-500"}`} strokeWidth={2.5} />
              {benefit}
            </li>
          ))}
        </ul>

        <div className="mt-auto pt-8">
          <Button
            href={href}
            variant={featured ? "primary" : "subtle"}
            icon={action.target === "discord" ? DiscordIcon : undefined}
            trailingIcon={action.target === "download" ? ArrowRight : undefined}
            className="w-full"
          >
            {action.label}
          </Button>
        </div>
      </div>
    </div>
  );
}
