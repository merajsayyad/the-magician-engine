# UI/UX Specification — The Magician Chess

> **Status:** Stage 1 Spec (`v1.0` scaffold)  
> **Companion Engine:** The Magician `v1.5.0` (offline-first, local UCI)  
> **Originality:** Clean, original design system. Zero branding, assets, or code copied from third-party chess apps.

## 1. Responsive Layout Breakpoints
| Breakpoint | Width | Layout Pattern |
| :--- | :--- | :--- |
| **Desktop (Wide)** | `>= 1280px` | 3-column grid: `220px` nav \| `minmax(480px, 1fr)` eval bar + board \| `360px` engine/analysis/editor panel |
| **Desktop (Compact)** | `1024px–1279px` | Collapsible `56px` icon rail \| board \| `320px` panel |
| **Tablet Portrait** | `768px–1023px` | Stacked: header + board + bottom tabbed drawer (`Analysis \| Moves \| Engine \| Editor`) |
| **Mobile** | `< 768px` | Single-column stacked, zero horizontal overflow, **`>= 44×44px` hit targets**, safe-area insets |

## 2. Theme Tokens & Accessibility (WCAG AA)
- **Light:** `--bg-canvas: #F6F7F9`, `--bg-surface: #FFFFFF`, `--bg-elevated: #EDF0F5`, `--border-subtle: #D7DCE5`, `--text-primary: #141923`, `--text-muted: #525E70`, `--accent-primary: #3B4CCA`
- **Dark:** `--bg-canvas: #0F1216`, `--bg-surface: #171B22`, `--bg-elevated: #202630`, `--border-subtle: #2C3442`, `--text-primary: #EDF1F7`, `--text-muted: #96A3B8`, `--accent-primary: #7E8EFF`
- **Board Themes:** Classic Slate (default `#E8ECF2` / `#5B6B82`), Warm Parchment (`#F0E6D2` / `#8B6F4E`), High-Contrast Mono (`#FFFFFF` / `#4A4F57`).
- **Colorblind-safe indicators:** Best/PV arrows in cyan-blue (`#0284C7`/`#38BDF8`), threats/check in amber-orange (`#D97706`/`#F59E0B`) with dashed border, errors in crimson with `!` icon + text.
- **Keyboard & Screen Reader:** `:focus-visible` `2px` focus rings, `role="grid"` chessboard, `aria-live="polite"` move updates, `aria-live="assertive"` FEN validation errors, `prefers-reduced-motion` support.
- **Shortcuts:** `←`/`→`/`Home`/`End` (move nav), `F` (flip), `Space` (start/stop engine), `Ctrl/Cmd+I` / `Ctrl/Cmd+E` (PGN import/export).
