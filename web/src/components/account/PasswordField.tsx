import { Eye, EyeOff } from "lucide-react";
import { forwardRef, useState, type ComponentProps } from "react";
import { Field } from "../ui/Field";

type PasswordFieldProps = Omit<ComponentProps<typeof Field>, "type" | "adornment">;

export const PasswordField = forwardRef<HTMLInputElement, PasswordFieldProps>(function PasswordField(props, ref) {
  const [reveal, setReveal] = useState(false);
  return (
    <Field
      ref={ref}
      {...props}
      type={reveal ? "text" : "password"}
      spellCheck={false}
      maxLength={128}
      adornment={
        <button
          type="button"
          onClick={() => setReveal((r) => !r)}
          aria-label={reveal ? "Hide password" : "Show password"}
          aria-pressed={reveal}
          className="grid size-9 place-items-center rounded-lg text-white/40 transition-colors hover:bg-white/10 hover:text-white"
        >
          {reveal ? <EyeOff className="size-4" /> : <Eye className="size-4" />}
        </button>
      }
    />
  );
});

export function passwordStrength(password: string): { score: 0 | 1 | 2 | 3; label: string } {
  if (password.length < 8) return { score: 0, label: "At least 8 characters" };
  let variety = 0;
  if (/[a-z]/.test(password)) variety++;
  if (/[A-Z]/.test(password)) variety++;
  if (/\d/.test(password)) variety++;
  if (/[^A-Za-z0-9]/.test(password)) variety++;
  const long = password.length >= 14;
  if (variety >= 3 && long) return { score: 3, label: "Strong" };
  if (variety >= 3 || long) return { score: 2, label: "Good" };
  return { score: 1, label: "Okay. A longer password or a mix of symbols is stronger" };
}

export function StrengthMeter({ password }: { password: string }) {
  if (!password) return null;
  const { score, label } = passwordStrength(password);
  const colors = ["bg-rose-400", "bg-amber-300", "bg-brand-400", "bg-emerald-400"];
  return (
    <div className="mt-2.5" aria-live="polite">
      <div className="flex gap-1.5" aria-hidden>
        {[0, 1, 2].map((i) => (
          <span key={i} className={`h-1 flex-1 rounded-full ${i < score ? colors[score] : "bg-white/10"}`} />
        ))}
      </div>
      <p className="mt-1.5 text-xs text-white/45">{label}</p>
    </div>
  );
}
