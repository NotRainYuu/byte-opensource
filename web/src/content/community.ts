import {
  Activity,
  Bug,
  CreditCard,
  Fingerprint,
  LifeBuoy,
  MessageCircle,
  ScrollText,
  ShieldAlert,
  type LucideIcon,
} from "lucide-react";
import { ALT_GEN_URL, DOCS_URL, SCRIPTS_URL } from "@/config/site";

export type TicketType = { id: string; label: string; description: string; icon: LucideIcon };

export const TICKET_TYPES: TicketType[] = [
  { id: "billing", label: "Billing", description: "Buy a key or ask about a purchase.", icon: CreditCard },
  { id: "injection", label: "Injection", description: "Byte won't attach or Roblox closes.", icon: Bug },
  { id: "hwid", label: "HWID", description: "Move a paid key to a new PC.", icon: Fingerprint },
  { id: "scripts", label: "Scripts", description: "A script errors or behaves differently.", icon: ScrollText },
  { id: "general", label: "General", description: "Anything else about Byte.", icon: MessageCircle },
  { id: "report", label: "Report staff", description: "Seen only by senior staff.", icon: ShieldAlert },
];

export const COMMUNITY_POINTS = [
  { title: "Support tickets", description: "Private channels with staff, sorted by topic.", icon: LifeBuoy },
  { title: "Live status", description: "Run /status to see whether Byte is up and which Roblox version it targets.", icon: Activity },
];

export type Offering = { title: string; description: string; href: string | null };

export const OFFERINGS: Offering[] = [
  { title: "Script hub", description: "A curated hub of ready-to-run scripts, tested against Byte.", href: SCRIPTS_URL },
  { title: "ALT Gen", description: "Fresh alt accounts without the hassle.", href: ALT_GEN_URL },
  { title: "Documentation", description: "Guides and API references for every Byte function.", href: DOCS_URL },
];
