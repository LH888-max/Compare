#ifndef BFC_HEXVIEWINTERACTION_H
#define BFC_HEXVIEWINTERACTION_H

class HexViewWidget;
class QContextMenuEvent;
class QKeyEvent;

struct HexViewInteraction {
    static bool handleKeyPress(HexViewWidget* view, QKeyEvent* event);
    static void showContextMenu(HexViewWidget* view, QContextMenuEvent* event);
};

#endif // BFC_HEXVIEWINTERACTION_H
