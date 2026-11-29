import { AlertCircle, ArrowLeft, CheckCircle2, Download as DownloadIcon, RefreshCw } from "lucide-react";
import { useCallback, useEffect, useRef, useState } from "react";
import { Button } from "@/components/ui/Button";
import { DiscordIcon } from "@/components/ui/DiscordIcon";
import { DISCORD_URL } from "@/config/site";
import { formatBytes, mintInstallerTicket, shortHash, type TicketError, type TicketResponse } from "@/lib/installer";
import { useLatestRelease } from "@/lib/release";

type Phase =
  | { kind: "requesting" }
  | { kind: "ready";    ticket: TicketResponse; auto: boolean }
  | { kind: "launched"; ticket: TicketResponse }
  | { kind: "error";    error: TicketError };

export default function Download() {
  const { release } = useLatestRelease();
  const [phase, setPhase] = useState<Phase>({ kind: "requesting" });
  const autoNavRef = useRef<number | null>(null);

  const requestTicket = useCallback(async (auto: boolean) => {
    setPhase({ kind: "requesting" });
    const params = new URLSearchParams(window.location.search);
    const workinkToken = params.get("workink") ?? params.get("w") ?? null;
    const result = await mintInstallerTicket({ workinkToken });

    if ("kind" in result) {
      setPhase({ kind: "error", error: result });
      return;
    }
    setPhase({ kind: "ready", ticket: result, auto });
  }, []);

  useEffect(() => {
    requestTicket(true);
  }, [requestTicket]);

  useEffect(() => {
    if (phase.kind !== "ready" || !phase.auto) return;
    autoNavRef.current = window.setTimeout(() => {
      window.location.href = phase.ticket.url;
      setPhase({ kind: "launched", ticket: phase.ticket });
    }, 650);
    return () => {
      if (autoNavRef.current != null) window.clearTimeout(autoNavRef.current);
    };
  }, [phase]);

  const beginDownload = (ticket: TicketResponse) => {
    if (autoNavRef.current != null) window.clearTimeout(autoNavRef.current);
    window.location.href = ticket.url;
    setPhase({ kind: "launched", ticket });
  };

  return (
    <section className="relative flex min-h-[80svh] items-center justify-center overflow-hidden px-5 pt-28 pb-16 text-center">
      <div className="bg-grid pointer-events-none absolute inset-0" aria-hidden />
      <div className="relative mx-auto max-w-xl">
        <p className="font-mono text-xs tracking-widest text-zinc-400 uppercase">BYTE INSTALLER</p>
        <HeadlineForPhase phase={phase} />
        <SubtextForPhase phase={phase} />

        <Actions phase={phase} onDownload={beginDownload} onRetry={() => requestTicket(false)} />

        <InstallerFacts phase={phase} releaseVersion={release?.version ?? null} />

        <p className="mx-auto mt-10 max-w-sm text-xs text-zinc-500">
          Problems?{" "}
          <a
            href={DISCORD_URL}
            target="_blank"
            rel="noopener noreferrer"
            className="inline-flex items-center gap-1 underline hover:text-white"
          >
            <DiscordIcon className="size-3" />
            Ask in the Discord
          </a>
          .
        </p>

        <SystemRequirements />
      </div>
    </section>
  );
}

function HeadlineForPhase({ phase }: { phase: Phase }) {
  const title = (() => {
    switch (phase.kind) {
      case "requesting": return "Preparing your download…";
      case "ready":      return "Download ready";
      case "launched":   return "Download started";
      case "error":      return titleForError(phase.error);
    }
  })();
  return (
    <h1 className="text-gradient mt-3 text-5xl font-semibold tracking-tight sm:text-6xl">
      {title}
    </h1>
  );
}

function SubtextForPhase({ phase }: { phase: Phase }) {
  const text = (() => {
    switch (phase.kind) {
      case "requesting":
        return "Issuing a one-time download link. This takes a second.";
      case "ready":
        return "Your installer link is ready. The download should start on its own — use the button if nothing happens.";
      case "launched":
        return "If the browser prompted for save, pick a location and keep this tab open until it finishes. Not seeing a prompt? Request a new link.";
      case "error":
        return messageForError(phase.error);
    }
  })();
  return <p className="mx-auto mt-4 max-w-md text-zinc-400">{text}</p>;
}

function titleForError(err: TicketError): string {
  switch (err.kind) {
    case "network":           return "Can't reach the download service";
    case "unavailable":       return "Download service is offline";
    case "rate_limited":      return "Too many download requests";
    case "misconfigured":     return "Installer is temporarily unavailable";
    case "workink_required":  return "Please complete the ad step";
    case "workink_invalid":   return "That ad link didn't check out";
    default:                  return "Something went wrong";
  }
}

