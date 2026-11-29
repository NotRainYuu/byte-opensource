import {
  Braces,
  Fingerprint,
  Network,
  PanelsTopLeft,
  RefreshCw,
  Rocket,
  ShieldBan,
  Waypoints,
  type LucideIcon,
} from "lucide-react";
import { LIBRARY_COUNT } from "./environment";

export type Feature = {
  id: string;
  icon: LucideIcon;
  eyebrow: string;
  title: string;
  description: string;

  tags?: string[];

  size?: "wide" | "tall" | "normal";
};

export const BLOCKED_API_COUNT = 133;

export const FEATURES: Feature[] = [
  {

    id: "environment",
    icon: Braces,
    eyebrow: "Scripting",
    title: "A complete Luau environment",
    description: `Closures, metatables, debug, signals, reflection, filesystem, HTTP, WebSocket, crypt, input and Drawing, registered as ${LIBRARY_COUNT} libraries the scripts you already use expect.`,
    tags: ["hookfunction", "getgc", "hookmetamethod", "getconnections", "Drawing.new"],
    size: "wide",
  },
  {

    id: "raknet",
    icon: Network,
    eyebrow: "Networking",
    title: "RakNet send hooks",
    description:
      "Inspect every outgoing packet before it leaves the client. Read it as a string, buffer or byte array, rewrite it with SetData, or drop it with Block.",
    tags: ["raknet.add_send_hook", "raknet.send"],
    size: "tall",
  },
  {

    id: "guardrails",
    icon: ShieldBan,
    eyebrow: "Guardrails",
    title: "Sensitive APIs blocked",
    description: `${BLOCKED_API_COUNT} Roblox methods covering purchases, Robux balance, abuse reports, outfit changes, browser windows and internal HTTP are refused when an executed script calls them.`,
  },
  {

    id: "auto-inject",
    icon: Rocket,
    eyebrow: "Launcher",
    title: "Auto-inject",
    description:
      "Turn it on once and Byte attaches whenever Roblox starts, waiting until the client window is up and the process has settled.",
  },
  {

    id: "updates",
    icon: RefreshCw,
    eyebrow: "Launcher",
    title: "Automatic updates",
    description:
      "The launcher checks for a new build on startup and every 30 minutes, stages the download, and applies it with a single restart.",
  },
  {

    id: "editor",
    icon: PanelsTopLeft,
    eyebrow: "Interface",
    title: "Editor built for scripting",
    description:
      "Monaco-powered Luau editing with tabs, Ctrl+Enter to run, a built-in script library and a live console that streams script output.",
    tags: ["Monaco", "Tabs", "Console", "Script library"],
    size: "wide",
  },
  {

    id: "licensing",
    icon: Fingerprint,
    eyebrow: "Licensing",
    title: "Server-checked, HWID-bound keys",
    description:
      "Keys bind to your machine on first use and are validated by Byte's license server, with a rotating session token renewed every 10 seconds.",
    size: "wide",
  },
  {

    id: "teleport",
    icon: Waypoints,
    eyebrow: "Scripting",
    title: "Survives teleports",
    description: "Queue scripts with queue_on_teleport and Byte replays them in the next place automatically.",
  },
];
