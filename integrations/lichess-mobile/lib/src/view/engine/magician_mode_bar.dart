import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:lichess_mobile/src/model/engine/magician_pv_harness.dart';
import 'package:lichess_mobile/src/model/engine/magician_selection_provider.dart';
import 'package:material_ui/material_ui.dart';

/// Compact, touch-first (`>= 48dp` interactive height) Material 3 control bar
/// for switching the Magician Mode PV re-ranking harness above candidate lines.
///
/// Re-ranking affects ONLY candidate move ordering and arrow badges; the
/// Evaluation Bar ALWAYS displays the raw Stockfish evaluation.
class MagicianModeBar extends ConsumerWidget {
  const MagicianModeBar({super.key});

  String _statusText(MagicianSelectionState state) {
    final prefix = state.isMagicianClassic ? 'Classic' : 'SF19';
    final mode = state.magicianMode;
    if (!mode.isActive) return 'Raw $prefix';
    return '$prefix · Pool ${mode.poolMultiPv} · ≤${mode.blunderFloorCp}cp';
  }

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final selection = ref.watch(magicianSelectionProvider);
    final activeMode = selection.magicianMode;
    final theme = Theme.of(context);
    final scheme = theme.colorScheme;

    return Semantics(
      container: true,
      label: 'Magician Mode controls',
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 4.0, vertical: 2.0),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Text(
                  'Magician Mode',
                  style: theme.textTheme.labelSmall?.copyWith(
                    fontWeight: FontWeight.w700,
                    color: scheme.onSurfaceVariant,
                  ),
                ),
                const SizedBox(width: 8),
                Flexible(
                  child: Container(
                    padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 2),
                    decoration: BoxDecoration(
                      color: activeMode.isActive
                          ? scheme.secondaryContainer
                          : scheme.surfaceContainerHighest,
                      borderRadius: BorderRadius.circular(12),
                    ),
                    child: Text(
                      _statusText(selection),
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: theme.textTheme.labelSmall?.copyWith(
                        fontSize: 10,
                        fontWeight: FontWeight.w600,
                        color: activeMode.isActive
                            ? scheme.onSecondaryContainer
                            : scheme.onSurfaceVariant,
                      ),
                    ),
                  ),
                ),
              ],
            ),
            SingleChildScrollView(
              scrollDirection: Axis.horizontal,
              child: Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  for (final mode in MagicianMode.values)
                    Padding(
                      padding: const EdgeInsets.only(right: 6.0),
                      child: _ModePill(
                        mode: mode,
                        selected: mode == activeMode,
                        onTap: () => ref
                            .read(magicianSelectionProvider.notifier)
                            .setMagicianMode(mode),
                      ),
                    ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _ModePill extends StatelessWidget {
  const _ModePill({
    required this.mode,
    required this.selected,
    required this.onTap,
  });

  final MagicianMode mode;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final scheme = Theme.of(context).colorScheme;
    final label = mode.label;
    final semanticLabel = mode.isActive
        ? 'Magician Mode $label, pool ${mode.poolMultiPv}, blunder floor ${mode.blunderFloorCp} centipawns'
        : 'Magician Mode Off, raw engine order';

    return Semantics(
      button: true,
      selected: selected,
      label: semanticLabel,
      excludeSemantics: true,
      child: ConstrainedBox(
        constraints: const BoxConstraints(minHeight: 48, minWidth: 48),
        child: Center(
          child: Material(
            color: selected ? scheme.primaryContainer : scheme.surfaceContainerLow,
            shape: StadiumBorder(
              side: BorderSide(
                color: selected ? scheme.primary : scheme.outlineVariant,
                width: selected ? 1.5 : 1.0,
              ),
            ),
            child: InkWell(
              customBorder: const StadiumBorder(),
              onTap: onTap,
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
                child: Text(
                  label,
                  style: TextStyle(
                    fontSize: 12,
                    fontWeight: selected ? FontWeight.w700 : FontWeight.w500,
                    color: selected ? scheme.onPrimaryContainer : scheme.onSurface,
                  ),
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
