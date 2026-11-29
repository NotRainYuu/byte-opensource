import { Code, Cog, ScrollText, SquareTerminal, UserRound } from "lucide-react";
import type { JSX } from "react";
import type { WireframeKind } from "@/content/media";

const NAV: { kind: WireframeKind; label: string; icon: typeof Code }[] = [
  { kind: "editor", label: "Execution", icon: Code },
  { kind: "library", label: "Library", icon: ScrollText },
  { kind: "console", label: "Console", icon: SquareTerminal },
  { kind: "account", label: "Account", icon: UserRound },
  { kind: "settings", label: "Settings", icon: Cog },
];

const LIBRARY = ["Infinite Yield", "Byte Universal", "Byte Da Hood", "Byte Hypershot", "Byte Rivals", "Dex Explorer", "UNC Test", "Print Env"];

const Bar = ({ w, tone = "bg-white/10" }: { w: string; tone?: string }) => (
  <span className={`block h-1.5 rounded-full ${tone}`} style={{ width: w }} />
);

function Editor() {
  const lines: [string, string][] = [
    ["18%", "bg-brand-400/50"],
    ["42%", "bg-white/12"],
    ["0%", ""],
    ["30%", "bg-sky-300/35"],
    ["55%", "bg-white/12"],
    ["48%", "bg-emerald-300/30"],
    ["22%", "bg-white/12"],
    ["0%", ""],
    ["36%", "bg-brand-400/40"],
    ["60%", "bg-white/12"],
  ];
  return (
    <div className="flex h-full flex-col">
      <div className="flex gap-1.5 border-b border-white/[0.06] px-3 pt-2.5">
        <span className="rounded-t-md border border-b-0 border-white/10 bg-white/[0.05] px-2.5 py-1 font-mono text-[0.6rem] text-white/60">
          untitled.lua
        </span>
        <span className="px-2 py-1 font-mono text-[0.6rem] text-white/25">+</span>
      </div>
      <div className="flex-1 space-y-2.5 px-4 py-4">
        {lines.map(([w, tone], i) => (
          <div key={i} className="flex items-center gap-3">
            <span className="w-3 text-right font-mono text-[0.5rem] text-white/20">{i + 1}</span>
            {w !== "0%" && <Bar w={w} tone={tone} />}
          </div>
        ))}
      </div>
      <div className="flex items-center justify-end gap-2 border-t border-white/[0.06] px-3 py-2.5">
        <span className="rounded-md border border-white/10 px-2.5 py-1 text-[0.6rem] text-white/50">Clear</span>
        <span className="rounded-md bg-brand-500/70 px-3 py-1 text-[0.6rem] text-white">Run</span>
      </div>
    </div>
  );
}

function Library() {
  return (
    <div className="grid h-full grid-cols-2 content-start gap-2 p-4 sm:grid-cols-4">
      {LIBRARY.map((name) => (
        <div key={name} className="rounded-lg border border-white/[0.07] bg-white/[0.03] p-2.5">
          <span className="grid size-6 place-items-center rounded-md bg-brand-500/25 font-mono text-[0.5rem] text-brand-200">
            {name
              .split(" ")
              .map((w) => w[0])
              .join("")
              .slice(0, 2)}
          </span>
          <p className="mt-2 truncate text-[0.6rem] text-white/60">{name}</p>
          <Bar w="70%" tone="bg-white/[0.07]" />
        </div>
      ))}
    </div>
  );
}

function Console() {
  const rows: [string, string][] = [
    ["bg-white/35", "62%"],
    ["bg-white/35", "40%"],
    ["bg-amber-300/70", "54%"],
    ["bg-white/35", "34%"],
    ["bg-rose-400/70", "70%"],
    ["bg-white/35", "46%"],
    ["bg-white/35", "28%"],
  ];
  return (
    <div className="space-y-3 p-4 font-mono">
      {rows.map(([dot, w], i) => (
        <div key={i} className="flex items-center gap-2.5">
          <span className="text-[0.5rem] text-white/20">12:0{i}</span>
          <span className={`size-1.5 rounded-full ${dot}`} />
          <Bar w={w} tone="bg-white/[0.09]" />
        </div>
      ))}
    </div>
  );
}

function Rows({ rows }: { rows: { label: string; value?: string; toggle?: boolean }[] }) {
  return (
    <div className="space-y-2 p-4">
      {rows.map(({ label, value, toggle }) => (
        <div key={label} className="flex items-center justify-between rounded-lg border border-white/[0.06] bg-white/[0.025] px-3 py-2.5">
          <span className="text-[0.62rem] text-white/60">{label}</span>
          {toggle === undefined ? (
            <span className="font-mono text-[0.58rem] text-white/35">{value}</span>
          ) : (
            <span className={`flex h-3.5 w-6 items-center rounded-full p-0.5 ${toggle ? "justify-end bg-brand-500/70" : "bg-white/15"}`}>
              <span className="size-2.5 rounded-full bg-white" />
            </span>
          )}
        </div>
      ))}
    </div>
  );
}

const PAGES: Record<WireframeKind, () => JSX.Element> = {
  editor: Editor,
  library: Library,
  console: Console,
  account: () => (
    <Rows
      rows={[
        { label: "License Key", value: "BYTE-••••-••••" },
        { label: "Tier", value: "user" },
        { label: "HWID", value: "bound" },
        { label: "Discord", value: "not linked" },
      ]}
    />
  ),
  settings: () => (
    <Rows
      rows={[
        { label: "Auto-inject on Roblox launch", toggle: false },
        { label: "Auto-update", toggle: true },
        { label: "Current version", value: "1.0.0" },
        { label: "Latest available", value: "1.0.0" },
      ]}
    />
  ),
};

export function InterfaceWireframe({ kind, caption = "Screenshot coming soon" }: { kind: WireframeKind; caption?: string }) {
  const Page = PAGES[kind];

  return (
    <div className="relative flex aspect-[16/10] w-full overflow-hidden bg-[radial-gradient(ellipse_at_top_right,rgb(109_59_255/0.12),transparent_60%)]">
      <nav className="hidden w-[22%] shrink-0 flex-col gap-1 border-r border-white/[0.06] p-2.5 sm:flex" aria-hidden>
        {NAV.map(({ kind: k, label, icon: Icon }) => (
          <span
            key={k}
            className={`flex items-center gap-2 rounded-md px-2 py-1.5 text-[0.6rem] ${
              k === kind ? "bg-white/[0.07] text-white" : "text-white/35"
            }`}
          >
            <Icon className={`size-3 ${k === kind ? "text-brand-300" : ""}`} />
            {label}
          </span>
        ))}
        <span className="mt-auto rounded-md border border-white/[0.06] px-2 py-1.5 text-[0.55rem] text-white/30">Discord Support</span>
      </nav>
      <div className="min-w-0 flex-1" aria-hidden>
        <Page />
      </div>
      <span className="absolute right-3 bottom-3 rounded-full border border-white/10 bg-ink/80 px-2.5 py-1 font-mono text-[0.6rem] tracking-wide text-white/45 backdrop-blur">
        {caption}
      </span>
    </div>
  );
}
