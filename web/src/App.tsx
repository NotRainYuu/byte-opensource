import { AnimatePresence, motion, MotionConfig } from "motion/react";
import { Suspense, useEffect, useLayoutEffect } from "react";
import { Footer } from "./components/layout/Footer";
import { Navbar } from "./components/layout/Navbar";
import { ErrorBoundary } from "./components/ui/ErrorBoundary";
import { Spinner } from "./components/ui/Spinner";
import { ToastProvider } from "./components/ui/Toast";
import { RouterProvider, useRouter } from "./lib/router";
import { GetByteModal } from "./components/get/GetByteModal";
import Home from "./pages/Home";

import Account from "./pages/Account";
import PasswordReset from "./pages/PasswordReset";
import NotFound from "./pages/NotFound";
import Download from "./pages/Download";
import Docs from "./pages/Docs";
import GetByte from "./pages/GetByte";
import LootlabsClaim from "./pages/LootlabsClaim";
import ExternalWorkinkClaim from "./pages/ExternalWorkinkClaim";
import Admin from "./pages/Admin";
import Reseller from "./pages/Reseller";
import Privacy from "./pages/Privacy";
import Terms from "./pages/Terms";

const TITLES: Record<string, string> = {
  "/": "Run your script · Byte",
  "/docs": "Documentation · Byte",
  "/account": "Account · Byte",
  "/account/reset": "Reset password · Byte",
  "/download": "Download · Byte",
  "/get": "Get Byte · Byte",
  "/get/lootlabs": "Free key · Byte",
  "/get/external": "Get Byte External · Byte",
  "/get/external/lootlabs": "Free key · Byte External",
  "/get/external/workink": "Free key · Byte External",
  "/admin": "Admin · Byte",
  "/reseller": "Reseller panel · Byte",
  "/privacy": "Privacy Policy · Byte",
  "/terms": "Terms of Service · Byte",
};

export default function App() {
  return (
    <RouterProvider>
      <MotionConfig reducedMotion="user">
        <ToastProvider>
          <a
            href="#main"
            className="fixed top-3 left-3 z-[100] -translate-y-20 rounded-full bg-white px-4 py-2 text-sm font-semibold text-black transition-transform focus:translate-y-0"
          >
            Skip to content
          </a>
          <Navbar />
          <ScrollManager />
          <main id="main" tabIndex={-1} className="outline-none">
            <RoutesWithBoundary />
          </main>
          <Footer />
          <GetByteModal />
        </ToastProvider>
      </MotionConfig>
    </RouterProvider>
  );
}



function RoutesWithBoundary() {
  const { path } = useRouter();
  return (
    <ErrorBoundary resetKey={path}>
      <Routes />
    </ErrorBoundary>
  );
}

function Routes() {
  const { path } = useRouter();

  useEffect(() => {
    document.title = TITLES[path] ?? "Page not found · Byte";
  }, [path]);

  const page =
    path === "/" ? <Home />
    : path === "/docs" ? <Docs />
    : path === "/account" ? <Account />
    : path === "/account/reset" ? <PasswordReset />
    : path === "/download" ? <Download />
    : path === "/get" ? <GetByte />
    : path === "/get/lootlabs" ? <LootlabsClaim />
    : path === "/get/external" ? <GetByte product="external" />
    : path === "/get/external/lootlabs" ? <LootlabsClaim product="external" />
    : path === "/get/external/workink" ? <ExternalWorkinkClaim />
    : path === "/admin" ? <Admin />
    : path === "/reseller" ? <Reseller />
    : path === "/privacy" ? <Privacy />
    : path === "/terms" ? <Terms />
    : <NotFound />;

  return (
    <Suspense
      fallback={
        <div className="grid min-h-[80svh] place-items-center text-white/40">
          <Spinner className="size-6" />
        </div>
      }
    >
      <AnimatePresence mode="wait">
        <motion.div
          key={path}
          initial={{ opacity: 0, y: 30, filter: "blur(6px)" }}
          animate={{ opacity: 1, y: 0, filter: "blur(0px)" }}
          exit={{ opacity: 0, y: -20, filter: "blur(4px)" }}
          transition={{ duration: 0.45, ease: [0.16, 1, 0.3, 1] }}
          className="w-full"
        >
          {page}
        </motion.div>
      </AnimatePresence>
    </Suspense>
  );
}

function ScrollManager() {
  const { path, hash } = useRouter();

  useLayoutEffect(() => {
    if ("scrollRestoration" in history) history.scrollRestoration = "manual";
  }, []);

  useEffect(() => {
    if (!hash) {
      window.scrollTo(0, 0);
      return;
    }

    let frame = 0;
    let tries = 0;
    const seek = () => {
      const el = document.getElementById(decodeURIComponent(hash.slice(1)));
      if (el) {
        el.scrollIntoView({ block: "start" });
      } else if (tries++ < 60) {
        frame = requestAnimationFrame(seek);
      }
    };
    frame = requestAnimationFrame(seek);
    return () => cancelAnimationFrame(frame);
  }, [path, hash]);

  return null;
}
