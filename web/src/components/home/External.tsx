import { ArrowRight } from "lucide-react";
import type { ReactNode } from "react";
import { DISCORD_URL } from "@/config/site";
import { EXTERNAL } from "@/content/external";
import { GET_EXTERNAL_URL } from "@/lib/links";
import { useLatestRelease, type ServiceStatus } from "@/lib/release";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export function External() {
  const { release } = useLatestRelease();
  const live = release?.source === "manifest" ? release : null;
  const ext = live?.external ?? null;

  return (
    <section id="external" aria-labelledby="external-title" className="relative py-28 sm:py-36">
      <div className="relative mx-auto max-w-7xl px-5 sm:px-6">
        <SectionHeading id="external-title" eyebrow={EXTERNAL.eyebrow} title={EXTERNAL.title} description={EXTERNAL.description} />

        <div className="mt-16 grid grid-cols-1 gap-4 lg:grid-cols-[minmax(0,2fr)_minmax(0,1fr)]">
          <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
            {EXTERNAL.groups.map((group, i) => {
              return (
                <Reveal key={group.id} delay={i * 0.05}>
                  <div className="surface h-full rounded-3xl border border-white/[0.08] bg-zinc-950/80 p-6">
                    <div className="flex items-center gap-3">
                      <h3 className="text-base font-semibold text-white">{group.title}</h3>
                    </div>
                    <ul className="mt-5 space-y-2.5">
                      {group.items.map((item) => (
                        <li key={item} className="flex items-start gap-2.5 text-sm text-zinc-400">
                          <span className="mt-[0.45rem] size-1 shrink-0 rounded-full bg-zinc-500" aria-hidden />
                          {item}
                        </li>
                      ))}
                    </ul>
                  </div>
                </Reveal>
              );
            })}
          </div>

          <Reveal delay={0.15}>
            <div className="surface flex h-full flex-col rounded-3xl border border-white/[0.08] bg-zinc-950/80 p-6 sm:p-7">
              <p className="font-mono text-[0.7rem] font-medium tracking-[0.18em] text-zinc-500 uppercase">Get Byte External</p>
              <dl className="mt-5 divide-y divide-white/[0.06] text-sm">
                <Row label="Status">
                  <StatusPill status={ext?.status ?? null} />
                </Row>
                <Row label="Version">
                  <span className="font-mono text-zinc-200">{ext?.version ? `v${ext.version}` : "Checking"}</span>
                </Row>
                {live?.roblox && (
                  <Row label="Roblox build">
                    <span className="font-mono text-zinc-200">{live.roblox}</span>
                  </Row>
                )}
              </dl>
              <p className="mt-5 text-sm text-zinc-400">{EXTERNAL.getNote}</p>
              <div className="mt-auto flex flex-col gap-3 pt-7">
                <Button href={GET_EXTERNAL_URL} size="lg" trailingIcon={ArrowRight} block>
                  Get Byte External
                </Button>
                <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost" size="lg" block>
                  Discord
                </Button>
              </div>
              <p className="mt-5 text-xs text-zinc-500">{EXTERNAL.requirements}</p>
            </div>
          </Reveal>
        </div>
      </div>
    </section>
  );
}

function Row({ label, children }: { label: string; children: ReactNode }) {
  return (
    <div className="flex items-center justify-between gap-4 py-3 first:pt-0">
      <dt className="text-zinc-500">{label}</dt>
      <dd className="min-w-0 truncate text-right">{children}</dd>
    </div>
  );
}

function StatusPill({ status }: { status: ServiceStatus }) {
  const tone =
    status === "up" ? { text: "Online", dot: "bg-emerald-400", fg: "text-emerald-300" }
    : status === "down" ? { text: "Patched for now", dot: "bg-amber-400", fg: "text-amber-300" }
    : { text: "Checking", dot: "bg-zinc-500", fg: "text-zinc-400" };
  return (
    <span className={`inline-flex items-center gap-2 font-mono text-xs uppercase tracking-wider ${tone.fg}`}>
      <span className={`size-1.5 rounded-[1px] ${tone.dot}`} aria-hidden />
      {tone.text}
    </span>
  );
}
