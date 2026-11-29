



export type ExternalGroup = {
  id: "visuals" | "aim" | "movement" | "overlay";
  title: string;
  items: string[];
};

export const EXTERNAL = {
  eyebrow: "Byte External",
  title: "Runs beside Roblox, not inside it.",
  description:
    "Byte External is a separate overlay that reads the game from outside and draws on top of it. Nothing is injected, and it runs on the same Byte license as the executor.",
  groups: [
    {
      id: "visuals",
      title: "Visuals",
      items: ["Boxes, filled boxes and glow", "Names, health and distance", "Skeletons and snaplines", "Team and alive checks"],
    },
    {
      id: "aim",
      title: "Aim",
      items: ["Aimbot with FOV, smoothing and prediction", "Silent aim", "Triggerbot", "Wall and knock checks"],
    },
    {
      id: "movement",
      title: "Movement",
      items: ["Speed", "Fly and noclip", "Infinite jump", "FOV changer"],
    },
    {
      id: "overlay",
      title: "Overlay and controls",
      items: [
        "DirectX 11 overlay that only draws while Roblox is focused",
        "Stream-proof mode",
        "Keybinds for every feature",
        "Menu and exit keys you can change from the launcher",
      ],
    },
  ] satisfies ExternalGroup[],
  getNote: "Free 24h keys through work.ink or LootLabs. Paid keys work too.",
  requirements: "Windows 10 / 11 (64-bit). The installer adds Microsoft WebView2 if it's missing.",
} as const;
