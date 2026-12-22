export type Side = "w" | "b";

export interface FenParts {
  board: string[]; // length 64, index 0 = a8 .. 63 = h1
  turn: Side;
  castling: string; // subset of "KQkq" or "-"
  ep: string; // "-" or e.g. "e3"
  halfmove: number;
  fullmove: number;
}

export interface FenValidationResult {
  valid: boolean;
  error: string | null;
  parts: FenParts | null;
}

const VALID_PIECES = new Set(["P", "N", "B", "R", "Q", "K", "p", "n", "b", "r", "q", "k"]);

function isWhitePiece(p: string): boolean {
  return p >= "A" && p <= "Z";
}

function squareToIndex(sq: string): number {
  const file = sq.charCodeAt(0) - 97; // 'a'..'h' -> 0..7
  const rank = Number(sq[1]) - 1; // '1'..'8' -> 0..7
  return (7 - rank) * 8 + file; // row 0 = rank 8
}

function isSquareAttacked(board: string[], targetIdx: number, byWhite: boolean): boolean {
  const tr = Math.floor(targetIdx / 8);
  const tf = targetIdx % 8;

  // Pawn attacks.
  const pawnChar = byWhite ? "P" : "p";
  const pawnRow = byWhite ? tr + 1 : tr - 1;
  if (pawnRow >= 0 && pawnRow < 8) {
    if (tf - 1 >= 0 && board[pawnRow * 8 + tf - 1] === pawnChar) return true;
    if (tf + 1 < 8 && board[pawnRow * 8 + tf + 1] === pawnChar) return true;
  }

  // Knight attacks.
  const knightChar = byWhite ? "N" : "n";
  const knightDeltas = [
    [-2, -1], [-2, 1], [-1, -2], [-1, 2],
    [1, -2], [1, 2], [2, -1], [2, 1]
  ];
  for (const [dr, df] of knightDeltas) {
    const r = tr + dr;
    const f = tf + df;
    if (r >= 0 && r < 8 && f >= 0 && f < 8 && board[r * 8 + f] === knightChar) {
      return true;
    }
  }

  // King attacks.
  const kingChar = byWhite ? "K" : "k";
  for (let dr = -1; dr <= 1; dr++) {
    for (let df = -1; df <= 1; df++) {
      if (dr === 0 && df === 0) continue;
      const r = tr + dr;
      const f = tf + df;
      if (r >= 0 && r < 8 && f >= 0 && f < 8 && board[r * 8 + f] === kingChar) {
        return true;
      }
    }
  }

  // Rook / Queen orthogonal rays.
  const rookChar = byWhite ? "R" : "r";
  const queenChar = byWhite ? "Q" : "q";
  const ortho = [[-1, 0], [1, 0], [0, -1], [0, 1]];
  for (const [dr, df] of ortho) {
    let r = tr + dr;
    let f = tf + df;
    while (r >= 0 && r < 8 && f >= 0 && f < 8) {
      const p = board[r * 8 + f];
      if (p !== "") {
        if (p === rookChar || p === queenChar) return true;
        break;
      }
      r += dr;
      f += df;
    }
  }

  // Bishop / Queen diagonal rays.
  const bishopChar = byWhite ? "B" : "b";
  const diag = [[-1, -1], [-1, 1], [1, -1], [1, 1]];
  for (const [dr, df] of diag) {
    let r = tr + dr;
    let f = tf + df;
    while (r >= 0 && r < 8 && f >= 0 && f < 8) {
      const p = board[r * 8 + f];
      if (p !== "") {
        if (p === bishopChar || p === queenChar) return true;
        break;
      }
      r += dr;
      f += df;
    }
  }

  return false;
}

