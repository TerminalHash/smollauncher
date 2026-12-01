#ifndef APPUTIL_H
#define APPUTIL_H

#include <QString>

namespace AppUtil {

// True for script files by extension or #! shebang.
bool isScriptFile(const QString &path);

} // namespace AppUtil

#endif // APPUTIL_H
