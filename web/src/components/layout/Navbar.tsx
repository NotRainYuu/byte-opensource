import { ChevronDown, Home, Menu, User, X } from "lucide-react";
import { useEffect, useState } from "react";
import logo from "@assets/logo.png";
import { DISCORD_URL, INSTALLER_WORKINK_URL } from "@/config/site";
import { useAccountName } from "@/lib/accountName";
import { GET_BYTE_URL } from "@/lib/links";
import { useRouter } from "@/lib/router";
import { SmartLink } from "../ui/SmartLink";

interface SubMenuItem {
  label: string;
  href: string;
  desc?: string;
  external?: boolean;
}

interface NavMenuItem {
  title: string;
  items: SubMenuItem[];
}

const MENU_ITEMS: NavMenuItem[] = [
  {
    title: "Products",
    items: [
      { label: "Byte executor", desc: "Flagship Windows executor built for speed", href: "/#top" },
      { label: "Byte External", desc: "Lightweight & secure external execution", href: "/get/external" },
    ],
  },
  {
    title: "Docs",
    items: [
      { label: "Documentation", desc: "API Reference & Quick Start Guide", href: "/docs" },
      { label: "Quick Start & FAQ", desc: "Getting started & common solutions", href: "/docs#faq" },
      { label: "API Reference", desc: "Full Luau environment & custom libraries", href: "/docs#environment" },
    ],
  },
  {
    title: "Download",
    items: [
      { label: "Get Free Key", desc: "Claim your daily execution key", href: GET_BYTE_URL },
      { label: "Direct Download", desc: "Download the Byte installer", href: INSTALLER_WORKINK_URL ?? "/download", external: !!INSTALLER_WORKINK_URL },
      { label: "Changelog", desc: "See latest releases & improvements", href: "/#changelog" },
    ],
  },
  {
    title: "Pricing",
    items: [
      { label: "Plans & Tiers", desc: "Compare Free and Pro features", href: "/#pricing" },
      { label: "Resellers", desc: "Join our official reseller network", href: "/reseller" },
    ],
  },
  {
    title: "Community",
    items: [
      { label: "Discord Server", desc: "Join our active community & chat", href: DISCORD_URL, external: true },
      { label: "Terms of Service", desc: "Read our rules & usage policy", href: "/terms" },
      { label: "Privacy Policy", desc: "How your data is protected", href: "/privacy" },
    ],
  },
];

