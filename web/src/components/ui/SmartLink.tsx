import type { AnchorHTMLAttributes, ReactNode } from "react";
import { linkProps, useLinkHandler } from "@/lib/links";

type SmartLinkProps = Omit<AnchorHTMLAttributes<HTMLAnchorElement>, "href"> & {
  href: string;
  children: ReactNode;

  onNavigate?: () => void;
};

export function SmartLink({ href, children, onNavigate, onClick, ...rest }: SmartLinkProps) {
  const handle = useLinkHandler();

  return (
    <a
      href={href}
      {...linkProps(href)}
      {...rest}
      onClick={(event) => {
        onClick?.(event);
        handle(href, onNavigate)(event);
      }}
    >
      {children}
    </a>
  );
}
