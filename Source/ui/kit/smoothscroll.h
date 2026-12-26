#ifndef BFC_SMOOTHSCROLL_H
#define BFC_SMOOTHSCROLL_H

class QAbstractScrollArea;
class QScrollBar;

namespace smoothscroll {

void install(QAbstractScrollArea* area);
void animateTo(QScrollBar* bar, int targetValue);
void stop(QScrollBar* bar);
void linkPair(QScrollBar* a, QScrollBar* b);
bool isAnimating(QScrollBar* bar);

} // namespace smoothscroll

#endif // BFC_SMOOTHSCROLL_H
