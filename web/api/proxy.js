const WORKER_ORIGIN = "https://byte-license.bitofbyte.workers.dev";

const DROP_REQUEST = new Set([
  "host",
  "connection",
  "keep-alive",
  "transfer-encoding",
  "upgrade",
  "te",
  "trailer",
  "content-length",
  "accept-encoding",
  "x-real-ip",
  "x-byte-client-ip",
  "x-byte-client-country",
  "x-byte-proxy-secret",
]);

const DROP_RESPONSE = new Set(["content-encoding", "content-length", "transfer-encoding", "connection", "set-cookie"]);

const ALLOWED_METHODS = new Set(["GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"]);

function upstreamPath(url) {
  let targetPath = url.pathname;
  if (!targetPath.startsWith("/api/") || targetPath === "/api/proxy") {
    const rest = url.searchParams.get("__path") ?? "";
    targetPath = `/api/${rest.replace(/^\/+/, "")}`;
  }
  const params = new URLSearchParams(url.search);
  params.delete("__path");
  const search = params.toString();

  const normalized = new URL(targetPath, "https://byte-proxy.local");
  if (!normalized.pathname.startsWith("/api/") || normalized.pathname.includes("..") || normalized.pathname.includes("\\")) {
    return null;
  }

  return { path: normalized.pathname, search: search ? `?${search}` : "" };
}

function unavailable(status = 502, error = "unavailable", message = "Byte's account service isn't responding right now.") {
  return new Response(
    JSON.stringify({ error, message }),
    {
      status,
      headers: {
        "Content-Type": "application/json",
        "Cache-Control": "no-store",
        "X-Content-Type-Options": "nosniff",
        "X-Frame-Options": "DENY",
      },
    },
  );
}

export default {
  async fetch(request) {
    if (!ALLOWED_METHODS.has(request.method)) {
      return unavailable(405, "method_not_allowed", "Method not allowed.");
    }

    let parsedUrl;
    try {
      parsedUrl = new URL(request.url);
    } catch {
      return unavailable(400, "bad_request", "Invalid request URL.");
    }

    const route = upstreamPath(parsedUrl);
    if (!route) {
      return unavailable(400, "bad_request", "Invalid upstream path.");
    }
    const { path, search } = route;

    const headers = new Headers();
    for (const [name, value] of request.headers) {
      if (DROP_REQUEST.has(name) || name.startsWith("x-vercel-") || name.startsWith("x-forwarded-")) continue;
      headers.set(name, value);
    }
    const ip = request.headers.get("x-real-ip") || request.headers.get("x-forwarded-for")?.split(",")[0]?.trim();
    if (ip) headers.set("x-byte-client-ip", ip);
    const country = request.headers.get("x-vercel-ip-country");
    if (country) headers.set("x-byte-client-country", country);
    if (process.env.BYTE_PROXY_SECRET) headers.set("x-byte-proxy-secret", process.env.BYTE_PROXY_SECRET);

    const init = { method: request.method, headers, redirect: "manual" };
    if (request.method !== "GET" && request.method !== "HEAD") init.body = await request.arrayBuffer();

    let upstream;
    try {
      upstream = await fetch(WORKER_ORIGIN + path + search, init);
    } catch {
      return unavailable();
    }

    const out = new Headers();
    for (const [name, value] of upstream.headers) {
      if (!DROP_RESPONSE.has(name)) out.set(name, value);
    }
    for (const cookie of upstream.headers.getSetCookie()) out.append("Set-Cookie", cookie);

    out.set("X-Content-Type-Options", "nosniff");
    out.set("X-Frame-Options", "DENY");
    out.set("Referrer-Policy", "strict-origin-when-cross-origin");

    const empty = upstream.status === 204 || upstream.status === 304 || request.method === "HEAD";
    return new Response(empty ? null : upstream.body, { status: upstream.status, headers: out });
  },
};
