import type { Side } from "./fen";
import type { SearchInfoEvent } from "../types/engine";

interface TauriInternals {
  invoke: (cmd: string, args?: Record<string, unknown>) => Promise<unknown>;
  transformCallback?: (cb: (event: { payload: unknown }) => void, once?: boolean) => number;
}

function getTauri(): TauriInternals | null {
  const w = globalThis as unknown as { __TAURI_INTERNALS__?: TauriInternals };
  return w.__TAURI_INTERNALS__ ?? null;
}

export function isTauriRuntime(): boolean {
  return getTauri() !== null;
}

export async function invokeBridge<T = unknown>(
  cmd: string,
  args?: Record<string, unknown>
): Promise<T | null> {
  const tauri = getTauri();
  if (!tauri) return null;
  return (await tauri.invoke(cmd, args)) as T;
}

export async function listenBridge(
  eventName: string,
  handler: (payload: unknown) => void
): Promise<() => void> {
  const tauri = getTauri();
  if (!tauri || !tauri.transformCallback) {
    return () => {};
  }
  const cbId = tauri.transformCallback((evt) => handler(evt.payload));
  try {
    const unlistenId = (await tauri.invoke("plugin:event|listen", {
      event: eventName,
      target: { kind: "Any" },
      handler: cbId
    })) as number;
    return () => {
      void tauri
        .invoke("plugin:event|unlisten", { event: eventName, eventId: unlistenId })
        .catch(() => {});
    };
  } catch {
    return () => {};
  }
}

export function parseUciInfoLine(
  line: string,
  analysisId: number,
  sideToMove: Side
): SearchInfoEvent | null {
  const tokens = line.trim().split(/\s+/);
  if (tokens[0] !== "info") return null;

  let depth = 0;
  let scoreType: "cp" | "mate" = "cp";
  let rawScore = 0;
  let nodes = 0;
  let timeMs = 0;
  let pv: string[] = [];
  let hasScore = false;

  for (let i = 1; i < tokens.length; i++) {
    const tok = tokens[i];
    if (tok === "depth" && i + 1 < tokens.length) {
      depth = Number(tokens[++i]) || 0;
    } else if (tok === "score" && i + 2 < tokens.length) {
      const kind = tokens[++i];
      const val = Number(tokens[++i]);
      if ((kind === "cp" || kind === "mate") && Number.isFinite(val)) {
        scoreType = kind;
        rawScore = val;
        hasScore = true;
      }
    } else if (tok === "nodes" && i + 1 < tokens.length) {
      nodes = Number(tokens[++i]) || 0;
    } else if (tok === "time" && i + 1 < tokens.length) {
      timeMs = Number(tokens[++i]) || 0;
    } else if (tok === "pv") {
      pv = tokens.slice(i + 1).filter((m) => /^[a-h][1-8][a-h][1-8][qrbn]?$/.test(m));
      break;
    }
  }

  if (depth <= 0 && !hasScore && pv.length === 0) return null;

  // Normalize strictly once to White's perspective (avoid -0).
  const normalized = sideToMove === "b" ? -rawScore : rawScore;
  const scoreValue = normalized === 0 ? 0 : normalized;
  return { analysisId, depth, scoreType, scoreValue, nodes, timeMs, pv };
}

export function parseUciBestMove(line: string): string | null {
  const m = line.trim().match(/^bestmove\s+([a-h][1-8][a-h][1-8][qrbn]?|0000)\b/);
  return m ? m[1] : null;
}

export function evalToBarPercent(scoreType: "cp" | "mate", scoreValue: number): number {
  if (scoreType === "mate") {
    return scoreValue >= 0 ? 96 : 4;
  }
  const pawns = scoreValue / 100;
  // Smooth sigmoid-like clamp mapping [-8, +8] pawns cleanly into [5%, 95%].
  const pct = 50 + 50 * Math.tanh(pawns / 3.2);
  return Math.max(5, Math.min(95, Math.round(pct)));
}
