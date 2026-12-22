export type EngineStatus = "ready" | "searching" | "stopped" | "error";

export interface EngineProfile {
  id: string;
  name: string;
  version: string;
  builtIn: boolean;
  protocol: "uci";
  binaryPath: string;
  defaultHashMb: number;
  minHashMb: number;
  maxHashMb: number;
}

export interface SearchInfoEvent {
  analysisId: number;
  depth: number;
  scoreType: "cp" | "mate";
  scoreValue: number; // White-perspective normalized
  nodes: number;
  timeMs: number;
  pv: string[];
}

export interface BestMoveEvent {
  analysisId: number;
  bestMove: string;
}

export const DEFAULT_ENGINE: EngineProfile = {
  id: "the-magician-builtin",
  name: "The Magician",
  version: "1.5.0",
  builtIn: true,
  protocol: "uci",
  binaryPath: "libmagician.so",
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 32
};

export const STARTPOS_FEN =
  "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

export function clampHashMb(value: number, profile: EngineProfile = DEFAULT_ENGINE): number {
  if (!Number.isFinite(value)) return profile.defaultHashMb;
  return Math.max(profile.minHashMb, Math.min(profile.maxHashMb, Math.round(value)));
}

export function formatEval(scoreType: "cp" | "mate", scoreValue: number): string {
  if (scoreType === "mate") {
    return scoreValue >= 0 ? `M${scoreValue}` : `-M${Math.abs(scoreValue)}`;
  }
  const pawns = (scoreValue / 100).toFixed(2);
  return scoreValue > 0 ? `+${pawns}` : pawns;
}
