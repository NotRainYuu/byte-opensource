import { useCallback, useEffect, useRef, useState } from "react";

type ResourceState<T> = { data: T | null; error: unknown; loading: boolean };

export function useResource<T>(load: () => Promise<T>, onError?: (error: unknown) => void) {
  const [state, setState] = useState<ResourceState<T>>({ data: null, error: null, loading: true });
  const requestId = useRef(0);
  const loadRef = useRef(load);
  const errorRef = useRef(onError);
  loadRef.current = load;
  errorRef.current = onError;

  const reload = useCallback(async () => {
    const id = ++requestId.current;
    setState((s) => ({ ...s, loading: true, error: null }));
    try {
      const data = await loadRef.current();
      if (id === requestId.current) setState({ data, error: null, loading: false });
    } catch (error) {
      if (id !== requestId.current) return;
      setState((s) => ({ data: s.data, error, loading: false }));
      errorRef.current?.(error);
    }
  }, []);

  useEffect(() => {
    void reload();
    return () => {
      requestId.current++;
    };
  }, [reload]);

  return { ...state, reload };
}
