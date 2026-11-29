import { ArrowRight, History, KeyRound, LayoutDashboard, LifeBuoy, MonitorSmartphone, Settings, ShieldCheck } from "lucide-react";
import { DISCORD_URL } from "@/config/site";
import { GET_BYTE_URL } from "@/lib/links";
import { Badge } from "../ui/Badge";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";
import { Eyebrow } from "../ui/SectionHeading";

const SECTIONS = [
  { icon: LayoutDashboard, label: "Overview" },
  { icon: KeyRound, label: "Keys" },
  { icon: DiscordIcon, label: "Discord" },
  { icon: MonitorSmartphone, label: "Sessions" },
  { icon: ShieldCheck, label: "Security" },
  { icon: History, label: "Updates" },
  { icon: LifeBuoy, label: "Support" },
  { icon: Settings, label: "Settings" },
];

const PLANNED = [
  { title: "License status", text: "Tier, machine binding and a live countdown to expiry for every key." },
  { title: "Discord linking", text: "Connect Discord once and sign in with it, with all your keys grouped." },
  { title: "Session management", text: "See where you're signed in and sign other browsers out." },
  { title: "Security activity", text: "Launches, sign-ins and blocked attempts on your keys." },
];

export function AccountComingSoon() {
  return (
    <div className="mx-auto max-w-6xl px-5 pt-32 pb-24 sm:px-6 lg:pt-40">
      <div className="mx-auto max-w-2xl text-center">
        <Eyebrow centered>Byte accounts</Eyebrow>
        <h1 className="text-gradient text-4xl font-semibold tracking-tight text-balance sm:text-5xl">Your account is almost here</h1>
        <p className="mt-5 text-lg text-white/55">
          Web accounts are being rolled out. Until they're live, the Account page inside the launcher shows your key, tier,
          machine binding and linked Discord.
        </p>
        <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
          <Button href={DISCORD_URL} icon={DiscordIcon} block>
            Get launch updates
          </Button>
          <Button href={GET_BYTE_URL} variant="ghost" trailingIcon={ArrowRight} block>
            Get Byte
          </Button>
        </div>
      </div>

      <Reveal delay={0.1} className="mt-20">
        <div className="relative">
          <div className="pointer-events-none absolute -inset-10 rounded-[3rem] bg-brand-600/15 blur-3xl" aria-hidden />
          <div className="surface relative overflow-hidden rounded-[2rem] bg-ink/70 p-4 sm:p-6" aria-hidden>
            <div className="flex items-center justify-between border-b border-white/[0.06] pb-4">
              <div className="flex items-center gap-3">
                <span className="size-10 rounded-xl bg-white/[0.06]" />
                <span className="space-y-2">
                  <span className="block h-2.5 w-24 rounded-full bg-white/10" />
                  <span className="block h-2 w-36 rounded-full bg-white/[0.06]" />
                </span>
              </div>
              <Badge tone="brand" dot pulse>
                Preview
              </Badge>
            </div>
            <div className="mt-5 grid grid-cols-1 gap-5 md:grid-cols-[12rem_minmax(0,1fr)]">
              <ul className="hidden space-y-1 md:block">
                {SECTIONS.map(({ icon: Icon, label }, i) => (
                  <li
                    key={label}
                    className={`flex items-center gap-2.5 rounded-xl px-3 py-2 text-sm ${i === 0 ? "bg-white/[0.06] text-white" : "text-white/35"}`}
                  >
                    <Icon className="size-4" />
                    {label}
                  </li>
                ))}
              </ul>
              <div className="space-y-4">
                <div className="rounded-2xl border border-white/[0.07] bg-white/[0.02] p-5">
                  <div className="flex gap-2">
                    <span className="h-5 w-16 rounded-full bg-emerald-400/15" />
                    <span className="h-5 w-14 rounded-full bg-white/[0.06]" />
                  </div>
                  <span className="mt-5 block h-4 w-64 max-w-full rounded-full bg-white/10" />
                  <span className="mt-6 block h-7 w-32 rounded-lg bg-white/[0.08]" />
                  <span className="mt-4 block h-1.5 w-full overflow-hidden rounded-full bg-white/[0.06]">
                    <span className="block h-full w-2/3 rounded-full bg-linear-to-r from-brand-500/60 to-brand-300/60" />
                  </span>
                </div>
                <div className="grid grid-cols-2 gap-3 lg:grid-cols-4">
                  {[0, 1, 2, 3].map((i) => (
                    <div key={i} className="rounded-2xl border border-white/[0.07] bg-white/[0.02] p-4">
                      <span className="block h-2 w-16 rounded-full bg-white/[0.07]" />
                      <span className="mt-3 block h-4 w-20 rounded-full bg-white/10" />
                    </div>
                  ))}
                </div>
              </div>
            </div>
          </div>
        </div>
      </Reveal>

      <div className="mt-16 grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
        {PLANNED.map(({ title, text }, i) => (
          <Reveal key={title} delay={i * 0.06}>
            <div className="surface h-full rounded-2xl p-5">
              <div className="flex items-center justify-between gap-2">
                <h2 className="font-medium text-white">{title}</h2>
                <Badge tone="neutral">Soon</Badge>
              </div>
              <p className="mt-2 text-sm text-white/50">{text}</p>
            </div>
          </Reveal>
        ))}
      </div>
    </div>
  );
}
