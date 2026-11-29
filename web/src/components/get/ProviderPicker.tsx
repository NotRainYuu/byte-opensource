import { ArrowRight, ExternalLink } from "lucide-react";
import { useState, type ReactNode } from "react";
import { ACCOUNTS_ENABLED, EXTERNAL_WORKINK_URL, INSTALLER_LANDING, INSTALLER_WORKINK_URL } from "@/config/site";
import { api, ApiError } from "@/lib/api";
import type { Product } from "@/lib/getByte";
import { Alert } from "../ui/Alert";
import { Spinner } from "../ui/Spinner";
import workinkLogo from "@/assets/providers/workink.png";
import lootlabsLogo from "@/assets/providers/lootlabs.png";





const COPY: Record<Product, { workink: string; lootlabs: string; lootlabsUnavailable: string }> = {
  executor: {
    workink: "One checkpoint, then the installer downloads. Get your free 24h key from the launcher's Get Key button.",
    lootlabs: "Finish the LootLabs steps and come back to a free 24h key plus the installer download. The key is shown once.",
    lootlabsUnavailable: "Couldn't start LootLabs. Try again.",
  },
  external: {
    workink: "One checkpoint, then you come back to a free 24h key plus the Byte External installer. The key is shown once.",
    lootlabs: "Finish the LootLabs steps and come back to a free 24h key plus the Byte External installer. The key is shown once.",
    lootlabsUnavailable: "Couldn't start LootLabs for Byte External. Try again.",
  },
};

export function ProviderPicker({ product = "executor", onLeave }: { product?: Product; onLeave?: () => void }) {
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const copy = COPY[product];
  const workinkHref = product === "external" ? EXTERNAL_WORKINK_URL : INSTALLER_WORKINK_URL ?? INSTALLER_LANDING;

  const startLootlabs = async () => {
    setBusy(true);
    setError(null);
    try {
      const { url } = await api.lootlabsStart(product);
      window.location.assign(url);
    } catch (e) {
      setBusy(false);
      setError(e instanceof ApiError ? e.message : copy.lootlabsUnavailable);
    }
  };

  return (
    <div>
      <div className="grid gap-3">
        {workinkHref ? (
          <ProviderCard
            as="a"
            href={workinkHref}
            onClick={onLeave}
            imageSrc={workinkLogo}
            name="work.ink"
            detail={copy.workink}
            trailing={<ExternalLink className="size-4" />}
          />
        ) : (
          <ProviderCard
            as="button"
            onClick={() => {}}
            disabled
            imageSrc={workinkLogo}
            name="work.ink"
            detail="Not available yet. Use LootLabs for now."
            trailing={<ExternalLink className="size-4" />}
          />
        )}
        <ProviderCard
          as="button"
          onClick={startLootlabs}
          disabled={busy || !ACCOUNTS_ENABLED}
          imageSrc={lootlabsLogo}
          name="LootLabs"
          detail={copy.lootlabs}
          trailing={busy ? <Spinner className="size-4" /> : <ArrowRight className="size-4" />}
        />
      </div>
      {error && (
        <Alert tone="danger" className="mt-4">
          {error}
        </Alert>
      )}
      <p className="mt-5 text-xs text-white/40">
        Free keys last 24 hours and lock to the first PC that uses them. Ad blockers and some VPNs can stop either provider from finishing.
      </p>
    </div>
  );
}

type CardProps = {
  imageSrc: string;
  name: string;
  detail: string;
  trailing: ReactNode;
} & (
  | { as: "a"; href: string; onClick?: () => void; disabled?: never }
  | { as: "button"; onClick: () => void; disabled?: boolean; href?: never }
);

const CARD =
  "group flex w-full items-center gap-4 rounded-2xl border border-white/10 bg-white/[0.03] p-4 text-left transition-colors hover:border-white/25 hover:bg-white/[0.07] disabled:cursor-not-allowed disabled:opacity-50 sm:p-5";

function ProviderCard(props: CardProps) {
  const { imageSrc, name, detail, trailing } = props;
  const body = (
    <>
      <span className="grid size-12 shrink-0 place-items-center overflow-hidden rounded-xl border border-white/10 bg-black/40 p-1.5 shadow-inner">
        <img src={imageSrc} alt={name} className="size-full object-contain rounded-lg" />
      </span>
      <span className="min-w-0 flex-1">
        <span className="block font-medium text-white">{name}</span>
        <span className="mt-0.5 block text-sm text-white/50">{detail}</span>
      </span>
      <span className="shrink-0 text-white/40 transition-colors group-hover:text-white">{trailing}</span>
    </>
  );

  if (props.as === "a") {
    return (
      <a href={props.href} target="_blank" rel="noopener noreferrer" onClick={props.onClick} className={CARD}>
        {body}
      </a>
    );
  }
  return (
    <button type="button" onClick={props.onClick} disabled={props.disabled} className={CARD}>
      {body}
    </button>
  );
}
