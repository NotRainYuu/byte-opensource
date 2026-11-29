import { Bell, Play } from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { DISCORD_URL } from "@/config/site";
import { PRODUCT_VIDEO } from "@/content/media";
import { Button } from "../ui/Button";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export function Video() {
  const { title, description, src, embedUrl, poster, duration } = PRODUCT_VIDEO;
  const [playing, setPlaying] = useState(false);
  const videoRef = useRef<HTMLVideoElement>(null);

  useEffect(() => {
    const v = videoRef.current;
    if (!playing || !v) return;
    v.focus({ preventScroll: true });
    v.play().catch(() => {

    });
  }, [playing]);

  const playButton = (
    <button
      type="button"
      onClick={() => setPlaying(true)}
      className="group absolute inset-0 cursor-pointer"
      aria-label={`Play ${title}${duration ? ` (${duration})` : ""}`}
    >
      {poster ? <img src={poster} alt="" className="size-full object-cover" /> : <PosterBackdrop />}
      <PlayOverlay title={title} duration={duration} />
    </button>
  );

  return (
    <section id="video" aria-labelledby="video-title" className="mx-auto max-w-6xl px-5 py-20 sm:px-6 sm:py-28">
      <SectionHeading id="video-title" eyebrow="Walkthrough" title="Interface & Runtime Execution" description={description} />

      <Reveal delay={0.12} className="mt-14">
        <div className="relative">
          <div className="pointer-events-none absolute -inset-6 rounded-[3rem] bg-white/[0.04] blur-3xl" aria-hidden />
          <div className="relative aspect-video overflow-hidden rounded-3xl border border-white/10 bg-zinc-950 shadow-[0_30px_80px_-20px_rgb(0_0_0/0.9)]">
            {src ? (
              playing ? (
                <video
                  ref={videoRef}
                  src={src}
                  poster={poster}
                  controls
                  playsInline
                  preload="auto"
                  className="size-full bg-black object-contain"
                  aria-label={title}
                />
              ) : (
                playButton
              )
            ) : embedUrl ? (
              playing ? (
                <iframe
                  src={`${embedUrl}${embedUrl.includes("?") ? "&" : "?"}autoplay=1`}
                  title={title}
                  className="size-full"
                  allow="autoplay; encrypted-media; picture-in-picture; fullscreen"
                  referrerPolicy="strict-origin-when-cross-origin"
                />
              ) : (
                playButton
              )
            ) : (
              <ComingSoon title={title} />
            )}
          </div>
        </div>
      </Reveal>
    </section>
  );
}

function PosterBackdrop() {
  return (
    <div className="absolute inset-0 bg-[radial-gradient(ellipse_at_30%_20%,rgba(255,255,255,0.08),transparent_55%),radial-gradient(ellipse_at_80%_90%,rgba(255,255,255,0.03),transparent_50%)]">
      <div className="bg-grid absolute inset-0 opacity-40" />
    </div>
  );
}

function PlayOverlay({ title, duration }: { title: string; duration?: string }) {
  return (
    <div className="absolute inset-0 flex items-end bg-linear-to-t from-black/80 via-black/20 to-transparent p-4 transition-colors duration-300 group-hover:from-black/60 sm:p-7">
      <span className="flex items-center gap-3.5 sm:gap-4">
        <span className="grid size-12 shrink-0 place-items-center rounded-full bg-white text-black shadow-[0_0_0_8px_rgba(255,255,255,0.1)] transition-transform duration-300 group-hover:scale-105 group-focus-visible:scale-105 sm:size-16">
          <Play className="ml-0.5 size-5 fill-current sm:size-6" />
        </span>
        <span className="text-left">
          <span className="hidden text-lg font-medium text-white sm:block">{title}</span>
          {duration && <span className="font-mono text-xs text-zinc-400">{duration}</span>}
        </span>
      </span>
    </div>
  );
}

function ComingSoon({ title }: { title: string }) {
  return (
    <div className="absolute inset-0">
      <PosterBackdrop />
      <div className="relative flex h-full flex-col items-center justify-center gap-6 px-6 text-center">
        <span className="relative grid size-16 place-items-center rounded-full border border-white/15 bg-white/[0.06] text-white/70 backdrop-blur sm:size-20">
          <span className="absolute inset-0 animate-ping rounded-full border border-white/30 [animation-duration:2.5s]" />
          <Play className="ml-1 size-7 sm:size-8" />
        </span>
        <div>
          <p className="text-lg font-medium text-white sm:text-xl">{title}</p>
          <p className="mt-1.5 text-sm text-zinc-400">Technical walkthrough being prepared.</p>
        </div>
        <Button href={DISCORD_URL} icon={Bell} variant="ghost" size="sm">
          Get notified in Discord
        </Button>
      </div>
    </div>
  );
}
