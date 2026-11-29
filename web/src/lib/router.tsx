import { createContext, useCallback, useContext, useEffect, useMemo, useState, type ReactNode } from "react";

type Location = { path: string; search: string; hash: string };

type RouterValue = Location & {
  navigate: (to: string, options?: { replace?: boolean }) => void;
};

const RouterContext = createContext<RouterValue | null>(null);

const normalize = (path: string) => (path.length > 1 ? path.replace(/\/+$/, "") : path) || "/";

const readLocation = (): Location => {
  if (typeof window !== "undefined" && window.location.protocol === "file:") {
    const rawHash = window.location.hash;
    let path = "/";
    let hash = "";
    if (rawHash.startsWith("#/")) {
      const parts = rawHash.slice(1).split("#");
      path = parts[0] || "/";
      hash = parts[1] ? `#${parts[1]}` : "";
    } else if (rawHash.startsWith("#")) {
      hash = rawHash;
    }
    return {
      path,
      search: window.location.search,
      hash,
    };
  }
  return {
    path: normalize(window.location.pathname),
    search: window.location.search,
    hash: window.location.hash,
  };
};

export function RouterProvider({ children }: { children: ReactNode }) {
  const [location, setLocation] = useState(readLocation);

  useEffect(() => {
    const onPop = () => setLocation(readLocation());
    const onHash = () => setLocation(readLocation());
    window.addEventListener("popstate", onPop);
    window.addEventListener("hashchange", onHash);
    return () => {
      window.removeEventListener("popstate", onPop);
      window.removeEventListener("hashchange", onHash);
    };
  }, []);

  const navigate = useCallback((to: string, { replace = false } = {}) => {
    const rawTarget = to.startsWith("#") ? `/${to}` : to;
    const [pathname, hash] = rawTarget.split("#");
    const targetPath = normalize(pathname);

    
    if (hash && targetPath === location.path) {
      if (hash === "top") {
        window.scrollTo({ top: 0, behavior: "smooth" });
      } else {
        document.getElementById(hash)?.scrollIntoView({ behavior: "smooth", block: "start" });
      }
      if (window.location.protocol === "file:") {
        window.location.hash = targetPath === "/" ? `#${hash}` : `#${targetPath}#${hash}`;
      } else {
        window.history[replace ? "replaceState" : "pushState"](null, "", `#${hash}`);
      }
      return;
    }

    
    if (window.location.protocol === "file:") {
      const newHash = hash ? `#${targetPath}#${hash}` : (targetPath === "/" ? "#/" : `#${targetPath}`);
      window.location.hash = newHash;
      setLocation(readLocation());
      if (hash) {
        requestAnimationFrame(() => {
          if (hash === "top") {
            window.scrollTo({ top: 0, behavior: "smooth" });
          } else {
            document.getElementById(hash)?.scrollIntoView({ behavior: "smooth", block: "start" });
          }
        });
      } else {
        window.scrollTo({ top: 0, behavior: "instant" });
      }
      return;
    }

    let url: URL;
    try {
      url = new URL(to, window.location.href);
    } catch {
      return;
    }
    if (url.protocol !== "http:" && url.protocol !== "https:") {
      return;
    }
    if (url.origin !== window.location.origin) {
      window.location.assign(url.href);
      return;
    }
    const next = url.pathname + url.search + url.hash;
    if (next === window.location.pathname + window.location.search + window.location.hash && !url.hash) return;
    window.history[replace ? "replaceState" : "pushState"](null, "", next);
    setLocation(readLocation());

    if (url.hash) {
      const id = url.hash.slice(1);
      const el = document.getElementById(id);
      if (el) {
        requestAnimationFrame(() => el.scrollIntoView({ behavior: "smooth", block: "start" }));
      }
    }
  }, [location.path]);

  const value = useMemo(() => ({ ...location, navigate }), [location, navigate]);
  return <RouterContext.Provider value={value}>{children}</RouterContext.Provider>;
}

export function useRouter() {
  const value = useContext(RouterContext);
  if (!value) throw new Error("useRouter must be used inside <RouterProvider>");
  return value;
}

export function consumeSearchParams(keys: string[]): Record<string, string> {
  const url = new URL(window.location.href);
  const found: Record<string, string> = {};
  for (const key of keys) {
    const value = url.searchParams.get(key);
    if (value !== null) {
      found[key] = value;
      url.searchParams.delete(key);
    }
  }
  if (Object.keys(found).length) {
    window.history.replaceState(null, "", url.pathname + url.search + url.hash);
  }
  return found;
}
