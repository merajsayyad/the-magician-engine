import { useState } from "preact/hooks";
import {
  DEFAULT_ENGINE,
  STARTPOS_FEN,
  clampHashMb,
  formatEval,
  type EngineProfile,
  type EngineStatus
} from "./types/engine";

type AppMode = "analyze" | "editor" | "play";

const PIECE_GLYPHS: Record<string, string> = {
  K: "♔", Q: "♕", R: "♖", B: "♗", N: "♘", P: "♙",
  k: "♚", q: "♛", r: "♜", b: "♝", n: "♞", p: "♟"
};

function parseBoard(fen: string): string[] {
  const placement = fen.trim().split(/\s+/)[0] ?? "";
  const squares: string[] = [];
  for (const ch of placement) {
    if (ch === "/") continue;
    if (ch >= "1" && ch <= "8") {
      for (let i = 0; i < Number(ch); i++) squares.push("");
    } else {
      squares.push(ch);
    }
  }
  return squares.length === 64 ? squares : new Array(64).fill("");
}

export function App() {
  const [mode, setMode] = useState<AppMode>("analyze");
  const [theme, setTheme] = useState<"dark" | "light">("dark");
  const [engines] = useState<EngineProfile[]>([DEFAULT_ENGINE]);
  const [activeEngineId, setActiveEngineId] = useState<string>(DEFAULT_ENGINE.id);
  const [hashMb, setHashMb] = useState<number>(DEFAULT_ENGINE.defaultHashMb);
  const [status, setStatus] = useState<EngineStatus>("ready");
  const [fen, setFen] = useState<string>(STARTPOS_FEN);
  const [flipped, setFlipped] = useState<boolean>(false);

  const activeEngine = engines.find((e) => e.id === activeEngineId) ?? DEFAULT_ENGINE;
  const squares = parseBoard(fen);
  const renderedSquares = flipped ? [...squares].reverse() : squares;

  const toggleTheme = () => {
    const next = theme === "dark" ? "light" : "dark";
    setTheme(next);
    document.documentElement.setAttribute("data-theme", next);
  };

  return (
    <div class="shell">
      <nav class="panel nav-panel" aria-label="Workspace navigation">
        <button class="nav-btn" aria-pressed={mode === "analyze"} onClick={() => setMode("analyze")}>
          Analyze
        </button>
        <button class="nav-btn" aria-pressed={mode === "editor"} onClick={() => setMode("editor")}>
          Board Editor
        </button>
        <button class="nav-btn" aria-pressed={mode === "play"} onClick={() => setMode("play")}>
          Play
        </button>
        <button class="nav-btn" onClick={() => setFlipped((f) => !f)}>
          Flip Board
        </button>
        <button class="nav-btn" onClick={toggleTheme}>
          Theme: {theme === "dark" ? "Dark" : "Light"}
        </button>
      </nav>

      <main class="board-stage">
        <div class="board-row">
          <div class="eval-bar" aria-label="Evaluation: White plus 0.10 pawns">
            <div class="eval-fill" style={{ height: "52%" }} />
          </div>
          <div class="chessboard" role="grid" aria-label="Chessboard">
            {renderedSquares.map((piece, idx) => {
              const r = Math.floor(idx / 8);
              const c = idx % 8;
              const isLight = (r + c) % 2 === 0;
              return (
                <div
                  key={idx}
                  role="gridcell"
                  class={`sq ${isLight ? "light" : "dark"}`}
                  aria-label={piece ? `Piece ${piece}` : "Empty square"}
                >
                  {PIECE_GLYPHS[piece] ?? ""}
                </div>
              );
            })}
          </div>
        </div>

        <div class="panel pv-strip tabular" aria-live="polite">
          <strong>{formatEval("cp", 10)}</strong> · d0 · Offline UCI ready · {activeEngine.name}{" "}
          v{activeEngine.version}
        </div>
      </main>

      <aside class="panel">
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
          <h2 style={{ margin: 0, fontSize: "1.05rem" }}>Engine</h2>
          <span class="badge">
            {status === "searching" ? "◐ Searching" : status === "ready" ? "● Ready" : "■ Stopped"}
          </span>
        </div>

        <div class="field">
          <label class="muted" htmlFor="engine-select">
            Active UCI Engine (The Magician pinned default)
          </label>
          <select
            id="engine-select"
            value={activeEngineId}
            onChange={(e) => setActiveEngineId((e.target as HTMLSelectElement).value)}
          >
            {engines.map((eng) => (
              <option key={eng.id} value={eng.id}>
                {eng.name} v{eng.version} {eng.builtIn ? "(Default)" : ""}
              </option>
            ))}
          </select>
        </div>

        <div class="field">
          <label class="muted tabular" htmlFor="hash-slider">
            Hash Size: {hashMb} MB (clamped {activeEngine.minHashMb}–{activeEngine.maxHashMb} MB)
          </label>
          <input
            id="hash-slider"
            type="range"
            min={activeEngine.minHashMb}
            max={activeEngine.maxHashMb}
            step={1}
            value={hashMb}
            aria-label="Engine hash size in megabytes"
            onInput={(e) => setHashMb(clampHashMb(Number((e.target as HTMLInputElement).value), activeEngine))}
          />
        </div>

        <div class="field">
          <button
            class="cta-btn primary"
            onClick={() => setStatus((s) => (s === "searching" ? "stopped" : "searching"))}
          >
            {status === "searching" ? "Stop Analysis" : "Analyze Position"}
          </button>
        </div>

        {mode === "editor" && (
          <div class="field">
            <label class="muted" htmlFor="fen-input">
              Board Editor FEN
            </label>
            <input
              id="fen-input"
              type="text"
              value={fen}
              onInput={(e) => setFen((e.target as HTMLInputElement).value)}
            />
            <div class="palette" aria-label="Piece palette">
              {Object.keys(PIECE_GLYPHS).map((p) => (
                <button key={p} aria-label={`Select piece ${p}`}>
                  {PIECE_GLYPHS[p]}
                </button>
              ))}
            </div>
            <button class="cta-btn" onClick={() => setFen(STARTPOS_FEN)}>
              Reset Start Position
            </button>
          </div>
        )}

        {mode !== "editor" && (
          <div class="field">
            <div class="muted">
              Mode: <strong>{mode === "analyze" ? "Game Analysis" : "Local Play"}</strong>
            </div>
            <div class="muted">
              Target: <strong>Android APK</strong> · Next: bundle NDK-built{" "}
              <code>libmagician.so</code> (<code>v1.5.0</code>) and wire live{" "}
              <code>uci-line</code> / <code>uci-exit</code> events.
            </div>
          </div>
        )}
      </aside>
    </div>
  );
}
