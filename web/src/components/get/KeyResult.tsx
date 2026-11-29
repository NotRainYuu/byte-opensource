import { ArrowLeft, Check, Copy, Download as DownloadIcon, RefreshCw } from "lucide-react";
import { useState, type ReactNode } from "react";
import { DISCORD_URL, GET_BYTE_PATH, GET_EXTERNAL_PATH } from "@/config/site";
import type { KeyClaim } from "@/lib/api";
import { formatDateTime } from "@/lib/format";
import type { Product } from "@/lib/getByte";
import { isSafeTicketUrl } from "@/lib/installer";
import { Alert } from "../ui/Alert";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Spinner } from "../ui/Spinner";




const START_AGAIN: Record<Product, string> = { executor: GET_BYTE_PATH, external: GET_EXTERNAL_PATH };
const APP_NAME: Record<Product, string> = { executor: "Byte", external: "Byte External" };

export function ClaimShell({ eyebrow, children }: { eyebrow: string; children: ReactNode }) {
  return (
    <section className="relative flex min-h-[80svh] items-center justify-center overflow-hidden px-5 pt-28 pb-16 text-center">
      <div className="bg-grid pointer-events-none absolute inset-0" aria-hidden />
      <div className="relative mx-auto w-full max-w-xl">
        <p className="font-mono text-xs tracking-widest text-zinc-400 uppercase">{eyebrow}</p>
        {children}
      </div>
    </section>
  );
}

export function Claiming() {
  return (
    <>
      <h1 className="text-gradient mt-3 text-4xl font-semibold tracking-tight sm:text-5xl">Issuing your key</h1>
      <div className="mt-10 flex justify-center text-white/50">
        <Spinner className="size-6" />
      </div>
    </>
  );
}

export function ClaimError({ title, message, product }: { title: string; message: string; product: Product }) {
  return (
    <>
      <h1 className="text-gradient mt-3 text-4xl font-semibold tracking-tight sm:text-5xl">{title}</h1>
      <p className="mx-auto mt-4 max-w-md text-zinc-400">{message}</p>
      <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
        <Button href={START_AGAIN[product]} icon={RefreshCw}>
          Start again
        </Button>
        <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost">
          Discord
        </Button>
      </div>
    </>
  );
}

export function IssuedKey({ claim, product }: { claim: KeyClaim; product: Product }) {
  const [copied, setCopied] = useState(false);
  const key = claim.license.key;
  const download = claim.download && isSafeTicketUrl(claim.download.url) ? claim.download : null;
  const app = APP_NAME[product];

  const copy = async () => {
    try {
      await navigator.clipboard.writeText(key);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 2000);
    } catch {
      setCopied(false);
    }
  };

  return (
    <>
      <h1 className="text-gradient mt-3 text-4xl font-semibold tracking-tight sm:text-5xl">Your key is ready</h1>
      <p className="mx-auto mt-4 max-w-md text-zinc-400">
        Valid until {formatDateTime(claim.license.expires_at)}. It locks to the first PC that activates it.
      </p>

      <div className="surface mx-auto mt-9 flex max-w-md items-center gap-3 rounded-2xl p-3 pl-5 text-left">
        <code className="min-w-0 flex-1 truncate font-mono text-base text-white select-all sm:text-lg">{key}</code>
        <button
          type="button"
          onClick={copy}
          className="inline-flex h-10 shrink-0 items-center gap-1.5 rounded-full bg-white px-4 text-sm font-semibold text-black transition-colors hover:bg-zinc-200"
        >
          {copied ? <Check className="size-4" /> : <Copy className="size-4" />}
          {copied ? "Copied" : "Copy"}
        </button>
      </div>

      <Alert tone="warning" className="mx-auto mt-4 max-w-md text-left">
        This page shows the key once. Copy it now: after a refresh or once you leave, it can't be shown again.
      </Alert>

      <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
        {download && (
          <Button href={download.url} icon={DownloadIcon}>
            Download {product === "external" ? "Byte External" : "installer"}
          </Button>
        )}
        <Button href="/" icon={ArrowLeft} variant="ghost">
          Back to home
        </Button>
      </div>
      <p className="mx-auto mt-6 max-w-sm text-xs text-zinc-500">
        {product === "external"
          ? "Run the installer, open Byte External, choose Use a license key, paste the key and press Activate."
          : `Open ${app}, paste the key into the license prompt, and press Activate.`}
        {download && " The download link works once and expires in 10 minutes."}
      </p>
    </>
  );
}
