export type ChangeKind = "new" | "improved" | "fixed" | "security";

export type ChangelogEntry = {
  version: string;

  date: string;
  title: string;

  roblox?: string;
  changes: { kind: ChangeKind; text: string }[];
};

export const CHANGELOG: ChangelogEntry[] = [
  {
    version: "1.0.0",
    date: "2026-09-30",
    title: "Initial release",
    roblox: "v649",
    changes: [
      { kind: "new", text: "Redesigned launcher with a Monaco editor, tabs, script library and live console." },
      { kind: "new", text: "Link your key to Discord from the launcher's Account page." },
      { kind: "new", text: "Automatic updates: checks on startup and every 30 minutes, applies on restart." },
      { kind: "new", text: "Free 24-hour keys through a work.ink checkpoint, bound to your PC." },
      { kind: "new", text: "Auto-inject when Roblox starts." },
      { kind: "security", text: "License checks moved to Byte's own server, with rotating session tokens." },
    ],
  },
];
