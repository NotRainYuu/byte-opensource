// Roblox public HTTP API access. These endpoints are the same ones the
// website hits — no auth cookie is sent unless the caller supplies one via
// the ROBLOSECURITY env var. Kept read-only.

const UA =
  "roblox-mcp/0.1 (+https://github.com/local) node/" + process.versions.node;

async function get<T = any>(url: string, opts: { authed?: boolean } = {}): Promise<T> {
  const headers: Record<string, string> = {
    "User-Agent": UA,
    "Accept": "application/json",
  };
  if (opts.authed && process.env.ROBLOSECURITY) {
    headers["Cookie"] = `.ROBLOSECURITY=${process.env.ROBLOSECURITY}`;
  }
  const res = await fetch(url, { headers });
  const text = await res.text();
  if (!res.ok) {
    throw new Error(`GET ${url} -> ${res.status} ${res.statusText}: ${text.slice(0, 500)}`);
  }
  try { return JSON.parse(text) as T; } catch {
    throw new Error(`GET ${url} returned non-JSON: ${text.slice(0, 200)}`);
  }
}

export async function universeIdForPlace(placeId: number): Promise<number | null> {
  const r = await get<{ universeId: number | null }>(
    `https://apis.roblox.com/universes/v1/places/${placeId}/universe`
  );
  return r.universeId ?? null;
}

export async function gameInfo(universeIds: number[]) {
  return get<any>(
    `https://games.roblox.com/v1/games?universeIds=${universeIds.join(",")}`
  );
}

export async function gameVotes(universeIds: number[]) {
  return get<any>(
    `https://games.roblox.com/v1/games/votes?universeIds=${universeIds.join(",")}`
  );
}

export async function gameServers(placeId: number, cursor = "") {
  const q = cursor ? `&cursor=${cursor}` : "";
  return get<any>(
    `https://games.roblox.com/v1/games/${placeId}/servers/Public?sortOrder=Asc&limit=100${q}`
  );
}

export async function usersById(ids: number[]) {
  const res = await fetch("https://users.roblox.com/v1/users", {
    method: "POST",
    headers: { "Content-Type": "application/json", "User-Agent": UA },
    body: JSON.stringify({ userIds: ids, excludeBannedUsers: false }),
  });
  if (!res.ok) throw new Error(`users POST failed: ${res.status}`);
  return res.json();
}

export async function usersByName(names: string[]) {
  const res = await fetch("https://users.roblox.com/v1/usernames/users", {
    method: "POST",
    headers: { "Content-Type": "application/json", "User-Agent": UA },
    body: JSON.stringify({ usernames: names, excludeBannedUsers: false }),
  });
  if (!res.ok) throw new Error(`usernames POST failed: ${res.status}`);
  return res.json();
}

export async function presence(userIds: number[]) {
  const res = await fetch("https://presence.roblox.com/v1/presence/users", {
    method: "POST",
    headers: { "Content-Type": "application/json", "User-Agent": UA },
    body: JSON.stringify({ userIds }),
  });
  if (!res.ok) throw new Error(`presence POST failed: ${res.status}`);
  return res.json();
}

export async function badgesForGame(universeId: number) {
  return get<any>(
    `https://badges.roblox.com/v1/universes/${universeId}/badges?sortOrder=Asc&limit=100`
  );
}

export async function assetInfo(assetId: number) {
  return get<any>(`https://economy.roblox.com/v2/assets/${assetId}/details`);
}

export async function authedUser() {
  return get<any>("https://users.roblox.com/v1/users/authenticated", { authed: true });
}

export async function versionHash() {
  return get<any>("https://clientsettingscdn.roblox.com/v2/client-version/WindowsPlayer");
}