function messageForError(err: TicketError): string {
  switch (err.kind) {
    case "network":           return "The ticket API didn't respond. Check your connection and try again.";
    case "unavailable":       return "Our download service is down right now. Try again in a minute, or grab the installer from the Discord.";
    case "rate_limited":      return `Try again in about ${Math.ceil(err.retryAfterSeconds / 10) * 10}s. Shared networks and VPNs trip this faster.`;
    case "misconfigured":     return "An installer artifact isn't configured on the server yet. Hop into the Discord for a manual link.";
    case "workink_required":  return "The free download requires completing the ad flow first. Head back to the start and try again.";
    case "workink_invalid":   return "The ad token on this URL has already been used or expired. Start the download flow fresh.";
    default:                  return err.detail || `The server returned ${err.status}. Try again or reach out on Discord.`;
  }
}

function Actions({
  phase, onDownload, onRetry,
}: {
  phase: Phase;
  onDownload: (ticket: TicketResponse) => void;
  onRetry: () => void;
}) {
  if (phase.kind === "requesting") {
    return (
      <div className="mt-9 flex justify-center gap-3">
        <Button href="/" icon={ArrowLeft} variant="ghost">Back to home</Button>
      </div>
    );
  }
  if (phase.kind === "ready" || phase.kind === "launched") {
    const label = phase.kind === "launched" ? "Download again" : "Download installer";
    return (
      <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
        <button
          type="button"
          onClick={() => onDownload(phase.ticket)}
          className="group relative inline-flex h-13 select-none items-center justify-center gap-2 rounded-full bg-white px-7 text-base font-semibold whitespace-nowrap text-black shadow-[0_0_25px_rgba(255,255,255,0.25)] transition-[background-color,color,box-shadow] duration-200 hover:bg-zinc-200 sm:h-14 sm:px-8"
        >
          {phase.kind === "launched" ? <CheckCircle2 className="size-5" /> : <DownloadIcon className="size-5" />}
          {label}
        </button>
        <Button href="/" icon={ArrowLeft} variant="ghost">Back to home</Button>
      </div>
    );
  }

  return (
    <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
      <button
        type="button"
        onClick={onRetry}
        className="group relative inline-flex h-13 select-none items-center justify-center gap-2 rounded-full bg-white px-7 text-base font-semibold whitespace-nowrap text-black shadow-[0_0_25px_rgba(255,255,255,0.25)] transition-[background-color,color,box-shadow] duration-200 hover:bg-zinc-200 sm:h-14 sm:px-8"
      >
        <RefreshCw className="size-5" />
        Try again
      </button>
      <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost">Join the Discord</Button>
    </div>
  );
}

function InstallerFacts({ phase, releaseVersion }: { phase: Phase; releaseVersion: string | null }) {
  if (phase.kind === "error") return null;
  const ticket = phase.kind === "ready" || phase.kind === "launched" ? phase.ticket : null;

  const filename = ticket?.filename ?? "ByteInstaller.exe";
  const size = formatBytes(ticket?.size ?? null);
  const hash = shortHash(ticket?.sha256 ?? null);
  const installerVersion = ticket?.version ?? null;

  return (
    <dl className="mx-auto mt-10 grid max-w-md grid-cols-2 gap-x-6 gap-y-3 text-left text-sm">
      <dt className="text-white/40">File</dt>
      <dd className="font-mono text-white/80">{filename}</dd>
      {size && <>
        <dt className="text-white/40">Size</dt>
        <dd className="font-mono text-white/80">{size}</dd>
      </>}
      {installerVersion && <>
        <dt className="text-white/40">Installer</dt>
        <dd className="font-mono text-white/80">v{installerVersion}</dd>
      </>}
      {releaseVersion && <>
        <dt className="text-white/40">Byte release</dt>
        <dd className="font-mono text-white/80">v{releaseVersion}</dd>
      </>}
      {hash && <>
        <dt className="text-white/40">SHA-256</dt>
        <dd className="font-mono text-xs text-white/60" title={ticket?.sha256 ?? ""}>{hash}</dd>
      </>}
    </dl>
  );
}

function SystemRequirements() {
  return (
    <details className="mx-auto mt-10 max-w-md text-left text-sm text-white/55">
      <summary className="cursor-pointer list-none text-white/75 marker:hidden">
        Requirements & troubleshooting
      </summary>
      <ul className="mt-3 space-y-2 text-white/55">
        <li>Windows 10 or 11, 64-bit. 32-bit Windows is not supported.</li>
        <li>500 MB free on the system drive for the pinned Roblox client.</li>
        <li>Microsoft Edge WebView2 runtime — the installer offers it if missing.</li>
        <li>Visual C++ 2015–2022 x64 runtime — same, offered automatically.</li>
        <li className="flex gap-2 text-white/40">
          <AlertCircle className="mt-0.5 size-4 shrink-0" />
          <span>
            Virtualization-Based Security / Hyper-V can trip Themida into a
            "debugger found" error. The installer prints the fix if detected.
          </span>
        </li>
      </ul>
    </details>
  );
}
