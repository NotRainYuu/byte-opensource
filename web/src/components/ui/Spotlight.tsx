import type { HTMLAttributes, PointerEvent, ReactNode } from "react";

type SpotlightProps = HTMLAttributes<HTMLDivElement> & { children: ReactNode };

export function Spotlight({ children, className = "", onPointerMove, ...rest }: SpotlightProps) {
  const track = (event: PointerEvent<HTMLDivElement>) => {
    const rect = event.currentTarget.getBoundingClientRect();
    event.currentTarget.style.setProperty("--mx", `${event.clientX - rect.left}px`);
    event.currentTarget.style.setProperty("--my", `${event.clientY - rect.top}px`);
    onPointerMove?.(event);
  };

  return (
    <div {...rest} onPointerMove={track} className={`spotlight ${className}`}>
      {children}
    </div>
  );
}
