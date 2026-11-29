import accountShot from "@assets/screens/account.png";
import activationShot from "@assets/screens/activation.png";
import executorShot from "@assets/screens/executor.png";
import libraryShot from "@assets/screens/library.png";
import settingsShot from "@assets/screens/settings.png";
import trailerPoster from "@assets/video/byte-trailer-poster.jpg";
import trailer from "@assets/video/byte-trailer.mp4";

export type WireframeKind = "editor" | "library" | "console" | "account" | "settings";

export type Callout = {

  x: number;
  y: number;
  label: string;
};

export type Screenshot = {
  id: string;

  label: string;
  title: string;
  description: string;

  points: string[];
  src?: string;
  alt?: string;

  callouts?: Callout[];

  wireframe?: WireframeKind;
};

export const HERO_SCREENSHOT: { src: string; alt: string } | null = null;

export const SCREENSHOTS: Screenshot[] = [
  {
    id: "editor",
    label: "Execution",
    title: "Write and run without leaving the editor",
    description:
      "The execution page is a Monaco editor with Luau highlighting and tabs. Output from the attached session streams in right below it.",
    points: ["Tabs with independent undo history", "Run with Ctrl+Enter", "Live output under the editor"],
    src: executorShot,
    alt: "Byte execution page: Monaco editor with an untitled.lua tab, Run, Inject, Paste and Clear buttons, and the output log showing an attached Roblox session.",
    wireframe: "editor",
  },
  {
    id: "library",
    label: "Script library",
    title: "Common scripts, one click away",
    description: "A built-in library of popular and Byte-made scripts that load straight into the editor.",
    points: ["Infinite Yield and Dex Explorer", "Byte scripts for Rivals, Da Hood and Hypershot", "UNC Test and Print Env for diagnostics"],
    src: libraryShot,
    alt: "Byte script library: a searchable grid of eight scripts including Infinite Yield, Byte Universal, Byte Rivals and Dex Explorer.",
    wireframe: "library",
  },
  {
    id: "activation",
    label: "Activation",
    title: "Activate once, then forget about it",
    description:
      "The first launch asks for your Byte key and binds it to this computer. No key yet? A free 24-hour key is one checkpoint away.",
    points: ["Key binds to your PC on first activation", "Free 24-hour key through work.ink", "Unlocks on its own once the checkpoint is done"],
    src: activationShot,
    alt: "Byte license activation screen with a license key field, an Activate button and a button to get a free 24-hour key.",
  },
  {
    id: "account",
    label: "Account",
    title: "Your license at a glance",
    description: "The account page shows the active key, tier, machine binding and linked Discord account.",
    points: ["Key, tier and HWID status", "Link Discord from the launcher", "Sign out removes the local license file"],
    src: accountShot,
    alt: "Byte account page showing a Premium tier badge, the masked license key, the hardware ID, Discord link and sign out controls.",
    wireframe: "account",
  },
  {
    id: "settings",
    label: "Settings",
    title: "Set it once",
    description: "Toggle auto-inject and auto-update, and see which build you're on against the latest release.",
    points: ["Auto-inject on Roblox launch", "Auto-update on startup and every 30 minutes", "Force-close a stuck Roblox in one click"],
    src: settingsShot,
    alt: "Byte settings page with injection, editor and update sections, including auto-inject and auto-update toggles.",
    wireframe: "settings",
  },
];

export type ProductVideo = {
  title: string;
  description: string;

  src?: string;

  embedUrl?: string;
  poster?: string;

  duration?: string;
};

export const PRODUCT_VIDEO: ProductVideo = {
  title: "Byte trailer",
  description: "A one-minute look at Byte and the tools it gives your Luau scripts.",
  src: trailer,

  poster: trailerPoster,
  duration: "1:12",
};
