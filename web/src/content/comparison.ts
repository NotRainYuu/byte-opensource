import { ACCOUNTS_ENABLED } from "@/config/site";
import { LIBRARY_COUNT } from "./environment";

export type CellValue = true | false | string;

export type ComparisonColumn = {
  id: string;
  name: string;
  caption?: string;
  highlight?: boolean;

  external?: boolean;
  values: Record<string, CellValue>;
};

export type ComparisonRow = { id: string; label: string; hint?: string };
export type ComparisonGroup = { label: string; rows: ComparisonRow[] };

export const COMPARISON_GROUPS: ComparisonGroup[] = [
  {
    label: "Access",
    rows: [
      { id: "duration", label: "Duration" },
      { id: "how", label: "How you get a key" },
      { id: "checkpoint", label: "Ad checkpoint", hint: "work.ink, one offer per key" },
      { id: "renewal", label: "Renewal" },
    ],
  },
  {
    label: "Executor",
    rows: [
      { id: "env", label: `Full Luau environment (${LIBRARY_COUNT} libraries)` },
      { id: "raknet", label: "RakNet send hooks" },
      { id: "drawing", label: "Drawing API" },
      { id: "websocket", label: "WebSocket client" },
      { id: "guardrails", label: "Sensitive Roblox APIs blocked" },
    ],
  },
  {
    label: "Launcher",
    rows: [
      { id: "editor", label: "Monaco editor with tabs" },
      { id: "autoinject", label: "Auto-inject" },
      { id: "autoupdate", label: "Automatic updates" },
      { id: "library", label: "Built-in script library" },
    ],
  },
  {
    label: "Account",
    rows: [
      { id: "hwid", label: "HWID-bound key" },
      { id: "hwidreset", label: "HWID reset", hint: "Through a Discord support ticket" },
      { id: "discord", label: "Link Discord" },
      { id: "dashboard", label: "Web account dashboard" },
    ],
  },
];

const SHARED_EXECUTOR = {
  env: true,
  raknet: true,
  drawing: true,
  websocket: true,
  guardrails: true,
  editor: true,
  autoinject: true,
  autoupdate: true,
  library: true,
  hwid: true,
  discord: true,
  dashboard: ACCOUNTS_ENABLED ? true : "Coming soon",
} satisfies Record<string, CellValue>;

export const COMPARISON_COLUMNS: ComparisonColumn[] = [
  {
    id: "free",
    name: "Byte Free",
    caption: "24-hour key",
    values: {
      ...SHARED_EXECUTOR,
      duration: "24 hours",
      how: "In the launcher",
      checkpoint: true,
      renewal: "New key after expiry",
      hwidreset: false,
    },
  },
  {
    id: "paid",
    name: "Byte",
    caption: "Weekly · Monthly · Lifetime",
    highlight: true,
    values: {
      ...SHARED_EXECUTOR,
      duration: "7 days to lifetime",
      how: "Discord ticket",
      checkpoint: false,
      renewal: "Through a ticket",
      hwidreset: true,
    },
  },
];
