import { ArrowLeft } from "lucide-react";
import { DISCORD_URL } from "@/config/site";
import { Button } from "@/components/ui/Button";
import { DiscordIcon } from "@/components/ui/DiscordIcon";

export default function NotFound() {
  return (
    <section className="relative flex min-h-[80svh] items-center justify-center overflow-hidden px-5 pt-28 text-center">
      <div className="bg-grid pointer-events-none absolute inset-0" aria-hidden />
      <div className="relative">
        <p className="font-mono text-sm text-brand-300">404</p>
        <h1 className="text-gradient mt-3 text-5xl font-semibold tracking-tight sm:text-6xl">Nothing here</h1>
        <p className="mx-auto mt-4 max-w-sm text-white/55">That page doesn't exist, or it moved. Head back home or ask in the Discord.</p>
        <div className="mt-9 flex flex-col justify-center gap-3 sm:flex-row">
          <Button href="/" icon={ArrowLeft}>
            Back to home
          </Button>
          <Button href={DISCORD_URL} icon={DiscordIcon} variant="ghost">
            Discord
          </Button>
        </div>
      </div>
    </section>
  );
}
