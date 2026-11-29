import { animate, motion, useInView, useMotionValue, useReducedMotion, useTransform } from "motion/react";
import { useEffect, useRef } from "react";

export function StatValue({ value }: { value: string }) {
  const [, digits, suffix = ""] = value.match(/^(\d+)(.*)$/) ?? [];
  const ref = useRef<HTMLSpanElement>(null);
  const inView = useInView(ref, { once: true, margin: "-15% 0px" });
  const reduce = useReducedMotion();
  const count = useMotionValue(0);
  const rounded = useTransform(count, Math.round);

  useEffect(() => {
    if (!digits || !inView) return;
    if (reduce) {
      count.set(Number(digits));
      return;
    }
    const controls = animate(count, Number(digits), { duration: 1.8, ease: [0.16, 1, 0.3, 1] });
    return controls.stop;
  }, [digits, inView, count, reduce]);

  if (!digits) return <span>{value}</span>;

  return (
    <span ref={ref} aria-label={value}>
      <motion.span aria-hidden>{rounded}</motion.span>
      <span aria-hidden>{suffix}</span>
    </span>
  );
}
