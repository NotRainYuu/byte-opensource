import sunc from "@assets/sunc.png";

export type Benchmark = {
  id: string;
  label: string;

  method: string;
  result: { value: string; unit?: string; testedOn: string; date: string; sourceUrl?: string } | null;
  badge?: string;
};

export const BENCHMARKS: Benchmark[] = [
  {
    id: "sunc",
    label: "sUNC",
    method: "Public sUNC test suite run in a live server; score is the share of checks passed.",
    result: null,
    badge: sunc,
  },
  {
    id: "unc",
    label: "UNC",
    method: "The bundled \"UNC Test\" script from Byte's script library, run once per build.",
    result: null,
  },
  {
    id: "inject",
    label: "Time to attach",
    method: "From clicking Inject on a settled Roblox client to the console reporting the environment is ready.",
    result: null,
  },
  {
    id: "execute",
    label: "Execution latency",
    method: "Round trip from the editor's Run button to the first print() line appearing in the console.",
    result: null,
  },
];

export type SpecFact = { label: string; value: string; detail: string; source: string };

export const SPEC_FACTS: SpecFact[] = [
  {
    label: "License heartbeat",
    value: "10 s",
    detail: "The executor re-validates its session with the license server on this interval; each heartbeat rotates the token.",
    source: "auth.cpp · kHeartbeatIntervalMs",
  },
  {
    label: "Session lifetime",
    value: "30 s",
    detail: "A session that misses its heartbeats expires server-side within half a minute.",
    source: "byte-license · SESSION_TTL_SECONDS",
  },
  {
    label: "Update checks",
    value: "30 min",
    detail: "With auto-update on, the launcher checks the release manifest on startup and on this interval.",
    source: "ui/index.html · checkUpdate interval",
  },
  {
    label: "Auto-inject settle time",
    value: "10 s",
    detail: "Auto-inject waits for a new Roblox process to settle and show its window before attaching.",
    source: "ByteUI.cpp · kSettleSeconds",
  },
];