export function validateFen(fen: string): FenValidationResult {
  const fields = fen.trim().split(/\s+/);
  if (fields.length !== 6) {
    return { valid: false, error: "FEN must have exactly 6 space-separated fields.", parts: null };
  }

  const [placement, turnStr, castleStr, epStr, halfStr, fullStr] = fields;
  const ranks = placement.split("/");
  if (ranks.length !== 8) {
    return { valid: false, error: "Piece placement must have exactly 8 ranks.", parts: null };
  }

  const board: string[] = [];
  let whiteKings = 0;
  let blackKings = 0;
  let whiteKingIdx = -1;
  let blackKingIdx = -1;

  for (let r = 0; r < 8; r++) {
    let width = 0;
    for (const ch of ranks[r]) {
      if (ch >= "1" && ch <= "8") {
        const empty = Number(ch);
        for (let i = 0; i < empty; i++) board.push("");
        width += empty;
      } else if (VALID_PIECES.has(ch)) {
        if ((r === 0 || r === 7) && (ch === "P" || ch === "p")) {
          return { valid: false, error: "Pawns cannot occupy rank 1 or rank 8.", parts: null };
        }
        if (ch === "K") {
          whiteKings++;
          whiteKingIdx = board.length;
        } else if (ch === "k") {
          blackKings++;
          blackKingIdx = board.length;
        }
        board.push(ch);
        width++;
      } else {
        return { valid: false, error: `Invalid piece symbol '${ch}'.`, parts: null };
      }
    }
    if (width !== 8) {
      return { valid: false, error: `Rank ${8 - r} must total 8 squares (got ${width}).`, parts: null };
    }
  }

  if (whiteKings !== 1 || blackKings !== 1) {
    return { valid: false, error: "Position must contain exactly 1 White king and 1 Black king.", parts: null };
  }

  const wkr = Math.floor(whiteKingIdx / 8);
  const wkf = whiteKingIdx % 8;
  const bkr = Math.floor(blackKingIdx / 8);
  const bkf = blackKingIdx % 8;
  if (Math.abs(wkr - bkr) <= 1 && Math.abs(wkf - bkf) <= 1) {
    return { valid: false, error: "Kings cannot be adjacent.", parts: null };
  }

  if (turnStr !== "w" && turnStr !== "b") {
    return { valid: false, error: "Side to move must be 'w' or 'b'.", parts: null };
  }

  // Castling rights validation.
  let castling = "";
  if (castleStr !== "-") {
    const seen = new Set<string>();
    for (const ch of castleStr) {
      if (!"KQkq".includes(ch) || seen.has(ch)) {
        return { valid: false, error: `Invalid castling rights '${castleStr}'.`, parts: null };
      }
      seen.add(ch);
    }
    if (seen.has("K") && (board[60] !== "K" || board[63] !== "R")) {
      return { valid: false, error: "White kingside castling requires K on e1 and R on h1.", parts: null };
    }
    if (seen.has("Q") && (board[60] !== "K" || board[56] !== "R")) {
      return { valid: false, error: "White queenside castling requires K on e1 and R on a1.", parts: null };
    }
    if (seen.has("k") && (board[4] !== "k" || board[7] !== "r")) {
      return { valid: false, error: "Black kingside castling requires k on e8 and r on h8.", parts: null };
    }
    if (seen.has("q") && (board[4] !== "k" || board[0] !== "r")) {
      return { valid: false, error: "Black queenside castling requires k on e8 and r on a8.", parts: null };
    }
    castling = castleStr;
  } else {
    castling = "-";
  }

  // En passant validation.
  if (epStr !== "-") {
    if (!/^[a-h][1-8]$/.test(epStr)) {
      return { valid: false, error: `Invalid en passant square '${epStr}'.`, parts: null };
    }
    const expectedRank = turnStr === "w" ? "6" : "3";
    if (epStr[1] !== expectedRank) {
      return { valid: false, error: `En passant square for '${turnStr}' must be on rank ${expectedRank}.`, parts: null };
    }
    const epIdx = squareToIndex(epStr);
    if (board[epIdx] !== "") {
      return { valid: false, error: "En passant target square must be empty.", parts: null };
    }
    const pawnIdx = turnStr === "w" ? epIdx + 8 : epIdx - 8;
    const originIdx = turnStr === "w" ? epIdx - 8 : epIdx + 8;
    const expectedPawn = turnStr === "w" ? "p" : "P";
    if (board[pawnIdx] !== expectedPawn || board[originIdx] !== "") {
      return { valid: false, error: "En passant square lacks a valid adjacent pawn.", parts: null };
    }
  }

  if (!/^\d+$/.test(halfStr) || !/^\d+$/.test(fullStr)) {
    return { valid: false, error: "Halfmove and fullmove clocks must be non-negative integers.", parts: null };
  }
  const halfmove = Number(halfStr);
  const fullmove = Number(fullStr);
  if (fullmove < 1) {
    return { valid: false, error: "Fullmove number must be at least 1.", parts: null };
  }

  // Non-moving side cannot already be in check.
  const nonMovingKingIdx = turnStr === "w" ? blackKingIdx : whiteKingIdx;
  const attackerIsWhite = turnStr === "w";
  if (isSquareAttacked(board, nonMovingKingIdx, attackerIsWhite)) {
    return { valid: false, error: "Non-moving side's king cannot already be in check.", parts: null };
  }

  return {
    valid: true,
    error: null,
    parts: { board, turn: turnStr, castling, ep: epStr, halfmove, fullmove }
  };
}

