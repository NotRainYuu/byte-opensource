import { ArrowUpRight } from "lucide-react";
import logo from "@assets/logo.png";
import { DISCORD_URL, SCRIPTS_URL } from "@/config/site";
import { GET_BYTE_URL } from "@/lib/links";
import { DiscordIcon } from "../ui/DiscordIcon";
import { SmartLink } from "../ui/SmartLink";

type FooterLink = { label: string; href: string | null };

const COLUMNS: { title: string; links: FooterLink[] }[] = [
  {
    title: "Product",
    links: [
      { label: "Features", href: "/#features" },
      { label: "Environment", href: "/#environment" },
      { label: "Interface", href: "/#interface" },
      { label: "Changelog", href: "/#changelog" },
    ],
  },
  {
    title: "Get started",
    links: [
      { label: "Get Byte", href: GET_BYTE_URL },
      { label: "Pricing", href: "/#pricing" },
      { label: "Compare plans", href: "/#compare" },
      { label: "Your account", href: "/account" },
    ],
  },
  {
    title: "Help",
    links: [
      { label: "FAQ", href: "/docs#faq" },
      { label: "Support tickets", href: DISCORD_URL },
      { label: "Script hub", href: SCRIPTS_URL },
      { label: "Documentation", href: "/docs" },
    ],
  },
];

export function Footer() {
  const year = new Date().getFullYear();

  return (
    <footer className="relative mt-16 border-t border-white/[0.07]">
      <div
        className="pointer-events-none absolute inset-x-0 top-0 h-px bg-linear-to-r from-transparent via-white/20 to-transparent"
        aria-hidden
      />
      <div className="mx-auto grid grid-cols-1 max-w-7xl gap-12 px-5 py-16 sm:px-6 lg:grid-cols-[minmax(0,1.3fr)_minmax(0,2fr)]">
        <div>
          <SmartLink href="/#top" className="inline-flex items-center gap-2.5" aria-label="Byte home">
            <img src={logo} alt="" className="size-9 scale-[1.7] object-contain" />
            <span className="text-xl font-semibold tracking-tight text-white">Byte</span>
          </SmartLink>
          
          <div className="mt-6 flex flex-wrap items-center gap-3">
            <a
              href={DISCORD_URL}
              target="_blank"
              rel="noopener noreferrer"
              className="inline-flex h-9 items-center gap-2 rounded-full border border-white/10 bg-white/[0.04] px-4 text-sm text-zinc-300 transition-colors hover:border-white/20 hover:text-white"
            >
              <DiscordIcon className="size-4" />
              discord.gg/xbyte
            </a>

          </div>
        </div>

        <div className="grid grid-cols-2 gap-8 sm:grid-cols-3">
          {COLUMNS.map(({ title, links }) => (
            <div key={title}>
              <h3 className="font-mono text-[0.7rem] tracking-[0.16em] text-white/40 uppercase">{title}</h3>
              <ul className="mt-4 space-y-3">
                {links.map(({ label, href }) => (
                  <li key={label}>
                    {href ? (
                      <SmartLink href={href} className="group inline-flex items-center gap-1 text-sm text-white/65 transition-colors hover:text-white">
                        {label}
                        {/^https?:/.test(href) && (
                          <ArrowUpRight className="size-3.5 opacity-0 transition-opacity group-hover:opacity-60" />
                        )}
                      </SmartLink>
                    ) : (
                      <span className="inline-flex items-center gap-2 text-sm text-white/30">
                        {label}
                        <span className="rounded-full border border-white/10 px-1.5 text-[0.6rem] tracking-wide uppercase">Soon</span>
                      </span>
                    )}
                  </li>
                ))}
              </ul>
            </div>
          ))}
        </div>
      </div>

      <div className="border-t border-white/[0.05]">
        <div className="mx-auto flex max-w-7xl flex-col gap-3 px-5 py-6 text-xs text-white/35 sm:flex-row sm:items-center sm:justify-between sm:px-6">
          <p>© {year} Byte. All rights reserved.</p>
          <nav aria-label="Legal" className="flex items-center gap-4 text-white/55">
            <SmartLink href="/privacy" className="transition-colors hover:text-white">Privacy</SmartLink>
            <SmartLink href="/terms" className="transition-colors hover:text-white">Terms</SmartLink>
          </nav>
          <p>Byte is not affiliated with, endorsed by or sponsored by Roblox Corporation.</p>
        </div>
      </div>
    </footer>
  );
}