export function Navbar() {
  const { path } = useRouter();
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);
  const [activeDropdown, setActiveDropdown] = useState<string | null>(null);
  const [mobileExpanded, setMobileExpanded] = useState<Record<string, boolean>>({});
  const accountName = useAccountName();
  const accountLabel = accountName ?? (accountName === null ? "Sign in" : "Account");

  useEffect(() => {
    setMobileMenuOpen(false);
    setActiveDropdown(null);
  }, [path]);

  
  useEffect(() => {
    if (!mobileMenuOpen) return;
    const root = document.documentElement;
    const prev = root.style.overflow;
    root.style.overflow = "hidden";
    const onKey = (e: KeyboardEvent) => e.key === "Escape" && setMobileMenuOpen(false);
    window.addEventListener("keydown", onKey);
    return () => {
      root.style.overflow = prev;
      window.removeEventListener("keydown", onKey);
    };
  }, [mobileMenuOpen]);

  const toggleMobileSubmenu = (title: string) => {
    setMobileExpanded((prev) => ({
      ...prev,
      [title]: !prev[title],
    }));
  };

  return (
    <header className="sticky top-0 z-50 w-full h-[60px] bg-black text-white px-4 sm:px-8">
      <div className="mx-auto flex h-full w-full max-w-7xl items-center justify-between">
        {}
        <div className="flex items-center gap-7 lg:gap-9">
          {}
          <SmartLink
            href="/#top"
            className="flex items-center gap-2 transition-opacity duration-200 hover:opacity-85 select-none pr-1"
            aria-label="Byte Logo"
          >
            <img src={logo} alt="Byte" className="size-8 scale-[1.7] object-contain" />
            <span className="text-lg font-bold tracking-tight text-white ml-1">Byte</span>
          </SmartLink>

          {}
          <nav className="hidden md:flex items-center gap-1.5 lg:gap-2">
            {MENU_ITEMS.map((menu) => {
              const isOpen = activeDropdown === menu.title;
              return (
                <div
                  key={menu.title}
                  className="relative"
                  onMouseEnter={() => setActiveDropdown(menu.title)}
                  onMouseLeave={() => setActiveDropdown(null)}
                >
                  <button
                    type="button"
                    className={`group flex items-center gap-1.5 px-3 py-2 text-sm font-medium transition-all duration-200 select-none cursor-pointer ${
                      isOpen ? "text-white opacity-100" : "text-white/80 hover:text-white hover:opacity-100"
                    }`}
                  >
                    <span>{menu.title}</span>
                    <ChevronDown
                      className={`size-3.5 text-white/60 transition-transform duration-200 ease-out group-hover:text-white ${
                        isOpen ? "rotate-180 text-white" : ""
                      }`}
                    />
                  </button>

                  {}
                  {isOpen && (
                    <div className="absolute top-full left-0 pt-2 z-50 w-64">
                      <div className="rounded-xl border border-white/10 bg-[#0a0a0a]/95 p-2 shadow-2xl backdrop-blur-xl">
                        {menu.items.map((subItem) => (
                          <SmartLink
                            key={subItem.label}
                            href={subItem.href}
                            target={subItem.external ? "_blank" : undefined}
                            rel={subItem.external ? "noreferrer" : undefined}
                            className="group/item flex flex-col rounded-lg px-3 py-2 transition-colors hover:bg-white/[0.07]"
                          >
                            <span className="text-sm font-medium text-zinc-200 transition-colors group-hover/item:text-white">
                              {subItem.label}
                            </span>
                            {subItem.desc && (
                              <span className="text-xs text-zinc-500 transition-colors group-hover/item:text-zinc-400 mt-0.5">
                                {subItem.desc}
                              </span>
                            )}
                          </SmartLink>
                        ))}
                      </div>
                    </div>
                  )}
                </div>
              );
            })}
          </nav>
        </div>

        {}
        <div className="flex items-center gap-3 sm:gap-4">
          <SmartLink
            href="/"
            className="hidden sm:flex items-center gap-1.5 text-sm font-medium text-white/80 transition-all duration-200 hover:text-white select-none px-2.5 py-1 rounded-full hover:bg-white/5"
            aria-label="Home"
          >
            <Home className="size-4 text-white/70" />
            <span>Home</span>
          </SmartLink>

          <SmartLink
            href="/account"
            aria-label={accountName ? `Account (${accountName})` : accountLabel}
            className="flex items-center gap-2 text-sm font-medium text-white/85 transition-all duration-200 hover:text-white hover:opacity-100 select-none"
          >
            <span className="grid size-7 place-items-center rounded-full bg-white/10 text-white/90">
              <User className="size-3.5" />
            </span>
            <span className="hidden max-w-[9rem] truncate sm:inline">{accountLabel}</span>
          </SmartLink>

          {}
          <button
            type="button"
            onClick={() => setMobileMenuOpen((open) => !open)}
            aria-label={mobileMenuOpen ? "Close menu" : "Open menu"}
            className="grid size-9 place-items-center rounded-lg text-zinc-400 transition-colors hover:bg-white/10 hover:text-white md:hidden"
          >
            {mobileMenuOpen ? <X className="size-5" /> : <Menu className="size-5" />}
          </button>
        </div>
      </div>

      {}
      {mobileMenuOpen && (
        <div className="md:hidden fixed inset-x-0 top-[60px] bottom-0 bg-black/95 backdrop-blur-2xl z-40 overflow-y-auto px-6 py-6 border-t border-white/10">
          <div className="space-y-4">
            {MENU_ITEMS.map((menu) => {
              const isExpanded = !!mobileExpanded[menu.title];
              return (
                <div key={menu.title} className="border-b border-white/5 pb-3">
                  <button
                    type="button"
                    onClick={() => toggleMobileSubmenu(menu.title)}
                    className="flex w-full items-center justify-between py-2 text-base font-medium text-white"
                  >
                    <span>{menu.title}</span>
                    <ChevronDown
                      className={`size-4 text-zinc-400 transition-transform duration-200 ${
                        isExpanded ? "rotate-180 text-white" : ""
                      }`}
                    />
                  </button>

                  {isExpanded && (
                    <div className="mt-2 space-y-2 pl-4">
                      {menu.items.map((subItem) => (
                        <SmartLink
                          key={subItem.label}
                          href={subItem.href}
                          target={subItem.external ? "_blank" : undefined}
                          rel={subItem.external ? "noreferrer" : undefined}
                          onNavigate={() => setMobileMenuOpen(false)}
                          className="block rounded-lg py-1.5 text-sm text-zinc-400 transition-colors hover:text-white"
                        >
                          <div className="font-medium text-zinc-300">{subItem.label}</div>
                          {subItem.desc && <div className="text-xs text-zinc-500 mt-0.5">{subItem.desc}</div>}
                        </SmartLink>
                      ))}
                    </div>
                  )}
                </div>
              );
            })}

            <div className="pt-4 space-y-2">
              <SmartLink
                href="/"
                onNavigate={() => setMobileMenuOpen(false)}
                className="flex items-center justify-center gap-2 rounded-xl border border-white/10 bg-white/5 py-3 text-sm font-semibold text-white transition-colors hover:bg-white/10"
              >
                <Home className="size-4" />
                Home
              </SmartLink>

              <SmartLink
                href="/account"
                onNavigate={() => setMobileMenuOpen(false)}
                className="flex items-center justify-center gap-2 rounded-xl bg-white/10 py-3 text-sm font-semibold text-white transition-colors hover:bg-white/20"
              >
                <User className="size-4" />
                {accountName ? `Account (${accountName})` : accountLabel}
              </SmartLink>
            </div>
          </div>
        </div>
      )}
    </header>
  );
}
