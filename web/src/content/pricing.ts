import { ACCOUNTS_ENABLED } from "@/config/site";

export type PlanAction = { label: string; target: "discord" | "download" };

export type Plan = {
  id: string;
  name: string;

  duration: string;
  blurb: string;
  price: string | null;

  priceNote?: string;
  featured?: boolean;
  badge?: string;

  benefits: string[];
  action: PlanAction;
};

export const PLANS: Plan[] = [
  {
    id: "free",
    name: "Free",
    duration: "24 hours",
    blurb: "Try Byte after a short ad checkpoint.",
    price: "$0",
    priceNote: "per key",
    benefits: [
      "Full executor and environment",
      "Key issued inside the launcher",
      "Bound to your PC automatically",
      "One active free key per PC",
      "No Roblox Account Manager",
    ],
    action: { label: "Get it in the launcher", target: "download" },
  },
  {
    id: "week",
    name: "Weekly",
    duration: "7 days",
    blurb: "A week without checkpoints.",
    price: "$1.99",
    priceNote: "per key",
    benefits: [
      "7 days from when the key is issued",
      "10 Roblox account generations per 24h",
      "Priority support in Discord",
      "No Roblox Account Manager",
    ],
    action: { label: "Buy in Discord", target: "discord" },
  },
  {
    id: "month",
    name: "Monthly",
    duration: "30 days",
    blurb: "The usual choice.",
    price: "$4.99",
    priceNote: "per month",
    featured: true,
    badge: "Popular",
    benefits: [
      "30 days from when the key is issued",
      "25 Roblox account generations per 24h",
      "Roblox Account Manager access",
      "Priority support in Discord",
      "Monthly role in Discord",
    ],
    action: { label: "Buy in Discord", target: "discord" },
  },
  {
    id: "lifetime",
    name: "Lifetime",
    duration: "No expiry",
    blurb: "Pay once, keep access.",
    price: "$9.99",
    priceNote: "one time",
    benefits: [
      "The key never expires",
      "75 Roblox account generations per 24h",
      "Roblox Account Manager access",
      "Fastest support in Discord",
      "Every future update included",
      "Lifetime role in Discord",
    ],
    action: { label: "Buy in Discord", target: "discord" },
  },
];

export const BOOSTER_PERKS = {
  name: "Server Booster",
  blurb: "Boost the Byte Discord with Nitro and these unlock automatically.",
  benefits: [
    "5 Roblox account generations per 24h",
    "Access to booster-only channels",
    "Priority support in Discord",
  ],
  note: "No Roblox Account Manager. Perks apply while you're boosting; drop the boost and they come off.",
};

export const PAID_INCLUDES = [
  "The full executor, no feature tiers",
  "No ad checkpoints",
  "Automatic updates through the launcher",
  "Link your key to Discord",
  ACCOUNTS_ENABLED ? "Live status and expiry in your account" : "Web account dashboard (coming soon)",
  "HWID resets through support tickets",
];

export const PRICING_NOTES = [
  "Purchases are handled by staff in a Discord ticket. Open one under Billing and your key is delivered there.",
  "A key's time starts when it's issued, and it locks to the first PC that uses it.",
  "Roblox account generations reset at midnight UTC. Unused ones don't roll over.",
];
