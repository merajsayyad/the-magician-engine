import { useEffect, useMemo, useRef, useState } from "preact/hooks";
import {
  DEFAULT_ENGINE,
  STARTPOS_FEN,
  clampHashMb,
  formatEval,
  type EngineProfile,
  type EngineStatus
} from "./types/engine";
import {
  applyUciMoveToBoard,
  buildFen,
  normalizeCastling,
  parseBoardLoose,
  validateFen,
  type Side
} from "./lib/fen";
import {
  evalToBarPercent,
  invokeBridge,
  isTauriRuntime,
  listenBridge,
  parseUciBestMove,
  parseUciInfoLine
} from "./lib/uci";
import { exportPgn, parsePgn } from "./lib/pgn";

type AppMode = "analyze" | "editor" | "play";
type EditorTool = "erase" | "hand" | string;

const PIECE_GLYPHS: Record<string, string> = {
  K: "♔", Q: "♕", R: "♖", B: "♗", N: "♘", P: "♙",
  k: "♚", q: "♛", r: "♜", b: "♝", n: "♞", p: "♟"
};
const PALETTE_PIECES = ["K", "Q", "R", "B", "N", "P", "k", "q", "r", "b", "n", "p"];

export function App() {
  const [mode, setMode] = useState<AppMode>("analyze");
  const [theme, setTheme] = useState<"dark" | "light">("dark");
  const [engines, setEngines] = useState<EngineProfile[]>([DEFAULT_ENGINE]);
  const [activeEngineId, setActiveEngineId] = useState<string>(DEFAULT_ENGINE.id);
  const [hashMb, setHashMb] = useState<number>(DEFAULT_ENGINE.defaultHashMb);
  const [status, setStatus] = useState<EngineStatus>("ready");
  const [notice, setNotice] = useState<string | null>(null);

  const [fen, setFen] = useState<string>(STARTPOS_FEN);
  const [prevFenUndo, setPrevFenUndo] = useState<string | null>(null);
  const [flipped, setFlipped] = useState<boolean>(false);
  const [editorTool, setEditorTool] = useState<EditorTool>("P");
  const [selectedSq, setSelectedSq] = useState<number | null>(null);

  const [searchDepth, setSearchDepth] = useState<number>(8);
  const [moveTimeMs, setMoveTimeMs] = useState<number>(1000);
  const [evalType, setEvalType] = useState<"cp" | "mate">("cp");
  const [evalValue, setEvalValue] = useState<number>(10);
  const [pvDepth, setPvDepth] = useState<number>(0);
  const [pvNodes, setPvNodes] = useState<number>(0);
  const [pvMoves, setPvMoves] = useState<string[]>([]);
  const [pvPreviewIdx, setPvPreviewIdx] = useState<number | null>(null);
  const [gameMoves, setGameMoves] = useState<string[]>([]);

  const [showPgnModal, setShowPgnModal] = useState<boolean>(false);
  const [pgnTab, setPgnTab] = useState<"import" | "export">("import");
  const [pgnText, setPgnText] = useState<string>("");
  const [pgnError, setPgnError] = useState<string | null>(null);
  const [includeEvalComment, setIncludeEvalComment] = useState<boolean>(true);
  const [extPath, setExtPath] = useState<string>("");
  const [showAddEngine, setShowAddEngine] = useState<boolean>(false);

  const analysisIdRef = useRef<number>(1);
  const activeEngine = engines.find((e) => e.id === activeEngineId) ?? DEFAULT_ENGINE;
  const fenCheck = useMemo(() => validateFen(fen), [fen]);
  const baseBoard = useMemo(
    () => (fenCheck.parts ? fenCheck.parts.board : parseBoardLoose(fen)),
    [fenCheck.parts, fen]
  );

  // Preview board when a PV chip is tapped.
  const displayBoard = useMemo(() => {
    if (pvPreviewIdx === null || !pvMoves.length) return baseBoard;
    let cur = baseBoard;
    for (let i = 0; i <= pvPreviewIdx && i < pvMoves.length; i++) {
      const next = applyUciMoveToBoard(cur, pvMoves[i]);
      if (!next) break;
      cur = next;
    }
    return cur;
  }, [baseBoard, pvMoves, pvPreviewIdx]);

  const renderedSquares = flipped ? [...displayBoard].reverse() : displayBoard;
  const evalBarPct = evalToBarPercent(evalType, evalValue);
  const evalLabel = formatEval(evalType, evalValue);

  // Subscribe to live Android/Tauri UCI events with cancellation guard.
  useEffect(() => {
    let cancelled = false;
    let cleanupLine: (() => void) | null = null;
    let cleanupExit: (() => void) | null = null;

    void listenBridge("uci-line", (payload) => {
      if (typeof payload !== "string") return;
      const side: Side = fenCheck.parts?.turn ?? "w";
      const info = parseUciInfoLine(payload, analysisIdRef.current, side);
      if (info) {
        if (info.depth > 0) setPvDepth(info.depth);
        setEvalType(info.scoreType);
        setEvalValue(info.scoreValue);
        if (info.nodes > 0) setPvNodes(info.nodes);
        if (info.pv.length > 0) {
          setPvMoves(info.pv);
          setPvPreviewIdx(null);
        }
        return;
      }
      const best = parseUciBestMove(payload);
      if (best) {
        setStatus("stopped");
      }
    }).then((fn) => {
      if (cancelled) fn();
      else cleanupLine = fn;
    });

    void listenBridge("uci-exit", () => {
      setStatus("stopped");
      setActiveEngineId((cur) => {
        if (cur !== DEFAULT_ENGINE.id) {
          setNotice("External engine exited unexpectedly. Fell back to The Magician v1.5.0.");
          return DEFAULT_ENGINE.id;
        }
        return cur;
      });
    }).then((fn) => {
      if (cancelled) fn();
      else cleanupExit = fn;
    });

    return () => {
      cancelled = true;
      cleanupLine?.();
      cleanupExit?.();
    };
  }, [fenCheck.parts?.turn]);

  const toggleTheme = () => {
    const next = theme === "dark" ? "light" : "dark";
    setTheme(next);
    document.documentElement.setAttribute("data-theme", next);
  };

  const toggleSearch = async () => {
    if (!fenCheck.valid) {
      setNotice("Fix the FEN validation error before analyzing.");
      return;
    }
    if (status === "searching") {
      setStatus("stopped");
      await invokeBridge("stop_engine");
      return;
    }
    analysisIdRef.current += 1;
    setPvPreviewIdx(null);
    setNotice(null);
    setStatus("searching");

    if (isTauriRuntime()) {
      try {
        await invokeBridge("start_engine", {
          binaryPath: activeEngine.binaryPath,
          hashMb: clampHashMb(hashMb, activeEngine)
        });
        await invokeBridge("analyze_position", {
          fen,
          depth: searchDepth,
          movetimeMs: moveTimeMs
        });
      } catch (err) {
        setStatus("error");
        setNotice(`Engine failed (${String(err)}). Using The Magician v1.5.0 default.`);
        setActiveEngineId(DEFAULT_ENGINE.id);
      }
    }
  };

  const updateFenParts = (mutator: (board: string[], turn: Side, castle: string, ep: string) => string) => {
    const parts = fenCheck.parts ?? {
      board: parseBoardLoose(fen),
      turn: "w" as Side,
      castling: "-",
      ep: "-",
      halfmove: 0,
      fullmove: 1
    };
    const nextFen = mutator([...parts.board], parts.turn, parts.castling, parts.ep);
    setFen(nextFen);
    setPvPreviewIdx(null);
  };

  const handleSquareTap = (renderIdx: number) => {
    if (mode !== "editor") return;
    const idx = flipped ? 63 - renderIdx : renderIdx;

    updateFenParts((board, turn, castle, ep) => {
      if (editorTool === "erase") {
        board[idx] = "";
      } else if (editorTool === "hand") {
        if (selectedSq === null) {
          if (board[idx]) setSelectedSq(idx);
          return fen;
        }
        if (selectedSq !== idx && board[selectedSq]) {
          board[idx] = board[selectedSq];
          board[selectedSq] = "";
        }
        setSelectedSq(null);
      } else {
        board[idx] = board[idx] === editorTool ? "" : editorTool;
      }
      return buildFen({
        board,
        turn,
        castling: normalizeCastling(board, castle),
        ep,
        halfmove: fenCheck.parts?.halfmove ?? 0,
        fullmove: fenCheck.parts?.fullmove ?? 1
      });
    });
  };

  const handleClearBoard = () => {
    setPrevFenUndo(fen);
    setFen("8/8/8/8/8/8/8/8 w - - 0 1");
  };

  const handleAddExternalEngine = () => {
    const trimmed = extPath.trim();
    if (!trimmed) return;
    const newProfile: EngineProfile = {
      id: `ext-${Date.now()}`,
      name: trimmed.split(/[/\\]/).pop() || "External UCI",
      version: "custom",
      builtIn: false,
      protocol: "uci",
      binaryPath: trimmed,
      defaultHashMb: 16,
      minHashMb: 1,
      maxHashMb: 32
    };
    setEngines((prev) => [...prev, newProfile]);
    setActiveEngineId(newProfile.id);
    setExtPath("");
    setShowAddEngine(false);
    setNotice(`Added external UCI engine: ${newProfile.name}. Fallback remains The Magician v1.5.0.`);
  };

  const handleImportPgn = () => {
    const parsed = parsePgn(pgnText);
    if (!parsed.ok) {
      setPgnError(parsed.error);
      return;
    }
    if (parsed.data.fen) {
      const check = validateFen(parsed.data.fen);
      if (!check.valid) {
        setPgnError(`Invalid [FEN] in PGN: ${check.error}`);
        return;
      }
      setFen(parsed.data.fen);
    } else {
      setFen(STARTPOS_FEN);
    }
    setGameMoves(parsed.data.moves);
    setPgnError(null);
    setShowPgnModal(false);
    setMode("analyze");
  };

  const exportedPgn = useMemo(
    () => exportPgn(fen, STARTPOS_FEN, gameMoves, includeEvalComment ? `${evalLabel} d${pvDepth}` : undefined),
    [fen, gameMoves, includeEvalComment, evalLabel, pvDepth]
  );

  return (
    <div class="shell">
      <nav class="panel nav-panel" aria-label="Workspace navigation">
        <button class="nav-btn" aria-pressed={mode === "analyze"} onClick={() => setMode("analyze")}>
          Analyze
        </button>
        <button class="nav-btn" aria-pressed={mode === "editor"} onClick={() => setMode("editor")}>
          Editor
        </button>
        <button class="nav-btn" aria-pressed={mode === "play"} onClick={() => setMode("play")}>
          Play
        </button>
        <button class="nav-btn" onClick={() => setFlipped((f) => !f)}>
          Flip
        </button>
        <button class="nav-btn" onClick={() => { setPgnTab("import"); setPgnError(null); setShowPgnModal(true); }}>
          PGN
        </button>
        <button class="nav-btn" onClick={toggleTheme}>
          {theme === "dark" ? "Light" : "Dark"}
        </button>
      </nav>

      <main class="board-stage">
        <div class="board-row">
          <div
            class="eval-bar"
            aria-label={
              evalType === "mate"
                ? `Evaluation: ${evalValue >= 0 ? "White" : "Black"} mate in ${Math.abs(evalValue)}`
                : `Evaluation: ${evalLabel} pawns`
            }
          >
            <div class="eval-fill" style={{ height: `${flipped ? 100 - evalBarPct : evalBarPct}%` }} />
          </div>
          <div class="chessboard" role="grid" aria-label="Chessboard">
            {renderedSquares.map((piece, idx) => {
              const absIdx = flipped ? 63 - idx : idx;
              const r = Math.floor(idx / 8);
              const c = idx % 8;
              const isLight = (r + c) % 2 === 0;
              return (
                <button
                  type="button"
                  key={idx}
                  role="gridcell"
                  class={`sq ${isLight ? "light" : "dark"}`}
                  aria-label={piece ? `Piece ${piece}` : "Empty square"}
                  aria-pressed={mode === "editor" && selectedSq === absIdx}
                  onClick={() => handleSquareTap(idx)}
                >
                  {PIECE_GLYPHS[piece] ?? ""}
                </button>
              );
            })}
          </div>
        </div>

        <div class="panel pv-strip tabular" aria-live="polite">
          <strong>{evalLabel}</strong>
          <span>d{pvDepth}</span>
          {pvNodes > 0 && <span>{pvNodes.toLocaleString()}n</span>}
          {pvMoves.length === 0 ? (
            <span>
              Offline UCI · {activeEngine.name} v{activeEngine.version}
            </span>
          ) : (
            pvMoves.map((mv, i) => (
              <button
                key={`${mv}-${i}`}
                type="button"
                class="pv-chip"
                aria-pressed={pvPreviewIdx === i}
                onClick={() => setPvPreviewIdx(pvPreviewIdx === i ? null : i)}
              >
                {mv}
              </button>
            ))
          )}
          {pvPreviewIdx !== null && (
            <button type="button" class="pv-chip" onClick={() => setPvPreviewIdx(null)}>
              Return to game
            </button>
          )}
        </div>
      </main>

      <aside class="panel">
        <div class="row" style={{ justifyContent: "space-between" }}>
          <h2 style={{ margin: 0, fontSize: "1.05rem" }}>Engine</h2>
          <span class="badge">
            {status === "searching"
              ? "◐ Searching"
              : status === "ready"
              ? "● Ready"
              : status === "error"
              ? "! Error"
              : "■ Stopped"}
          </span>
        </div>

        {notice && (
          <div class="field warn-text" role="status">
            {notice}
          </div>
        )}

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
          <button type="button" class="cta-btn" onClick={() => setShowAddEngine((v) => !v)}>
            + Add External UCI Engine
          </button>
          {showAddEngine && (
            <div class="row">
              <input
                type="text"
                placeholder="Android ABI binary path (e.g. libext.so)"
                value={extPath}
                onInput={(e) => setExtPath((e.target as HTMLInputElement).value)}
              />
              <button type="button" class="cta-btn" onClick={handleAddExternalEngine}>
                Register Engine
              </button>
            </div>
          )}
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

        {mode !== "editor" && (
          <>
            <div class="row field">
              <label class="muted" htmlFor="depth-input">Depth</label>
              <input
                id="depth-input"
                type="number"
                min={1}
                max={40}
                value={searchDepth}
                onInput={(e) => setSearchDepth(Math.max(1, Math.min(40, Number((e.target as HTMLInputElement).value) || 1)))}
              />
              <label class="muted" htmlFor="movetime-input">Move Time (ms)</label>
              <input
                id="movetime-input"
                type="number"
                min={50}
                step={50}
                value={moveTimeMs}
                onInput={(e) => setMoveTimeMs(Math.max(50, Number((e.target as HTMLInputElement).value) || 50))}
              />
            </div>

            <div class="field">
              <button
                type="button"
                class="cta-btn primary"
                disabled={!fenCheck.valid}
                onClick={() => void toggleSearch()}
              >
                {status === "searching" ? "Stop Analysis" : "Analyze Position"}
              </button>
            </div>

            <div class="field muted">
              <div>
                Target: <strong>Android APK</strong> · NDK <code>libmagician.so</code> (<code>v1.5.0</code>)
              </div>
              {gameMoves.length > 0 && (
                <div>Moves loaded: {gameMoves.join(" ")}</div>
              )}
            </div>
          </>
        )}

        {mode === "editor" && (
          <div class="field">
            <label class="muted" htmlFor="fen-input">
              Board Editor FEN (6 fields)
            </label>
            <input
              id="fen-input"
              type="text"
              value={fen}
              aria-invalid={!fenCheck.valid}
              onInput={(e) => setFen((e.target as HTMLInputElement).value)}
            />
            {!fenCheck.valid && (
              <div class="error-text" role="alert">
                ! {fenCheck.error}
              </div>
            )}

            <div class="palette" aria-label="Piece palette">
              {PALETTE_PIECES.map((p) => (
                <button
                  type="button"
                  key={p}
                  aria-label={`Select piece ${p}`}
                  aria-pressed={editorTool === p}
                  onClick={() => { setEditorTool(p); setSelectedSq(null); }}
                >
                  {PIECE_GLYPHS[p]}
                </button>
              ))}
              <button
                type="button"
                aria-label="Erase tool"
                aria-pressed={editorTool === "erase"}
                onClick={() => { setEditorTool("erase"); setSelectedSq(null); }}
              >
                ✕
              </button>
              <button
                type="button"
                aria-label="Move tool"
                aria-pressed={editorTool === "hand"}
                onClick={() => setEditorTool("hand")}
              >
                ⇄
              </button>
            </div>

            <div class="row">
              <button
                type="button"
                class="nav-btn"
                aria-pressed={(fenCheck.parts?.turn ?? "w") === "w"}
                onClick={() => updateFenParts((b, _t, c, ep) => buildFen({ board: b, turn: "w", castling: c, ep, halfmove: 0, fullmove: fenCheck.parts?.fullmove ?? 1 }))}
              >
                White (w)
              </button>
              <button
                type="button"
                class="nav-btn"
                aria-pressed={(fenCheck.parts?.turn ?? "w") === "b"}
                onClick={() => updateFenParts((b, _t, c, ep) => buildFen({ board: b, turn: "b", castling: c, ep, halfmove: 0, fullmove: fenCheck.parts?.fullmove ?? 1 }))}
              >
                Black (b)
              </button>
            </div>

            <div class="row" aria-label="Castling rights">
              {(["K", "Q", "k", "q"] as const).map((flag) => {
                const curCastle = fenCheck.parts?.castling ?? "-";
                const enabled = curCastle.includes(flag);
                return (
                  <label key={flag} class="muted">
                    <input
                      type="checkbox"
                      checked={enabled}
                      onChange={() =>
                        updateFenParts((b, t, c, ep) => {
                          const nextSet = new Set(c === "-" ? [] : c.split(""));
                          if (nextSet.has(flag)) nextSet.delete(flag);
                          else nextSet.add(flag);
                          const ordered = ["K", "Q", "k", "q"].filter((f) => nextSet.has(f)).join("");
                          return buildFen({
                            board: b,
                            turn: t,
                            castling: normalizeCastling(b, ordered),
                            ep,
                            halfmove: fenCheck.parts?.halfmove ?? 0,
                            fullmove: fenCheck.parts?.fullmove ?? 1
                          });
                        })
                      }
                    />{" "}
                    {flag}
                  </label>
                );
              })}
            </div>

            <div class="row">
              <button type="button" class="nav-btn" onClick={handleClearBoard}>
                Clear Board
              </button>
              {prevFenUndo && (
                <button
                  type="button"
                  class="nav-btn"
                  onClick={() => { setFen(prevFenUndo); setPrevFenUndo(null); }}
                >
                  Undo Clear
                </button>
              )}
              <button type="button" class="nav-btn" onClick={() => { setPrevFenUndo(null); setFen(STARTPOS_FEN); }}>
                Start Position
              </button>
            </div>

            <button
              type="button"
              class="cta-btn primary"
              disabled={!fenCheck.valid}
              onClick={() => { setMode("analyze"); void toggleSearch(); }}
            >
              Analyze Position
            </button>
            <button
              type="button"
              class="cta-btn"
              disabled={!fenCheck.valid}
              onClick={() => setMode("play")}
            >
              Play From Here
            </button>
          </div>
        )}
      </aside>

      {showPgnModal && (
        <div class="modal-backdrop" role="dialog" aria-modal="true" aria-label="PGN Import and Export">
          <div class="panel modal">
            <div class="row" style={{ justifyContent: "space-between" }}>
              <div class="row">
                <button type="button" class="nav-btn" aria-pressed={pgnTab === "import"} onClick={() => setPgnTab("import")}>
                  Import PGN
                </button>
                <button type="button" class="nav-btn" aria-pressed={pgnTab === "export"} onClick={() => setPgnTab("export")}>
                  Export PGN
                </button>
              </div>
              <button type="button" class="nav-btn" onClick={() => setShowPgnModal(false)}>
                Close
              </button>
            </div>

            {pgnTab === "import" ? (
              <div class="field">
                <textarea
                  rows={7}
                  placeholder='Paste PGN (supports [FEN "..."])'
                  value={pgnText}
                  onInput={(e) => setPgnText((e.target as HTMLTextAreaElement).value)}
                />
                {pgnError && <div class="error-text" role="alert">! {pgnError}</div>}
                <button type="button" class="cta-btn primary" onClick={handleImportPgn}>
                  Load PGN
                </button>
              </div>
            ) : (
              <div class="field">
                <label class="muted">
                  <input
                    type="checkbox"
                    checked={includeEvalComment}
                    onChange={(e) => setIncludeEvalComment((e.target as HTMLInputElement).checked)}
                  />{" "}
                  Include engine eval comment
                </label>
                <textarea rows={7} readOnly value={exportedPgn} />
                <button
                  type="button"
                  class="cta-btn primary"
                  onClick={() => void navigator.clipboard?.writeText(exportedPgn)}
                >
                  Copy PGN
                </button>
              </div>
            )}
          </div>
        </div>
      )}
    </div>
  );
}
