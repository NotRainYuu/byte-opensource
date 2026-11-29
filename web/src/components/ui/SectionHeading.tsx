import type { ReactNode } from "react";
import { Reveal } from "./Reveal";

type SectionHeadingProps = {
  eyebrow?: string;
  title: ReactNode;
  description?: ReactNode;
  align?: "center" | "left";
  id?: string;
  children?: ReactNode;
};

export function SectionHeading({ eyebrow, title, description, align = "center", id, children }: SectionHeadingProps) {
  const centered = align === "center";

  return (
    <Reveal className={centered ? "mx-auto max-w-3xl text-center" : "max-w-2xl"}>
      {eyebrow && <Eyebrow centered={centered}>{eyebrow}</Eyebrow>}
      <h2 id={id} className="text-[2.1rem] leading-[1.08] font-semibold tracking-tight text-white text-balance sm:text-5xl">
        {title}
      </h2>
      {description && (
        <p className={`mt-5 text-base text-pretty text-zinc-400 sm:text-lg ${centered ? "mx-auto max-w-2xl" : ""}`}>
          {description}
        </p>
      )}
      {children && <div className={`mt-8 flex flex-wrap gap-3 ${centered ? "justify-center" : ""}`}>{children}</div>}
    </Reveal>
  );
}

export function Eyebrow({ children, centered = false }: { children: ReactNode; centered?: boolean }) {
  return (
    <div
      className={`mb-4 flex items-center gap-2 font-mono text-[0.7rem] font-medium tracking-[0.18em] text-zinc-400 uppercase ${centered ? "justify-center" : ""}`}
    >
      {children}
    </div>
  );
}
