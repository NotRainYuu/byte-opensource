import { LegalLayout } from "@/components/legal/LegalLayout";

const UPDATED = "October 6, 2026";

export default function Privacy() {
  return (
    <LegalLayout
      title="Privacy Policy"
      subtitle="What Byte collects, why we collect it, how long we keep it, and how to get rid of it."
      updated={UPDATED}
      sections={[
        {
          id: "who",
          title: "Who this covers",
          body: (
            <>
              <p>
                This policy covers everyone who uses <strong>projectbyte.cc</strong> and the Byte launcher
                (<code>Byte.exe</code>). "We", "us" and "Byte" refer to the operator of these services.
              </p>
              <p>
                If you only visit the website without signing in or downloading the launcher, almost none of
                what follows applies to you.
              </p>
            </>
          ),
        },
        {
          id: "collect",
          title: "What we collect, and only when",
          body: (
            <>
              <p>Byte never collects anything "just in case". Every item below has a specific job:</p>
              <ul>
                <li>
                  <strong>Discord identity</strong> (id, username, avatar) — only when you sign in with Discord.
                  We request the <code>identify</code> scope only; we never read your messages, servers or email.
                </li>
                <li>
                  <strong>Byte account credentials</strong> — when you create an account on projectbyte.cc, we store
                  your username and a PBKDF2 hash of your password (100,000 iterations, random salt). The plaintext
                  password never touches our database.
                </li>
                <li>
                  <strong>Hardware ID (HWID)</strong> — the launcher sends a SHA-256 hash of your Windows
                  <code>MachineGuid</code>. We use this only to bind a license key to one PC and to tell your
                  own devices apart on the dashboard. The raw MachineGuid never leaves your machine.
                </li>
                <li>
                  <strong>IP address and approximate country</strong> — attached to each session we issue, used
                  for rate limiting, security audit logs, and the activity feed on your account page. We do not
                  sell or share IPs.
                </li>
                <li>
                  <strong>License-related events</strong> — session starts, key activations, HWID resets,
                  Discord link changes, admin actions. These feed the audit log you see on the dashboard.
                </li>
                <li>
                  <strong>Roblox cookies (optional, local only)</strong> — if you use the Accounts page inside the
                  launcher, your <code>.ROBLOSECURITY</code> cookies are DPAPI-encrypted and stored only on your
                  own PC at <code>%LOCALAPPDATA%\ByteInternal\accounts.dat</code>. They never leave the device.
                </li>
              </ul>
            </>
          ),
        },
        {
          id: "cookies",
          title: "Cookies and local storage",
          body: (
            <>
              <p>
                The website uses one HttpOnly cookie — <code>bytesession</code> — to keep you signed in. It
                contains a random session id, is set with <code>SameSite=Lax</code> and <code>Secure</code>,
                and is never readable by JavaScript.
              </p>
              <p>
                A short-lived <code>bytereg</code> cookie carries sign-up progress between the Discord step
                and the account step; it is destroyed as soon as sign-up finishes or you cancel.
              </p>
              <p>No third-party analytics, no advertising cookies, no tracking pixels.</p>
            </>
          ),
        },
        {
          id: "ads",
          title: "The work.ink free-key flow",
          body: (
            <>
              <p>
                If you choose to get a free 24-hour key through work.ink, you are temporarily subject to
                work.ink's own privacy practices while you complete their ad checkpoint. We only receive a
                one-use token from work.ink confirming the checkpoint completed — we do not receive the IP,
                browser or device info they collect.
              </p>
            </>
          ),
        },
        {
          id: "share",
          title: "Who we share your data with",
          body: (
            <>
              <p>Nobody we don't need to.</p>
              <ul>
                <li><strong>Discord</strong> — only when you choose to sign in or link Discord; we exchange an OAuth code for your public identity.</li>
                <li><strong>Our infrastructure providers</strong> (Cloudflare Workers for the API, Neon Postgres for the database, Vercel for the website) process your requests as data processors on our behalf. They do not use your data for their own purposes.</li>
                <li><strong>Nobody for marketing</strong>. We don't sell your data. We don't share it with ad networks. We don't send marketing email.</li>
              </ul>
            </>
          ),
        },
        {
          id: "retain",
          title: "How long we keep things",
          body: (
            <ul>
              <li><strong>Live sessions</strong> expire 30 seconds after the last heartbeat; a short grace window keeps them in the database for debugging, then they're garbage-collected.</li>
              <li><strong>Audit events</strong> are retained indefinitely as long as the key or account they're attached to exists.</li>
              <li><strong>Deleted keys or accounts</strong> cascade their sessions and audit events immediately.</li>
              <li><strong>Download tickets</strong> expire after 10 minutes and are purged shortly after.</li>
            </ul>
          ),
        },
        {
          id: "rights",
          title: "Your choices",
          body: (
            <ul>
              <li>Sign out from <code>projectbyte.cc/account → Sessions</code> or inside the launcher at any time.</li>
              <li>Reset your bound HWID (opens a ticket on Discord — we don't require you to re-prove ownership of your old PC).</li>
              <li>Delete your account by opening a Discord ticket in our server; we will remove the row and cascade related data.</li>
              <li>Export the data we hold about you — open a ticket and we'll send you a JSON dump.</li>
            </ul>
          ),
        },
        {
          id: "security",
          title: "Security",
          body: (
            <>
              <p>
                All API traffic is TLS 1.2+. Session tokens are opaque random strings; only their SHA-256 hashes
                are stored. Passwords are hashed with PBKDF2-SHA256 (100,000 iterations). Local cookie vaults use
                Windows DPAPI with the <code>CurrentUser</code> scope, which is tied to your Windows account.
              </p>
              <p>
                If you believe you've found a vulnerability, open a support ticket in our Discord and we'll
                respond quickly.
              </p>
            </>
          ),
        },
        {
          id: "changes",
          title: "Changes to this policy",
          body: (
            <p>
              We'll update the "Last updated" date at the top whenever this document changes. Material changes
              (new data collection, new sharing) will also be announced in our Discord's announcements channel.
            </p>
          ),
        },
      ]}
    />
  );
}
