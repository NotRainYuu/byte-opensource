import { ArrowRight } from "lucide-react";
import { DISCORD_URL } from "@/config/site";
import { GET_BYTE_URL } from "@/lib/links";
import { useLatestRelease } from "@/lib/release";
import { Button } from "../ui/Button";
import { DiscordIcon } from "../ui/DiscordIcon";
import { Reveal } from "../ui/Reveal";

export function Download() {
  const { release } = useLatestRelease();
  const live = release && release.source === "manifest";

  return (
    <section id="download" aria-labelledby="download-title" className="mx-auto max-w-7xl px-5 py-16 sm:px-6 sm:py-24">
      <Reveal>
        <div className="relative overflow-hidden rounded-3xl border border-white/10 bg-zinc-950 px-6 py-24 text-center sm:py-28">
          <div className="relative z-10">
            <h2 id="download-title" className="text-[2.6rem] leading-[1.05] font-semibold tracking-tight text-white text-balance sm:text-7xl">
              <span className="block">Deploy Byte for Windows.</span>
              <span className="mt-2 block">Engineered Without Compromise.</span>
            </h2>
            <p className="mx-auto mt-6 max-w-lg text-lg text-zinc-400">
              Native x64 Luau runtime with Monaco workspace, packet monitoring, and automated lifecycle delivery.
            </p>
            <div className="mt-11 flex flex-col justify-center gap-4 sm:flex-row sm:gap-4">
              <Button href={GET_BYTE_URL} size="lg" trailingIcon={ArrowRight}>
                Download Installer
              </Button>
              <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost" size="lg">
                Discord Community
              </Button>
            </div>
            <p className="mt-7 text-sm text-zinc-500">
              Windows 10 / 11 (64-bit). Incremental background updater.
            </p>
            {live && (
              <p className="mt-2 font-mono text-xs text-zinc-600">
                Current build: v{release.version}
                {release.roblox ? ` · Target Roblox ${release.roblox}` : ""}
              </p>
            )}
          </div>
        </div>
      </Reveal>
    </section>
  );
}
