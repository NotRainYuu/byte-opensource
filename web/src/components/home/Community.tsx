import { ArrowUpRight } from "lucide-react";
import { DISCORD_URL } from "@/config/site";
import { COMMUNITY_POINTS, OFFERINGS, TICKET_TYPES } from "@/content/community";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";
import { SmartLink } from "../ui/SmartLink";

export function Community() {
  return (
    <section id="community" aria-labelledby="community-title" className="mx-auto max-w-7xl px-5 py-24 sm:px-6 sm:py-32">
      <Reveal>
        <div className="relative overflow-hidden rounded-[2rem] border border-white/15 bg-linear-to-br from-white/[0.07] via-zinc-900/40 to-black p-7 sm:p-12">
          <DiscordIcon className="pointer-events-none absolute -right-10 -bottom-16 size-72 text-white/[0.03] sm:size-96" />
          <div className="relative grid grid-cols-1 gap-12 lg:grid-cols-[minmax(0,1fr)_minmax(0,1.15fr)] lg:items-center">
            <div>
              <span className="grid size-14 place-items-center rounded-2xl bg-white text-black shadow-[0_0_30px_rgba(255,255,255,0.25)]">
                <DiscordIcon className="size-7" />
              </span>
              <h2 id="community-title" className="mt-7 text-3xl font-semibold tracking-tight text-white sm:text-4xl">
                Support, Licenses & Technical Updates
              </h2>
              <p className="mt-4 max-w-md text-zinc-400">
                Direct tickets for billing, runtime issues, and scripts. Direct interaction with developers in dedicated channels.
              </p>
              <ul className="mt-7 space-y-4">
                {COMMUNITY_POINTS.map(({ title, description, icon: Icon }) => (
                  <li key={title} className="flex gap-3">
                    <Icon className="mt-0.5 size-5 shrink-0 text-zinc-300" />
                    <span>
                      <span className="block text-sm font-medium text-white">{title}</span>
                      <span className="block text-sm text-zinc-400">{description}</span>
                    </span>
                  </li>
                ))}
              </ul>
              <div className="mt-9">
                <Button href={DISCORD_URL} icon={DiscordIcon} size="lg" trailingIcon={ArrowUpRight}>
                  Join the Discord
                </Button>
              </div>
            </div>

            <div>
              <p className="font-mono text-[0.7rem] tracking-[0.16em] text-zinc-500 uppercase">Ticket channels</p>
              <ul className="mt-4 grid grid-cols-1 gap-3 sm:grid-cols-2">
                {TICKET_TYPES.map(({ id, label, description, icon: Icon }) => (
                  <li key={id} className="rounded-2xl border border-white/[0.08] bg-zinc-950/80 p-4 backdrop-blur-sm transition-colors hover:border-white/20">
                    <span className="flex items-center gap-2.5 text-sm font-medium text-white">
                      <Icon className="size-4 text-zinc-300" />
                      {label}
                    </span>
                    <span className="mt-1.5 block text-sm text-zinc-400">{description}</span>
                  </li>
                ))}
              </ul>
            </div>
          </div>
        </div>
      </Reveal>

      <div className="mt-20">
        <SectionHeading eyebrow="More from Byte" title="Other things we're building" />
        <div className="mt-12 grid grid-cols-1 gap-4 md:grid-cols-3">
          {OFFERINGS.map(({ title, description, href }, i) => (
            <Reveal key={title} delay={i * 0.06}>
              {href ? (
                <SmartLink
                  href={href}
                  className="group surface flex h-full items-start justify-between gap-6 rounded-2xl p-7 transition-colors hover:border-white/15"
                >
                  <span>
                    <span className="block text-lg font-semibold text-white">{title}</span>
                    <span className="mt-1.5 block text-sm text-white/50">{description}</span>
                  </span>
                  <ArrowUpRight className="size-5 shrink-0 text-white/40 transition-[color,transform] group-hover:translate-x-0.5 group-hover:-translate-y-0.5 group-hover:text-white" />
                </SmartLink>
              ) : (
                <div className="surface flex h-full items-start justify-between gap-6 rounded-2xl p-7" aria-disabled="true">
                  <span>
                    <span className="block text-lg font-semibold text-white/80">{title}</span>
                    <span className="mt-1.5 block text-sm text-white/45">{description}</span>
                  </span>
                  <span className="shrink-0 rounded-full border border-white/10 px-2.5 py-0.5 text-xs text-white/45">Coming soon</span>
                </div>
              )}
            </Reveal>
          ))}
        </div>
      </div>
    </section>
  );
}
