import { createContext, useContext, useState, type ReactNode } from "react";
import { Alert } from "@/components/ui/Alert";
import { Button } from "@/components/ui/Button";
import { useToast } from "@/components/ui/Toast";
import { ApiError, type AdminResetPasswordResponse } from "@/lib/api";
import { formatDateTime } from "@/lib/format";
import { ConfirmDialog, CopyField, Modal, type ConfirmRequest } from "./ui";

type AdminCtx = {
  confirm: (req: ConfirmRequest) => void;
  showReset: (r: AdminResetPasswordResponse) => void;
  /** Runs an admin call, toasts the outcome, then calls onDone (usually a refresh). */
  run: (fn: () => Promise<unknown>, success: string, onDone?: () => void) => Promise<boolean>;
  canRelease: boolean;
};

const Ctx = createContext<AdminCtx | null>(null);

export function useAdmin() {
  const v = useContext(Ctx);
  if (!v) throw new Error("useAdmin outside AdminProvider");
  return v;
}

const DM_ERRORS: Record<string, string> = {
  no_discord: "This user has no Discord linked, so nothing was sent. Send them the link yourself.",
  skipped: "You chose not to DM them. Send them the link yourself.",
};

export function AdminProvider({ canRelease, children }: { canRelease: boolean; children: ReactNode }) {
  const toast = useToast();
  const [confirmReq, setConfirmReq] = useState<ConfirmRequest | null>(null);
  const [reset, setReset] = useState<AdminResetPasswordResponse | null>(null);

  const run: AdminCtx["run"] = async (fn, success, onDone) => {
    try {
      await fn();
      toast.show({ tone: "success", title: success });
      onDone?.();
      return true;
    } catch (e) {
      toast.show({ tone: "error", title: e instanceof ApiError ? e.message : "Something went wrong. Try again." });
      return false;
    }
  };

  return (
    <Ctx.Provider value={{ confirm: setConfirmReq, showReset: setReset, run, canRelease }}>
      {children}
      <ConfirmDialog request={confirmReq} onClose={() => setConfirmReq(null)} />
      <Modal
        open={reset !== null}
        onClose={() => setReset(null)}
        title="Password reset link"
        subtitle={reset ? `For ${reset.username}. Works once, until ${formatDateTime(reset.expires_at)}.` : undefined}
      >
        {reset && (
          <div className="space-y-4">
            <CopyField value={reset.manual_link} />
            {reset.delivery === "discord_dm" ? (
              <Alert tone="success">The link was also sent to their Discord DMs.</Alert>
            ) : (
              <Alert tone="warning">
                {DM_ERRORS[reset.dm_error ?? ""] ?? "Their Discord DMs are closed, so send them the link yourself."}
              </Alert>
            )}
            <p className="text-sm text-white/50">
              {reset.signed_out === 0
                ? "They had no active sessions."
                : `Signed out of ${reset.signed_out} session${reset.signed_out === 1 ? "" : "s"}.`}{" "}
              Only this newest link works.
            </p>
            <div className="flex justify-end">
              <Button size="sm" onClick={() => setReset(null)}>
                Done
              </Button>
            </div>
          </div>
        )}
      </Modal>
    </Ctx.Provider>
  );
}
