import CursorGrid from "@/components/ui/CursorGrid";
import bytePreview from "@/assets/byte-preview.png";

export function Hero() {
  return (
    <section
      id="top"
      aria-labelledby="hero-title"
      className="relative flex flex-col items-center justify-start overflow-hidden bg-black pt-14 pb-12 sm:min-h-[100svh] sm:pt-28 sm:pb-24"
    >
      {}
      <div className="absolute inset-0 z-0 pointer-events-none">
        <CursorGrid
          cellSize={60}
          color="#ffffff"
          gridColor="#ffffff"
          highlight="area"
          gridStyle="lines"
          radius={140}
          holdTime={400}
          fadeDuration={800}
          fillOpacity={0.05}
          gridOpacity={0.06}
          spotlight={0.5}
          ambient={0.02}
          clickPulse
          lightMode={false}
        />
      </div>

      {}
      <div
        aria-hidden
        className="pointer-events-none absolute left-1/2 top-32 h-[32rem] w-[46rem] -translate-x-1/2 rounded-full bg-indigo-600/[0.08] blur-[140px]"
      />

      <div className="relative z-10 mx-auto flex w-full max-w-6xl flex-col items-center px-4 text-center sm:px-6 pointer-events-none">
        {}
        <h1
          id="hero-title"
          className="text-balance text-[clamp(2.4rem,11vw,6.5rem)] sm:whitespace-nowrap leading-[1.02] font-semibold tracking-tight select-none"
        >
          <span className="text-white">Run your </span>
          <span className="bg-gradient-to-r from-white via-zinc-200 to-zinc-400 bg-clip-text text-transparent">
            script
          </span>
        </h1>

        {}
        <p className="mt-4 max-w-xl text-base sm:mt-6 sm:text-lg leading-relaxed text-pretty text-zinc-400 sm:text-xl select-none">
          Peak executor Byte
        </p>

        {}
        <div className="relative mt-8 w-full max-w-5xl sm:mt-16 pointer-events-auto">
          {}
          <div
            aria-hidden
            className="pointer-events-none absolute inset-x-8 top-10 -bottom-8 rounded-full bg-indigo-500/10 blur-3xl opacity-60"
          />

          {}
          <div className="relative mx-auto overflow-hidden shadow-[0_30px_90px_rgba(0,0,0,0.9)]">
            <img
              src={bytePreview}
              alt="Byte App Interface"
              className="block w-full h-auto object-contain select-none"
              loading="eager"
            />
          </div>
        </div>
      </div>
    </section>
  );
}
