#include "include/windowsmenuscanner.h"
#include "include/configpaths.h"

#include <QDir>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QIcon>
#include <QPixmap>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <objidl.h>
#include <shlobj.h>

#include <algorithm>

namespace {

// Resolve one .lnk through the shell. Returns the target path, or an empty
// string when the shortcut cannot be read or has no file target (Store apps
// and other PIDL-only links fall into that category).
QString resolveShortcut(const QString &lnkPath, QString *arguments,
                        QString *workingDirectory, QString *description)
{
    IShellLinkW *link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW,
                                  reinterpret_cast<void **>(&link));
    if (FAILED(hr) || !link)
        return {};

    IPersistFile *file = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file));
    if (FAILED(hr) || !file) {
        link->Release();
        return {};
    }

    QString target;
    if (SUCCEEDED(file->Load(reinterpret_cast<LPCOLESTR>(lnkPath.utf16()),
                             STGM_READ))) {
        // These getters return S_FALSE when the shortcut has no value for the
        // field, and they leave the buffer untouched in that case. Clear it
        // before every call so a missing description cannot inherit the
        // previously read working directory (or uninitialized memory).
        wchar_t buffer[32768] = {};

        if (link->GetPath(buffer, 32768, nullptr, 0) == S_OK)
            target = QString::fromWCharArray(buffer);

        if (arguments) {
            buffer[0] = L'\0';
            if (link->GetArguments(buffer, 32768) == S_OK)
                *arguments = QString::fromWCharArray(buffer);
        }

        if (workingDirectory) {
            buffer[0] = L'\0';
            if (link->GetWorkingDirectory(buffer, 32768) == S_OK)
                *workingDirectory = QString::fromWCharArray(buffer);
        }

        if (description) {
            buffer[0] = L'\0';
            if (link->GetDescription(buffer, 32768) == S_OK)
                *description = QString::fromWCharArray(buffer);
        }
    }

    file->Release();
    link->Release();
    return target;
}

// The list stores icon file paths and reloads them with QIcon(path), so the
// executable icon has to be rendered to a PNG once at import time.
QString saveIcon(const QString &target, const QString &identity)
{
    QFileIconProvider provider;
    const QIcon icon = provider.icon(QFileInfo(target));
    if (icon.isNull())
        return {};

    QPixmap pixmap = icon.pixmap(QSize(256, 256));
    if (pixmap.isNull())
        pixmap = icon.pixmap(QSize(64, 64));
    if (pixmap.isNull())
        return {};

    const QString dir = launcherConfigDir() + QStringLiteral("/icons");
    if (!QDir().mkpath(dir))
        return {};

    const QByteArray hash = QCryptographicHash::hash(identity.toUtf8(),
                                                     QCryptographicHash::Sha1);
    const QString path = dir + QLatin1Char('/')
                       + QString::fromLatin1(hash.toHex()) + QStringLiteral(".png");
    if (!pixmap.save(path, "PNG"))
        return {};
    return path;
}

bool isLaunchableTarget(const QFileInfo &info)
{
    if (!info.isAbsolute() || !info.isFile())
        return false;

    const QString suffix = info.suffix().toLower();
    return suffix == QLatin1String("exe")
        || suffix == QLatin1String("bat")
        || suffix == QLatin1String("cmd")
        || suffix == QLatin1String("com");
}

// The launcher is a GUI process, so QProcess starts a console program without
// a console window. Read the PE optional header to detect console targets and
// route them through the terminal wrapper; script targets are handled by
// AppUtil::isScriptFile after import.
bool isConsoleExecutable(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QByteArray dos = file.read(0x40);
    if (dos.size() < 0x40 || dos.at(0) != 'M' || dos.at(1) != 'Z')
        return false;

    const auto *raw = reinterpret_cast<const unsigned char *>(dos.constData());
    const quint32 peOffset = quint32(raw[0x3C])
                           | (quint32(raw[0x3D]) << 8)
                           | (quint32(raw[0x3E]) << 16)
                           | (quint32(raw[0x3F]) << 24);

    if (!file.seek(peOffset))
        return false;
    const QByteArray signature = file.read(4);
    if (signature.size() != 4 || signature.at(0) != 'P'
        || signature.at(1) != 'E' || signature.at(2) != '\0'
        || signature.at(3) != '\0')
        return false;

    // The COFF header is 20 bytes. Subsystem is at offset 68 of the optional
    // header for both PE32 and PE32+.
    if (!file.seek(qint64(peOffset) + 4 + 20 + 68))
        return false;
    const QByteArray subsystem = file.read(2);
    if (subsystem.size() != 2)
        return false;
    return quint8(subsystem.at(0)) == 3; // IMAGE_SUBSYSTEM_WINDOWS_CUI
}

} // namespace

QList<DesktopEntry> WindowsMenuScanner::scan()
{
    QList<DesktopEntry> result;

    QStringList roots;
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        roots << QDir::cleanPath(QDir::fromNativeSeparators(
            appData + QStringLiteral("/Microsoft/Windows/Start Menu/Programs")));
    }

    const QString programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty()) {
        roots << QDir::cleanPath(QDir::fromNativeSeparators(
            programData + QStringLiteral("/Microsoft/Windows/Start Menu/Programs")));
    }

    for (const QString &dir : QStandardPaths::standardLocations(
             QStandardPaths::ApplicationsLocation)) {
        if (!dir.isEmpty())
            roots << QDir::cleanPath(QDir::fromNativeSeparators(dir));
    }
    roots.removeDuplicates();

    // A per-user shortcut wins over an all-users shortcut with the same
    // relative path, so walk the per-user root first.
    QSet<QString> seen;
    const HRESULT com = CoInitializeEx(nullptr,
                                       COINIT_APARTMENTTHREADED
                                           | COINIT_DISABLE_OLE1DDE);
    const bool uninitialize = SUCCEEDED(com);

    for (const QString &root : roots) {
        QDir rootDir(root);
        if (!rootDir.exists())
            continue;

        QDirIterator it(root, { QStringLiteral("*.lnk") }, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString lnk = it.next();
            const QString relative = rootDir.relativeFilePath(lnk).toLower();
            if (seen.contains(relative))
                continue;
            seen.insert(relative);

            QString arguments;
            QString workingDirectory;
            QString description;
            const QString target = resolveShortcut(lnk, &arguments,
                                                   &workingDirectory,
                                                   &description);
            if (target.isEmpty())
                continue;

            const QFileInfo targetInfo(target);
            if (!isLaunchableTarget(targetInfo))
                continue;

            const QFileInfo linkInfo(lnk);
            const QString name = linkInfo.completeBaseName();
            if (name.isEmpty())
                continue;
            if (name.startsWith(QStringLiteral("uninstall"), Qt::CaseInsensitive))
                continue;
            if (targetInfo.completeBaseName().startsWith(QStringLiteral("unins"),
                                                         Qt::CaseInsensitive))
                continue;

            DesktopEntry entry;
            entry.id = linkInfo.absoluteFilePath();
            entry.desktopFilePath = entry.id;
            entry.name = name;
            entry.comment = description;
            entry.program = targetInfo.absoluteFilePath();
            entry.arguments = QProcess::splitCommand(arguments);
            entry.path = workingDirectory;
            entry.terminal = isConsoleExecutable(entry.program);
            entry.icon = saveIcon(entry.program, entry.id);
            result.append(entry);
        }
    }

    if (uninitialize)
        CoUninitialize();

    std::sort(result.begin(), result.end(),
              [](const DesktopEntry &a, const DesktopEntry &b){
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return result;
}
