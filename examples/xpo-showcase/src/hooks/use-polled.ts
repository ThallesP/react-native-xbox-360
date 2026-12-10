import { useEffect, useRef, useState } from "react";

export function usePolled<Value>(load: () => Promise<Value>, intervalMs: number) {
  const [value, setValue] = useState<Value | null>(null);
  const loadRef = useRef(load);
  loadRef.current = load;

  useEffect(() => {
    let isMounted = true;
    function refresh() {
      loadRef.current().then((next) => {
        if (isMounted) setValue(next);
      });
    }
    refresh();
    const timer = setInterval(refresh, intervalMs);
    return () => {
      isMounted = false;
      clearInterval(timer);
    };
  }, [intervalMs]);

  return value;
}
