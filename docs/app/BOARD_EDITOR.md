# Board Editor Specification — The Magician Chess (Android APK)

## 1. Touch-First Controls & Palette
- **Piece Palette:** 6 White (`K Q R B N P`), 6 Black (`k q r b n p`), **Erase** tool, and **Move/Hand** tool (all `>= 44×44px` touch targets).
- **Interaction:** Tap-to-place (primary mobile flow), touch drag-and-drop onto board, drag off-board to delete. Tapping a square with the same selected piece clears it.
- **Position Metadata:**
  - Side to move: `White (w)` / `Black (b)` segmented toggle.
  - Castling rights: `K`, `Q`, `k`, `q` checkboxes (auto-disabled if corresponding king/rook is not on home square).
  - En passant target: compact input (`-`, `a3..h3` for Black move, `a6..h6` for White move).
  - Halfmove clock & fullmove number inputs.
- **Utilities:** `Clear Board` (with 1-step Undo toast), `Start Position`, `Flip Board`.

## 2. Live FEN Validation (Matching Engine `set_fen` Rules)
Bidirectional sync between board and monospace FEN field (`role="alert"` inline errors):
1. Exactly 6 whitespace-separated fields and 8 slash-separated ranks of width 8.
2. Exactly 1 White king (`K`) and 1 Black king (`k`); kings must not be adjacent.
3. No pawns on rank 1 or rank 8.
4. Non-moving side's king must not already be in check.
5. Castling rights require matching king/rook on home squares (`E1/H1/A1`, `E8/H8/A8`).
6. En passant square must be empty, on the legal rank, with an opponent pawn adjacent and empty origin square.

## 3. Handoff CTAs
- **`Analyze Position`** (primary): disabled while FEN is invalid; loads FEN into Analysis mode and triggers engine evaluation.
- **`Play From Here`** (secondary): disabled while FEN is invalid; starts local offline play against **The Magician `v1.5.0`** or pass-and-play.
