#ifndef WINDOWSMENUSCANNER_H
#define WINDOWSMENUSCANNER_H

#include "desktopentry.h"

#include <QList>

// Enumerates the shortcuts under the per-user and all-users Windows Start Menu
// and resolves them to launchable applications. Windows-only; the source is
// compiled through a win32 scope in app.pri.
class WindowsMenuScanner
{
public:
    static QList<DesktopEntry> scan();
};

#endif // WINDOWSMENUSCANNER_H
