export interface ParsedPgn {
  headers: Record<string, string>;
  fen: string | null;
  moves: string[];
}

export function parsePgn(input: string): { ok: true; data: ParsedPgn } | { ok: false; error: string } {
  const text = input.trim();
  if (!text) {
    return { ok: false, error: "PGN input is empty." };
  }

  const headers: Record<string, string> = {};
  const headerRe = /^\[([A-Za-z0-9_]+)\s+"([^"]*)"\]$/gm;
  let match: RegExpExecArray | null;
  while ((match = headerRe.exec(text)) !== null) {
    headers[match[1]] = match[2];
  }

  // Strip headers, brace comments, semicolon comments, and nested RAV parens.
  let cleaned = text
    .replace(/^\[[^\]]*\]\s*$/gm, " ")
    .replace(/\{[^}]*\}/g, " ")
    .replace(/;[^\n]*/g, " ");
  let prevLen = -1;
  while (cleaned.length !== prevLen) {
    prevLen = cleaned.length;
    cleaned = cleaned.replace(/\([^()]*\)/g, " ");
  }
  const body = cleaned
    .replace(/\b(1-0|0-1|1\/2-1\/2)\b/g, " ")
    .replace(/(^|\s)\*(?=\s|$)/g, " ")
    .replace(/\d+\.(\.\.)?/g, " ")
    .replace(/\$\d+/g, " ")
    .trim();

  const moves = body ? body.split(/\s+/).filter(Boolean) : [];
  if (moves.length === 0 && !headers.FEN) {
    return { ok: false, error: "No moves or [FEN] header found in PGN." };
  }

  return {
    ok: true,
    data: {
      headers,
      fen: headers.FEN ?? null,
      moves
    }
  };
}

export function exportPgn(
  fen: string,
  startposFen: string,
  moves: string[],
  evalComment?: string
): string {
  const lines = [
    '[Event "The Magician Chess Analysis"]',
    '[Site "Offline Android"]',
    '[White "White"]',
    '[Black "Black"]',
    '[Result "*"]'
  ];
  if (fen.trim() !== startposFen.trim()) {
    lines.push('[SetUp "1"]');
    lines.push(`[FEN "${fen.trim()}"]`);
  }
  lines.push("");

  const fields = fen.trim().split(/\s+/);
  const blackStarts = fields[1] === "b";
  const baseMoveNum = Math.max(1, Number(fields[5]) || 1);
  const chunks: string[] = [];
  for (let i = 0; i < moves.length; i++) {
    if (i === 0 && blackStarts) {
      chunks.push(`${baseMoveNum}...`);
    } else if (!blackStarts && i % 2 === 0) {
      chunks.push(`${baseMoveNum + Math.floor(i / 2)}.`);
    } else if (blackStarts && i % 2 === 1) {
      chunks.push(`${baseMoveNum + Math.floor((i + 1) / 2)}.`);
    }
    chunks.push(moves[i]);
  }
  if (evalComment) {
    chunks.push(`{${evalComment}}`);
  }
  chunks.push("*");
  lines.push(chunks.join(" "));
  return lines.join("\n");
}
