#include "include/mainwindow.h"
#include "include/debug.h"
#include <QApplication>
#include <QIcon>

namespace {

// AppImages carry no platform-theme plugin, so Qt may not learn the desktop's
// icon theme and QIcon::fromTheme() falls back to hicolor, which lacks standard
// action icons such as go-down or folder. Pick an installed theme explicitly.
void selectIconTheme()
{
    if (QIcon::hasThemeIcon(QStringLiteral("go-down")))
        return;

    QStringList candidates;
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    if (desktop.contains(QLatin1String("kde"))
        || desktop.contains(QLatin1String("plasma")))
        candidates << QStringLiteral("breeze") << QStringLiteral("breeze-dark");

    candidates << QStringLiteral("Adwaita") << QStringLiteral("Yaru")
               << QStringLiteral("breeze") << QStringLiteral("Breeze")
               << QStringLiteral("Papirus") << QStringLiteral("Papirus-Dark")
               << QStringLiteral("gnome") << QStringLiteral("elementary");

    for (const QString &name : candidates) {
        QIcon::setThemeName(name);
        if (QIcon::hasThemeIcon(QStringLiteral("go-down")))
            return;
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setApplicationName("SmolLauncher");
    QApplication::setOrganizationName("org.th.SmolLauncher");
    QApplication::setApplicationVersion("1.2.3");

    selectIconTheme();

    Debug::log(QStringLiteral("startup: version=%1").arg(QApplication::applicationVersion()));

    MainWindow w;
    w.show();
    return a.exec();
}
