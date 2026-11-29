export const DISCORD_INVITE = "https://discord.gg/invite/xbyte";

export const state = {
  // Admin kill-switch: "up" means normal, "down" blocks the entire UI with
  // the overlay. Message is admin-supplied free text (may be empty).
  serviceStatus: "up",
  serviceMessage: "",

  pids: [],
  robloxPids: [],
  injectorAvailable: false,
  activePid: null,
  attachedAt: null,
  outputCursor: 0,

  authed: false,
  tier: null,
  hwid: null,
  discord: null,
  licenseKey: null,
  bridgeReachable: true,

  version: "0.0.0",
  latestVersion: null,

  bridgeOnline: false,
  latency: null,

  page: "execution",
  windowActive: true,
  gateOpen: false,

  settings: {
    autoInject: false,
    autoUpdate: true,
    forceUpdate: false,  // when on, outdated Roblox is downloaded automatically on boot without a confirm dialog
    raknet: false,       // Module.dll polls this from settings.json and hooks/unhooks RakPeer live
    tabSize: 4,
    wordWrap: false,
    scrollStyle: "slim",
    fontSize: 13
  }
};

export function canInject() {
  return state.robloxPids.length > 0 && state.pids.length === 0 && state.injectorAvailable;
}