export function parseBoardLoose(fen: string): string[] {
  const placement = fen.trim().split(/\s+/)[0] ?? "";
  const squares: string[] = [];
  for (const ch of placement) {
    if (ch === "/") continue;
    if (ch >= "1" && ch <= "8") {
      for (let i = 0; i < Number(ch); i++) squares.push("");
    } else if (VALID_PIECES.has(ch)) {
      squares.push(ch);
    }
  }
  return squares.length === 64 ? squares : new Array(64).fill("");
}

export function normalizeCastling(board: string[], raw: string): string {
  let out = "";
  if (raw.includes("K") && board[60] === "K" && board[63] === "R") out += "K";
  if (raw.includes("Q") && board[60] === "K" && board[56] === "R") out += "Q";
  if (raw.includes("k") && board[4] === "k" && board[7] === "r") out += "k";
  if (raw.includes("q") && board[4] === "k" && board[0] === "r") out += "q";
  return out || "-";
}

export function buildFen(parts: FenParts): string {
  const ranks: string[] = [];
  for (let r = 0; r < 8; r++) {
    let empty = 0;
    let line = "";
    for (let f = 0; f < 8; f++) {
      const p = parts.board[r * 8 + f];
      if (!p) {
        empty++;
      } else {
        if (empty > 0) {
          line += String(empty);
          empty = 0;
        }
        line += p;
      }
    }
    if (empty > 0) line += String(empty);
    ranks.push(line);
  }
  return `${ranks.join("/")} ${parts.turn} ${parts.castling || "-"} ${parts.ep || "-"} ${parts.halfmove} ${parts.fullmove}`;
}

export function applyUciMoveToBoard(board: string[], uci: string): string[] | null {
  if (!/^[a-h][1-8][a-h][1-8][qrbn]?$/.test(uci)) return null;
  const from = squareToIndex(uci.slice(0, 2));
  const to = squareToIndex(uci.slice(2, 4));
  const piece = board[from];
  if (!piece) return null;
  const next = [...board];
  next[from] = "";
  if (uci.length === 5) {
    const promo = uci[4];
    next[to] = isWhitePiece(piece) ? promo.toUpperCase() : promo.toLowerCase();
  } else {
    next[to] = piece;
  }
  // Handle castling rook shift for visual PV preview.
  if (piece === "K" && from === 60 && to === 62) { next[63] = ""; next[61] = "R"; }
  if (piece === "K" && from === 60 && to === 58) { next[56] = ""; next[59] = "R"; }
  if (piece === "k" && from === 4 && to === 6) { next[7] = ""; next[5] = "r"; }
  if (piece === "k" && from === 4 && to === 2) { next[0] = ""; next[3] = "r"; }
  return next;
}
