import { LegalLayout } from "@/components/legal/LegalLayout";

const UPDATED = "October 6, 2026";

export default function Terms() {
  return (
    <LegalLayout
      title="Terms of Service"
      subtitle="Plain-English rules for using Byte, the website, and the launcher."
      updated={UPDATED}
      sections={[
        {
          id: "accept",
          title: "By using Byte, you agree to these terms",
          body: (
            <>
              <p>
                These terms are an agreement between you and the operator of <strong>projectbyte.cc</strong> and
                the Byte launcher ("<strong>we</strong>", "<strong>us</strong>", "<strong>Byte</strong>"). If
                you use the website, create an account, buy or redeem a license, or run <code>Byte.exe</code>,
                you agree to the terms below.
              </p>
              <p>
                If you don't agree, don't use any part of the service. We may update these terms; continued use
                after an update means you accept the new version.
              </p>
            </>
          ),
        },
        {
          id: "age",
          title: "Age and account eligibility",
          body: (
            <>
              <p>
                You must be at least 13 years old to use Byte, and old enough to form a binding contract in your
                jurisdiction. Signing in with Discord also requires you to meet Discord's own minimum age for your
                country.
              </p>
              <p>
                You are responsible for everything that happens under your Byte account. Keep your password private
                and keep your Discord secure.
              </p>
            </>
          ),
        },
        {
          id: "license",
          title: "Your license to use Byte",
          body: (
            <>
              <p>
                A valid key gives one person a non-exclusive, non-transferable, revocable license to run the
                Byte launcher on the PC it binds to. The license does not transfer ownership of the software or
                any rights beyond use.
              </p>
              <ul>
                <li>Keys are bound to one hardware ID the first time they're used. HWID resets are a courtesy, not a right.</li>
                <li>Sharing, reselling, or redistributing keys is grounds for immediate permanent blacklist with no refund.</li>
                <li>Attempting to bypass license checks, HWID binding, or kill-switches is a breach of these terms.</li>
              </ul>
            </>
          ),
        },
        {
          id: "payments",
          title: "Payments and refunds",
          body: (
            <>
              <p>
                Paid keys are sold through our Discord. Prices and billing cycles are listed at the time of
                purchase. Because licenses deliver instantly and bind to your HWID on first use, <strong>all
                sales are final</strong> once a key has been activated.
              </p>
              <p>
                If a key fails to activate due to a problem on our end, open a ticket and we'll either replace
                the key or refund the purchase at our discretion.
              </p>
            </>
          ),
        },
        {
          id: "free",
          title: "Free 24-hour keys (work.ink)",
          body: (
            <p>
              Free keys are provided as-is through our work.ink integration. We rate-limit free keys to one active
              key per HWID per 24-hour window and may change or discontinue the free tier at any time. Free keys
              are not a substitute for paid access and carry no uptime commitment.
            </p>
          ),
        },
        {
          id: "acceptable",
          title: "Acceptable use",
          body: (
            <>
              <p>You agree not to use Byte to:</p>
              <ul>
                <li>Attack, degrade or probe third-party services (DDoS, credential stuffing, port scanning).</li>
                <li>Harass, dox or threaten other users, in-game or on our Discord.</li>
                <li>Distribute malware, miners, or scripts designed to harm other players' devices.</li>
                <li>Impersonate Byte staff, Roblox staff, or any other person.</li>
                <li>Reverse-engineer the launcher or protection layers beyond what's allowed under local law.</li>
                <li>Use the Admin dashboard, API, or internal tooling without authorization.</li>
              </ul>
              <p>
                We may suspend or terminate your license at any time if we believe you've violated these rules,
                regardless of whether a specific scenario is listed above.
              </p>
            </>
          ),
        },
        {
          id: "roblox",
          title: "About Roblox",
          body: (
            <>
              <p>
                Byte is a third-party tool. It is not made by, affiliated with, endorsed by, or sponsored by
                <em>Roblox Corporation</em>. "Roblox" is a trademark of Roblox Corporation.
              </p>
              <p>
                Using Byte may violate Roblox's own Terms of Use. You accept full responsibility for any action
                Roblox takes against your Roblox account, including temporary or permanent bans. We make no
                effort to shield you from Roblox's enforcement and provide no refunds for Roblox-side bans.
              </p>
            </>
          ),
        },
        {
          id: "availability",
          title: "Availability and the kill-switch",
          body: (
            <p>
              We may take the launcher offline at any time (maintenance, Roblox update patch cycles, incident
              response) via the admin kill-switch. The launcher will show a maintenance overlay until it comes
              back. We make no uptime guarantee.
            </p>
          ),
        },
        {
          id: "warranty",
          title: "No warranty, no liability",
          body: (
            <>
              <p>
                Byte is provided "AS IS" and "AS AVAILABLE". We disclaim all warranties, express or implied,
                including merchantability, fitness for a particular purpose, and non-infringement.
              </p>
              <p>
                To the maximum extent permitted by law, our total liability for any claim arising from the use
                of Byte is limited to the amount you paid us for a key in the 30 days before the claim arose,
                or <strong>USD $0.00</strong> for free keys. We are not liable for indirect, incidental,
                consequential or punitive damages, lost profits, lost Roblox items, or Roblox account bans.
              </p>
            </>
          ),
        },
        {
          id: "termination",
          title: "Termination",
          body: (
            <>
              <p>
                You can terminate your account at any time by opening a Discord ticket. We can terminate your
                license, your account, and your access to our Discord server at any time for any reason,
                especially (but not only) for violations of the acceptable-use rules above.
              </p>
              <p>
                Sections that by their nature should survive termination (License, Warranty, Liability, Governing
                law) do.
              </p>
            </>
          ),
        },
        {
          id: "law",
          title: "Governing law",
          body: (
            <p>
              Any dispute arising from Byte will be governed by the laws of the operator's jurisdiction and
              resolved in those courts, without regard to conflict-of-law rules. If any part of these terms is
              held unenforceable, the rest remains in effect.
            </p>
          ),
        },
        {
          id: "contact",
          title: "Contact",
          body: (
            <p>
              Questions, takedown notices, or legal correspondence: open a ticket in our Discord at
              <a href="https://discord.gg/xbyte"> discord.gg/xbyte</a>. We respond faster there than anywhere else.
            </p>
          ),
        },
      ]}
    />
  );
}
