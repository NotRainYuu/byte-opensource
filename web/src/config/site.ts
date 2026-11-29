export const DISCORD_URL = "https://discord.gg/xbyte";

export const INSTALLER_WORKINK_URL: string | null = "https://work.ink/29Zj/byte-executor-download";

export const INSTALLER_LANDING = "/download";

export const DOWNLOAD_URL: string = INSTALLER_WORKINK_URL ?? INSTALLER_LANDING;



export const GET_BYTE_PATH = "/get";


export const GET_EXTERNAL_PATH = "/get/external";




export const EXTERNAL_WORKINK_URL: string | null = "https://work.ink/29Zj/byte-external-download";



export const EXTERNAL_DIRECT_DOWNLOAD = "/api/v1/download/external";

export const VERSION_MANIFEST_URL = "https://api.projectbyte.cc/version";

export const SCRIPTS_URL: string | null = null;
export const ALT_GEN_URL: string | null = null;
export const DOCS_URL: string | null = null;

export const API_BASE: string | null = (() => {
  const raw = import.meta.env.VITE_API_BASE?.trim();
  return raw ? raw.replace(/\/+$/, "") : null;
})();

export const ACCOUNTS_ENABLED = API_BASE !== null;

export const AURORA_COLORS = ["#09090b", "#3f3f46", "#d4d4d8"] as const;

export const BRAND = {
  name: "Byte",
  tagline: "Engineered for Luau.",
  description:
    "Byte is a native Luau script execution environment for Roblox on Windows: featuring a complete runtime standard library, tabbed Monaco editor, automatic updates, and hardware-bound licensing.",
} as const;

export type NavLink = { label: string; href: string };

export const NAV_LINKS: NavLink[] = [
  { label: "Features", href: "/#features" },
  { label: "Environment", href: "/#environment" },
  { label: "Interface", href: "/#interface" },
  { label: "Pricing", href: "/#pricing" },
  { label: "External", href: "/#external" },
  { label: "FAQ", href: "/#faq" },
];
