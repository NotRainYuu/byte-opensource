import { motion } from "motion/react";
import type { ComponentType, MouseEvent, ReactNode } from "react";
import { linkProps, useLinkHandler } from "@/lib/links";
import { Spinner } from "./Spinner";

type Variant = "primary" | "ghost" | "subtle" | "danger";
type Size = "sm" | "md" | "lg";

type CommonProps = {
  children: ReactNode;
  icon?: ComponentType<{ className?: string }>;

  trailingIcon?: ComponentType<{ className?: string }>;
  variant?: Variant;
  size?: Size;
  className?: string;

  block?: boolean;
};

type LinkButtonProps = CommonProps & { href: string; onClick?: never; type?: never; disabled?: never; loading?: never };
type ActionButtonProps = CommonProps & {
  href?: undefined;
  onClick?: (event: MouseEvent<HTMLButtonElement>) => void;
  type?: "button" | "submit";
  disabled?: boolean;
  loading?: boolean;
};

export type ButtonProps = LinkButtonProps | ActionButtonProps;

const VARIANTS: Record<Variant, string> = {
  primary:
    "bg-white text-black font-semibold shadow-[0_0_20px_rgba(255,255,255,0.2),inset_0_1px_0_rgba(255,255,255,1)] hover:bg-zinc-200 hover:shadow-[0_0_30px_rgba(255,255,255,0.35)] active:bg-zinc-300",
  ghost: "glass text-white/90 hover:bg-white/10 hover:text-white",
  subtle: "border border-white/10 bg-white/[0.04] text-white/80 hover:border-white/20 hover:bg-white/[0.08] hover:text-white",
  danger: "border border-zinc-700 bg-zinc-900/80 text-zinc-300 hover:border-zinc-500 hover:bg-zinc-800",
};

const SIZES: Record<Size, string> = {
  sm: "h-9 px-4 text-sm gap-1.5",
  md: "h-11 px-5 text-sm gap-2",
  lg: "h-13 px-7 text-base gap-2 sm:h-14 sm:px-8",
};

const BASE =
  "group relative inline-flex select-none items-center justify-center whitespace-nowrap rounded-full font-medium transition-[background-color,border-color,color,box-shadow,opacity] duration-200 disabled:cursor-not-allowed disabled:opacity-50";

const SPRING = { type: "spring", stiffness: 420, damping: 24 } as const;

export function Button(props: ButtonProps) {
  const { children, icon: Icon, trailingIcon: Trailing, variant = "primary", size = "md", className = "", block } = props;
  const handle = useLinkHandler();
  const classes = `${BASE} ${VARIANTS[variant]} ${SIZES[size]} ${block ? "w-full sm:w-auto" : ""} ${className}`;

  const content = (
    <>
      {props.href === undefined && props.loading ? (
        <Spinner className="size-[1.1em]" />
      ) : (
        Icon && <Icon className="size-[1.1em] shrink-0" />
      )}
      <span>{children}</span>
      {Trailing && <Trailing className="size-[1.05em] shrink-0 transition-transform duration-300 group-hover:translate-x-0.5" />}
    </>
  );

  if (props.href !== undefined) {
    return (
      <motion.a
        href={props.href}
        {...linkProps(props.href)}
        onClick={handle(props.href)}
        whileHover={{ scale: 1.03 }}
        whileTap={{ scale: 0.97 }}
        transition={SPRING}
        className={classes}
      >
        {content}
      </motion.a>
    );
  }

  const inactive = props.disabled || props.loading;
  return (
    <motion.button
      type={props.type ?? "button"}
      onClick={props.onClick}
      disabled={inactive}
      aria-busy={props.loading || undefined}
      whileHover={inactive ? undefined : { scale: 1.03 }}
      whileTap={inactive ? undefined : { scale: 0.97 }}
      transition={SPRING}
      className={classes}
    >
      {content}
    </motion.button>
  );
}
