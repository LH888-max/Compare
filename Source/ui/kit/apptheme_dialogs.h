#ifndef APPTHEME_DIALOGS_H
#define APPTHEME_DIALOGS_H

#include "apptheme_tokens.h"

#include <QPalette>
#include <QString>

class QApplication;
class QWidget;

namespace apptheme {

QPalette buildPalette(bool dark);
QString buildStyleSheet(bool dark);

// Unified Qt 6.8 platform entry shared by production main() and BfcUiTestApp.
void applyApplicationStyle(QApplication& app);
void applyThemeToApplication(QApplication& app, bool dark);
void syncColorScheme(Mode mode);
void installDialogFrameHook(QApplication& app);
void refreshTopLevelFrames(bool dark);

void applyWindowFrame(QWidget* window, bool dark);
void applyMainChrome(QWidget* window, bool dark);

} // namespace apptheme

#endif // APPTHEME_DIALOGS_H
