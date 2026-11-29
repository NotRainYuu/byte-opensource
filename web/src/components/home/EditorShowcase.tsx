import { Pause, Play, RotateCcw, Volume2, VolumeX } from "lucide-react";
import { useRef, useState } from "react";
import { motion } from "motion/react";
import posterImg from "@assets/video/byte-trailer-poster.jpg";
import trailerVideo from "@assets/video/byte-trailer.mp4";
import scripthubImg from "@/assets/scripthub-preview.png";

const EASE = [0.16, 1, 0.3, 1] as const;

const BULLET_POINTS = [
  "Monaco Luau Engine — syntax highlighting, intelligent indentation & autocomplete",
  "Instant Injection — sub-millisecond execution directly into client",
  "Integrated Storage — local script repository & workspace caching",
  "Terminal & Diagnostics — live Roblox output streaming and error logging",
];

const SCRIPTHUB_BULLETS = [
  "Access hundreds of curated & verified scripts directly inside Byte",
  "One-click execution & injection without browser copying",
  "Built-in search by game title, creator, and categories",
  "Safe & updated script feeds with patch status indicators",
];

export function EditorShowcase() {
  const videoRef = useRef<HTMLVideoElement>(null);
  const [isPlaying, setIsPlaying] = useState(false);
  const [isMuted, setIsMuted] = useState(false);

  const togglePlay = () => {
    const video = videoRef.current;
    if (!video) return;
    if (video.paused) {
      video.play();
      setIsPlaying(true);
    } else {
      video.pause();
      setIsPlaying(false);
    }
  };

  const toggleMute = (e: React.MouseEvent) => {
    e.stopPropagation();
    const video = videoRef.current;
    if (!video) return;
    video.muted = !video.muted;
    setIsMuted(video.muted);
  };

  const restartVideo = (e: React.MouseEvent) => {
    e.stopPropagation();
    const video = videoRef.current;
    if (!video) return;
    video.currentTime = 0;
    video.play();
    setIsPlaying(true);
  };

  return (
    <section className="relative w-full bg-black py-16 sm:py-32 overflow-hidden">
      {}
      <div
        aria-hidden
        className="pointer-events-none absolute -left-40 top-1/4 h-[35rem] w-[35rem] -translate-y-1/2 rounded-full bg-purple-600/10 blur-[140px]"
      />
      <div
        aria-hidden
        className="pointer-events-none absolute right-10 top-1/2 h-[30rem] w-[30rem] rounded-full bg-indigo-500/10 blur-[140px]"
      />
      <div
        aria-hidden
        className="pointer-events-none absolute left-1/3 bottom-10 h-[28rem] w-[28rem] rounded-full bg-fuchsia-600/10 blur-[150px]"
      />

      <div className="mx-auto max-w-7xl px-6 sm:px-8 space-y-20 sm:space-y-40">
        
        {}
        <div className="grid grid-cols-1 items-center gap-12 lg:grid-cols-12 lg:gap-16">
          
          {}
          <motion.div
            initial={{ opacity: 0, y: 40, filter: "blur(6px)" }}
            whileInView={{ opacity: 1, y: 0, filter: "blur(0px)" }}
            viewport={{ once: true, margin: "-12% 0px" }}
            transition={{ duration: 0.9, ease: EASE }}
            className="relative lg:col-span-7"
          >
            {}
            <div className="group relative overflow-hidden rounded-2xl sm:rounded-3xl border border-white/10 bg-zinc-950/90 shadow-[0_25px_80px_-15px_rgba(0,0,0,0.9)]">
              {}
              <div className="relative aspect-video w-full overflow-hidden bg-black cursor-pointer" onClick={togglePlay}>
                <video
                  ref={videoRef}
                  poster={posterImg}
                  playsInline
                  loop
                  muted={isMuted}
                  className="h-full w-full object-cover transition-transform duration-500 group-hover:scale-[1.01]"
                >
                  <source src={trailerVideo} type="video/mp4" />
                  <source src="./byte-trailer.mp4" type="video/mp4" />
                </video>

                {}
                {!isPlaying && (
                  <div className="absolute inset-0 flex items-center justify-center bg-black/35 backdrop-blur-[2px] transition-all duration-300">
                    <div className="flex size-16 sm:size-20 items-center justify-center rounded-full bg-white/15 border border-white/25 shadow-2xl backdrop-blur-md transition-transform duration-300 hover:scale-110 active:scale-95">
                      <Play className="size-7 sm:size-8 fill-white text-white ml-1" />
                    </div>
                  </div>
                )}

                {}
                <div
                  aria-hidden
                  className="pointer-events-none absolute inset-0 bg-gradient-to-b from-white/[0.05] via-transparent to-black/60"
                />

                {}
                <div className="absolute inset-x-0 bottom-0 flex items-center justify-between p-4 sm:p-5 opacity-90 transition-opacity duration-300">
                  <div className="flex items-center gap-2">
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation();
                        togglePlay();
                      }}
                      className="grid size-9 place-items-center rounded-full bg-white/10 text-white backdrop-blur-md transition-all hover:bg-white/20 hover:scale-105 active:scale-95"
                      aria-label={isPlaying ? "Pause" : "Play"}
                    >
                      {isPlaying ? <Pause className="size-4 fill-white" /> : <Play className="size-4 fill-white ml-0.5" />}
                    </button>
                    <button
                      type="button"
                      onClick={restartVideo}
                      className="grid size-9 place-items-center rounded-full bg-white/10 text-white backdrop-blur-md transition-all hover:bg-white/20 hover:scale-105 active:scale-95"
                      aria-label="Restart"
                    >
                      <RotateCcw className="size-4" />
                    </button>
                  </div>

                  <div className="flex items-center gap-2">
                    <button
                      type="button"
                      onClick={toggleMute}
                      className="grid size-9 place-items-center rounded-full bg-white/10 text-white backdrop-blur-md transition-all hover:bg-white/20 hover:scale-105 active:scale-95"
                      aria-label={isMuted ? "Unmute" : "Mute"}
                    >
                      {isMuted ? <VolumeX className="size-4" /> : <Volume2 className="size-4" />}
                    </button>
                    <div className="rounded-full bg-black/50 px-3 py-1 font-mono text-xs font-medium tracking-wide text-zinc-300 backdrop-blur-md border border-white/5">
                      LIVE PREVIEW
                    </div>
                  </div>
                </div>
              </div>
            </div>
          </motion.div>

          {}
          <motion.div
            initial={{ opacity: 0, y: 40, filter: "blur(6px)" }}
            whileInView={{ opacity: 1, y: 0, filter: "blur(0px)" }}
            viewport={{ once: true, margin: "-12% 0px" }}
            transition={{ duration: 0.9, delay: 0.15, ease: EASE }}
            className="flex flex-col justify-center lg:col-span-5 space-y-6 sm:space-y-8"
          >
            <div>
              <h2 className="text-3xl font-bold tracking-tight text-white sm:text-4xl lg:text-[2.6rem] leading-[1.15]">
                Write Luau like in a Real IDE.
              </h2>
              <p className="mt-4 text-base leading-relaxed text-zinc-400 sm:text-lg">
                Peak executor Byte
              </p>
            </div>

            {}
            <ul className="space-y-3.5 pt-1">
              {BULLET_POINTS.map((item, index) => (
                <motion.li
                  key={item}
                  initial={{ opacity: 0, y: 15 }}
                  whileInView={{ opacity: 1, y: 0 }}
                  viewport={{ once: true }}
                  transition={{ duration: 0.6, delay: 0.25 + index * 0.08, ease: EASE }}
                  className="flex items-start gap-3 text-sm sm:text-base text-zinc-300"
                >
                  <span className="mt-2 size-1.5 shrink-0 rounded-full bg-zinc-500" />
                  <span className="leading-relaxed">{item}</span>
                </motion.li>
              ))}
            </ul>
          </motion.div>

        </div>

        {}
        <div className="grid grid-cols-1 items-center gap-12 lg:grid-cols-12 lg:gap-16">
          
          {}
          <motion.div
            initial={{ opacity: 0, y: 40, filter: "blur(6px)" }}
            whileInView={{ opacity: 1, y: 0, filter: "blur(0px)" }}
            viewport={{ once: true, margin: "-12% 0px" }}
            transition={{ duration: 0.9, ease: EASE }}
            className="flex flex-col justify-center lg:col-span-5 space-y-6 sm:space-y-8 order-2 lg:order-1"
          >
            <div>
              <h2 className="text-3xl font-bold tracking-tight text-white sm:text-4xl lg:text-[2.6rem] leading-[1.15]">
                Built in script hub
              </h2>
              <p className="mt-4 text-base leading-relaxed text-zinc-400 sm:text-lg">
                Find the perfect script without leaving Byte
              </p>
            </div>

            {}
            <ul className="space-y-3.5 pt-1">
              {SCRIPTHUB_BULLETS.map((item, index) => (
                <motion.li
                  key={item}
                  initial={{ opacity: 0, y: 15 }}
                  whileInView={{ opacity: 1, y: 0 }}
                  viewport={{ once: true }}
                  transition={{ duration: 0.6, delay: 0.2 + index * 0.08, ease: EASE }}
                  className="flex items-start gap-3 text-sm sm:text-base text-zinc-300"
                >
                  <span className="mt-2 size-1.5 shrink-0 rounded-full bg-zinc-500" />
                  <span className="leading-relaxed">{item}</span>
                </motion.li>
              ))}
            </ul>
          </motion.div>

          {}
          <motion.div
            initial={{ opacity: 0, y: 40, filter: "blur(6px)" }}
            whileInView={{ opacity: 1, y: 0, filter: "blur(0px)" }}
            viewport={{ once: true, margin: "-12% 0px" }}
            transition={{ duration: 0.9, delay: 0.15, ease: EASE }}
            className="relative lg:col-span-7 order-1 lg:order-2"
          >
            {}
            <div className="group relative overflow-hidden border border-white/10 bg-zinc-950/90 shadow-[0_25px_80px_-15px_rgba(0,0,0,0.9)]">
              <img
                src={scripthubImg}
                alt="Byte Built-in Script Hub"
                className="w-full h-auto object-cover transition-transform duration-500 group-hover:scale-[1.01]"
              />
              {}
              <div
                aria-hidden
                className="pointer-events-none absolute inset-0 bg-gradient-to-t from-black/50 via-transparent to-white/[0.04]"
              />
            </div>
          </motion.div>

        </div>

      </div>
    </section>
  );
}
