import { ACCOUNTS_ENABLED } from "@/config/site";
import { BLOCKED_API_COUNT } from "./features";
import { FUNCTION_COUNT, LIBRARY_COUNT } from "./environment";

export type FaqItem = { question: string; answer: string };
export type FaqGroup = { id: string; label: string; items: FaqItem[] };

const accountSignIn: FaqItem = ACCOUNTS_ENABLED
  ? {
      question: "How does signing in to the website work?",
      answer:
        "Create a Byte account on the Account page: continue with Discord, add your Byte license (or take a free 24h key), then pick a username and password. The same username and password sign you in here and in the Byte app, both show the same key, and renewing it in one updates the other. You can see and sign out any browser or Byte app from the Sessions tab.",
    }
  : {
      question: "How does signing in to the website work?",
      answer:
        "Web accounts are coming soon. Until then your license key is your account, and the Account page inside the launcher shows its tier, machine binding and linked Discord.",
    };

export const FAQ_GROUPS: FaqGroup[] = [
  {
    id: "general",
    label: "General",
    items: [
      {
        question: "What is Byte?",
        answer:
          "Byte is a script executor for Roblox on Windows. The launcher is where you write and run scripts, manage your key and change settings. The module it attaches to Roblox provides the Luau environment your scripts run in.",
      },
      {
        question: "What do I need to run it?",
        answer:
          "A 64-bit Windows PC with the Microsoft Edge WebView2 Runtime, which comes with Windows 11 and is already installed on most Windows 10 machines. You also need a key, either a free 24-hour key or a paid one.",
      },
      {
        question: "Which scripts will work?",
        answer: `Byte registers ${LIBRARY_COUNT} libraries with ${FUNCTION_COUNT} functions (plus common aliases), listed in full in the Environment section. Scripts that call functions outside that list won't run as written. The UNC Test script in the built-in library shows coverage on your own machine.`,
      },
      {
        question: "Does Byte work on Mac or mobile?",
        answer: "No. Byte is Windows only.",
      },
    ],
  },
  {
    id: "licensing",
    label: "Licensing & accounts",
    items: [
      {
        question: "How does licensing work?",
        answer:
          "Every copy needs a key. The first time a key is used it's bound to that PC's hardware ID. After that, Byte's license server checks the key, the binding and the expiry each time Byte starts, and keeps the session alive with a heartbeat every 10 seconds. Validation happens on the server, so nothing on your PC can mark a key as valid.",
      },
      {
        question: "How do I activate my key?",
        answer:
          "Open Byte, paste your key into the license prompt and click Activate. The launcher remembers it, so you only do this once per key.",
      },
      {
        question: "When does my key's time start?",
        answer:
          "When the key is issued, not when you first use it. A 30-day key bought today expires 30 days from today.",
      },
      {
        question: "What happens when my key expires?",
        answer:
          "The license server stops accepting it. The launcher asks for a new key, and a running session ends at its next heartbeat. For a free key, get another 24-hour key from the launcher. For a paid key, open a Billing ticket in Discord.",
      },
      {
        question: "How do subscriptions work?",
        answer:
          "Paid keys are prepaid for a fixed length of time: a week, a month or lifetime. There's no automatic billing, so you're never charged again unless you buy another key.",
      },
      {
        question: "How does the free 24-hour key work?",
        answer:
          "In the license prompt, click Get Key (Free, 24h). Your browser opens a short work.ink checkpoint, and when you finish it the launcher receives a key that's already bound to your PC and valid for 24 hours. Each PC can have one active free key at a time.",
      },
      {
        question: "Can I move my key to another PC?",
        answer:
          "Keys are locked to one PC. For a paid key, open an HWID ticket in Discord and staff can reset the binding so the next PC that uses it becomes the new one. Free keys can't be moved.",
      },
      accountSignIn,
      {
        question: "How do I connect my Discord account?",
        answer: ACCOUNTS_ENABLED
          ? "Connecting Discord is the first step of creating a Byte account, so every account has one. Without an account you can still link a key from Account in the launcher. Either way Byte only requests the identify scope: your Discord ID and username, nothing else."
          : "Open Account in the launcher and choose Link Discord. Byte only requests the identify scope: your Discord ID and username, nothing else.",
      },
      ACCOUNTS_ENABLED
        ? {
            question: "Can I sign in with a username and password?",
            answer:
              "Yes. Byte accounts use a username and password, no email needed, and the same login works in the Byte app. Forgot your password? Continue with Discord on the Account page, then change it under Settings.",
          }
        : {
            question: "Can I create an account with an email and password?",
            answer:
              "Not yet. Accounts are planned. For now your license key and your linked Discord are how Byte knows it's you.",
          },
    ],
  },
  {
    id: "updates",
    label: "Updates",
    items: [
      {
        question: "How are updates delivered?",
        answer:
          "With auto-update on, the launcher checks Byte's release manifest when it starts and every 30 minutes. When a newer build is out it downloads the new launcher and module to a staging folder, then applies them on the next restart.",
      },
      {
        question: "What happens when Roblox updates?",
        answer:
          "Roblox updates often, and every executor has to be updated to match. Until a compatible Byte build is released, attaching may fail. Each release lists the Roblox version it targets, and update status is posted in the Discord.",
      },
    ],
  },
  {
    id: "support",
    label: "Purchasing & support",
    items: [
      {
        question: "How do I buy a key?",
        answer:
          "Join the Discord and open a ticket under Billing. Staff confirm the plan and payment with you, and your key is delivered in the ticket.",
      },
      {
        question: "Where do I get help?",
        answer:
          "Open a ticket in the Discord. Pick the type that fits, such as Injection, HWID, Scripts or Billing, and it goes straight to the staff who handle it.",
      },
    ],
  },
  {
    id: "trust",
    label: "Trust & safety",
    items: [
      {
        question: "Is Byte trusted?",
        answer: `Here's what we can show you. Keys are checked by Byte's own license server, and every check is logged. The launcher only opens links from a short allowlist. Executed scripts are blocked from ${BLOCKED_API_COUNT} sensitive Roblox methods, including purchases and your Robux balance. Only download Byte from links posted in our Discord.`,
      },
      {
        question: "Can my Roblox account get banned?",
        answer:
          "It can. Using any executor breaks Roblox's Terms of Use, and no one can honestly promise you won't be detected. Use an alt account for anything you wouldn't risk on your main.",
      },
      {
        question: "Does Byte ever ask for my Roblox password?",
        answer: "No. Byte never asks for your Roblox login, and staff will never ask for it in a ticket.",
      },
      {
        question: "What data does Byte store?",
        answer:
          "Your key, a hash of your hardware ID (not the raw ID), session times, and IP addresses in an audit log used to stop abuse. If you link Discord, your Discord ID and username. Website sessions also record your browser, operating system and country so you can recognise them on the Sessions tab.",
      },
    ],
  },
];
