#include "include/apputil.h"

#include <QFile>
#include <QFileInfo>

namespace AppUtil {

bool isScriptFile(const QString &path)
{
    if (path.isEmpty())
        return false;

    static const QStringList exts = {
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("py"), QStringLiteral("pl"), QStringLiteral("rb"),
        QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("ps1")
    };
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (exts.contains(suffix))
        return true;

    QFile f(path);
    if (f.open(QIODevice::ReadOnly))
        return f.read(2) == "#!";

    return false;
}

} // namespace AppUtil
