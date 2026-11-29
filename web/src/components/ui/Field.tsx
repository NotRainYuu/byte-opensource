import { forwardRef, useId, type InputHTMLAttributes, type ReactNode } from "react";

type FieldProps = InputHTMLAttributes<HTMLInputElement> & {
  label: string;
  hint?: ReactNode;
  error?: string | null;

  adornment?: ReactNode;
};

export const Field = forwardRef<HTMLInputElement, FieldProps>(function Field(
  { label, hint, error, adornment, className = "", id, ...input },
  ref,
) {
  const autoId = useId();
  const inputId = id ?? autoId;
  const describedBy = error ? `${inputId}-error` : hint ? `${inputId}-hint` : undefined;

  return (
    <div className={className}>
      <label htmlFor={inputId} className="mb-2 block text-sm font-medium text-white/80">
        {label}
      </label>
      <div className="relative">
        <input
          ref={ref}
          id={inputId}
          aria-invalid={error ? true : undefined}
          aria-describedby={describedBy}
          className={`h-12 w-full rounded-xl border bg-ink-800/80 px-4 text-[0.95rem] text-white placeholder:text-white/25 transition-[border-color,box-shadow] outline-none focus:shadow-[0_0_0_4px_rgb(109_59_255/0.18)] ${
            error ? "border-rose-400/50 focus:border-rose-300" : "border-white/10 hover:border-white/20 focus:border-brand-400"
          } ${adornment ? "pr-12" : ""}`}
          {...input}
        />
        {adornment && <div className="absolute inset-y-0 right-1.5 flex items-center">{adornment}</div>}
      </div>
      {error ? (
        <p id={`${inputId}-error`} className="mt-2 text-sm text-rose-300">
          {error}
        </p>
      ) : (
        hint && (
          <p id={`${inputId}-hint`} className="mt-2 text-xs text-white/40">
            {hint}
          </p>
        )
      )}
    </div>
  );
});
