import { fileURLToPath, URL } from "node:url";
import tailwindcss from "@tailwindcss/vite";
import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";
import { viteSingleFile } from "vite-plugin-singlefile";

const resolve = (path: string) => fileURLToPath(new URL(path, import.meta.url));

// `--mode single` builds one self-contained index.html for opening from disk
// (startall.html). The normal build is what Vercel serves: split, cacheable files.
export default defineConfig(({ mode }) => {
  const single = mode === "single";
  return {
    base: single ? "./" : "/",
    plugins: [react(), tailwindcss(), ...(single ? [viteSingleFile()] : [])],
    resolve: {
      alias: {
        "@": resolve("./src"),
        "@assets": resolve("./assets"),
      },
    },
    build: single
      ? { cssCodeSplit: false, assetsInlineLimit: 100000000 }
      : {},
  };
});
