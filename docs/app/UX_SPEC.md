# UI/UX Specification — The Magician Chess (Android APK)

> **Status:** Android APK Only (`v1.0` mobile scaffold; desktop targets dropped)  
> **Companion Engine:** The Magician `v1.5.0` (offline-first, local UCI)  
> **Originality:** Clean, original design system. Zero branding, assets, or code copied from third-party chess apps.

## 1. Mobile Layout & Orientation
| Layout | Trigger | Pattern |
| :--- | :--- | :--- |
| **Portrait (Primary)** | Default phone view | Single-column stacked: compact header + Eval bar/Board (`100vw - 16px`) + PV strip + sticky transport/tab bar (`Analysis \| Moves \| Engine \| Editor`) |
| **Landscape / Foldable** | `orientation: landscape` & `>= 720px` wide | Split 2-column: Eval bar + Board on left, tabbed Engine/Analysis/Editor panel on right |

### Android Mobile Rules
- Zero horizontal scroll on any phone width (`>= 320px`).
- All interactive controls, palette buttons, and tabs enforce **`>= 44×44px` hit targets**.
- Respect Android system bars & cutouts via **`env(safe-area-inset-*)`**.
- Handle **Android Back button** cleanly (dismiss promotion/PGN modal before exiting active mode).
- Promotion picker appears as an inline touch popover (`Q`, `R`, `B`, `N`).

## 2. Theme Tokens & Accessibility (WCAG AA)
- **Light:** `--bg-canvas: #F6F7F9`, `--bg-surface: #FFFFFF`, `--bg-elevated: #EDF0F5`, `--border-subtle: #D7DCE5`, `--text-primary: #141923`, `--text-muted: #525E70`, `--accent-primary: #3B4CCA`
- **Dark (Default):** `--bg-canvas: #0F1216`, `--bg-surface: #171B22`, `--bg-elevated: #202630`, `--border-subtle: #2C3442`, `--text-primary: #EDF1F7`, `--text-muted: #96A3B8`, `--accent-primary: #7E8EFF`
- **Board Themes:** Classic Slate (default `#E8ECF2` / `#5B6B82`), Warm Parchment (`#F0E6D2` / `#8B6F4E`), High-Contrast Mono (`#FFFFFF` / `#4A4F57`).
- **Colorblind-safe indicators:** Best/PV arrows in cyan-blue (`#0284C7`/`#38BDF8`), threats/check in amber-orange (`#D97706`/`#F59E0B`) with dashed border, errors in crimson with `!` icon + text.
- **Accessibility:** `:focus-visible` `2px` focus rings, `role="grid"` chessboard, `aria-live="polite"` move updates, `aria-live="assertive"` FEN validation errors, `prefers-reduced-motion` support.
