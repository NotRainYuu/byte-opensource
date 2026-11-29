import { Component, type ReactNode } from "react";
import { DISCORD_URL } from "@/config/site";

// Keeps a crash in one page from blanking the whole site. Reset by changing `resetKey` (the path).
export class ErrorBoundary extends Component<{ resetKey: string; children: ReactNode }, { failed: boolean }> {
  state = { failed: false };

  static getDerivedStateFromError() {
    return { failed: true };
  }

  componentDidUpdate(prev: { resetKey: string }) {
    if (prev.resetKey !== this.props.resetKey && this.state.failed) this.setState({ failed: false });
  }

  componentDidCatch(error: unknown) {
    console.error(error);
  }

  render() {
    if (!this.state.failed) return this.props.children;
    return (
      <div className="mx-auto flex min-h-[70svh] max-w-lg flex-col items-center justify-center px-5 pt-24 text-center">
        <h1 className="text-2xl font-semibold tracking-tight text-white">This page hit an error</h1>
        <p className="mt-3 text-white/55">Reload to try again. If it keeps happening, tell us in the Discord.</p>
        <div className="mt-6 flex gap-3">
          <button
            type="button"
            onClick={() => window.location.reload()}
            className="rounded-full bg-white px-5 py-2 text-sm font-semibold text-black hover:bg-white/90"
          >
            Reload
          </button>
          <a href={DISCORD_URL} target="_blank" rel="noreferrer" className="rounded-full border border-white/15 px-5 py-2 text-sm font-semibold text-white hover:bg-white/5">
            Discord
          </a>
        </div>
      </div>
    );
  }
}
