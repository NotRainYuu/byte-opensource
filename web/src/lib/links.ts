import type { MouseEvent } from "react";
import { GET_BYTE_PATH, GET_EXTERNAL_PATH } from "@/config/site";
import { openGetByte } from "./getByte";
import { useRouter } from "./router";

export const isExternal = (href: string) => new RegExp("^https?:\\/\\/", "i").test(href) || href.startsWith("//");
export const isSafeUrl = (href: string) => !/^(?:javascript|data|vbscript):/i.test(href.trim());

export function linkProps(href: string) {
  return isExternal(href) ? { target: "_blank", rel: "noopener noreferrer" } : {};
}

export const GET_BYTE_URL = GET_BYTE_PATH;
export const GET_EXTERNAL_URL = GET_EXTERNAL_PATH;

export function useLinkHandler() {
  const { path, navigate } = useRouter();

  return (href: string, after?: () => void) => (event: MouseEvent) => {
    if (isExternal(href) || event.defaultPrevented) return after?.();
    if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;

    const target = href.startsWith("#") ? `/${href}` : href;
    const [pathname, hash] = target.split("#");
    event.preventDefault();
    after?.();

    if (pathname === GET_BYTE_PATH && path !== GET_BYTE_PATH) {
      openGetByte("executor");
      return;
    }
    if (pathname === GET_EXTERNAL_PATH && path !== GET_EXTERNAL_PATH) {
      openGetByte("external");
      return;
    }

    
    if (hash) {
      
      if (path === pathname || (pathname === "/" && path === "/")) {
        if (hash === "top") {
          window.scrollTo({ top: 0, behavior: "smooth" });
        } else {
          document.getElementById(hash)?.scrollIntoView({ behavior: "smooth", block: "start" });
        }
        if (window.location.protocol === "file:") {
          window.location.hash = pathname === "/" ? `#${hash}` : `#${pathname}#${hash}`;
        } else {
          window.history.pushState(null, "", `#${hash}`);
        }
        return;
      }
    }

    navigate(target);
  };
}
