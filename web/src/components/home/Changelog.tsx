import { CHANGELOG, type ChangeKind, type ChangelogEntry } from "@/content/changelog";
import { formatDate } from "@/lib/format";
import { useLatestRelease } from "@/lib/release";
import { Badge, type BadgeTone } from "../ui/Badge";
import { Reveal } from "../ui/Reveal";
import { SectionHeading } from "../ui/SectionHeading";

export const KIND_STYLES: Record<ChangeKind, { label: string; tone: BadgeTone }> = {
  new: { label: "New", tone: "brand" },
  improved: { label: "Improved", tone: "neutral" },
  fixed: { label: "Fixed", tone: "success" },
  security: { label: "Security", tone: "warning" },
};

export function Changelog() {
  const { release } = useLatestRelease();

  const ahead = release?.source === "manifest" && !CHANGELOG.some((e) => e.version === release.version);

  return (
    <section id="changelog" aria-labelledby="changelog-title" className="mx-auto max-w-4xl px-5 py-24 sm:px-6 sm:py-32">
      <SectionHeading
        id="changelog-title"
        eyebrow="Changelog"
        title="What's new in Byte"
        description="The launcher installs updates for you. This is what changed."
      />

      {ahead && release && (
        <Reveal className="mt-12">
          <div className="surface flex flex-wrap items-center gap-3 rounded-2xl p-4 text-sm">
            <Badge tone="brand" dot pulse>
              v{release.version} is out
            </Badge>
            <span className="text-white/60">{release.notes ?? "Release notes coming soon."}</span>
          </div>
        </Reveal>
      )}

      <ol className="relative mt-14 space-y-12 border-l border-white/[0.08] pl-8 sm:pl-10">
        {CHANGELOG.map((entry, i) => (
          <Reveal as="li" key={entry.version} delay={i * 0.05} className="relative">
            <ReleaseEntry entry={entry} latest={release?.version === entry.version} />
          </Reveal>
        ))}
      </ol>
    </section>
  );
}

export function ReleaseEntry({ entry, latest = false }: { entry: ChangelogEntry; latest?: boolean }) {
  return (
    <article>
      <span
        className={`absolute top-1.5 -left-[calc(2rem+5px)] size-2.5 rounded-full ring-4 ring-black sm:-left-[calc(2.5rem+5px)] ${
          latest ? "bg-white shadow-[0_0_12px_rgba(255,255,255,0.8)]" : "bg-zinc-700"
        }`}
        aria-hidden
      />
      <div className="flex flex-wrap items-center gap-x-3 gap-y-2">
        <h3 className="font-mono text-lg font-semibold text-white">v{entry.version}</h3>
        {latest && (
          <Badge tone="neutral" dot>
            Latest
          </Badge>
        )}
        <span className="text-sm text-white/40">
          <time dateTime={entry.date}>{formatDate(`${entry.date}T12:00:00`)}</time>
          {entry.roblox && ` · Roblox ${entry.roblox}`}
        </span>
      </div>
      <p className="mt-2 text-white/80">{entry.title}</p>
      <ul className="mt-5 space-y-3">
        {entry.changes.map((change) => (
          <li key={change.text} className="flex items-start gap-3 text-sm text-white/60">
            <Badge tone={KIND_STYLES[change.kind].tone} className="mt-px w-[4.75rem] justify-center">
              {KIND_STYLES[change.kind].label}
            </Badge>
            <span className="leading-relaxed">{change.text}</span>
          </li>
        ))}
      </ul>
    </article>
  );
}
