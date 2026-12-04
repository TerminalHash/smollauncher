#include "include/persistencecontroller.h"

#include "include/appitem.h"
#include "include/configfile.h"
#include "include/configpaths.h"
#include "include/debug.h"
#include "include/launchermodel.h"
#include "include/listcontroller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QIcon>
#include <QLineEdit>
#include <QMessageBox>
#include <QSettings>
#include <QStandardItemModel>

namespace {

QString mwTr(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

} // namespace

PersistenceController::PersistenceController(ListController *list,
                                             QWidget *parentWidget,
                                             QObject *parent)
    : QObject(parent), m_list(list), m_parentWidget(parentWidget)
{
}

QString PersistenceController::configPath() const
{
    return m_configPath;
}

bool PersistenceController::isDirty() const
{
    return m_dirty;
}

void PersistenceController::setDirty(bool dirty)
{
    if (m_dirty != dirty)
        Debug::detail(QStringLiteral("dirty: %1 -> %2").arg(m_dirty).arg(dirty));
    m_dirty = dirty;
    emit dirtyChanged(dirty);
}

QStringList PersistenceController::recentPaths() const
{
    QSettings settings = launcherSettings();
    QStringList list = settings.value(QStringLiteral("recentLists")).toStringList();

    // Drop entries whose files are gone; the menu must not accumulate stale
    // paths forever.
    QStringList existing;
    for (const QString &path : list) {
        if (QFileInfo(path).isFile())
            existing << path;
    }
    if (existing != list) {
        settings.setValue(QStringLiteral("recentLists"), existing);
        list = existing;
    }
    return list;
}

void PersistenceController::open()
{
    const QString listsDir = launcherConfigDir() + QStringLiteral("/Lists");
    QDir().mkpath(listsDir);

    const QString path = QFileDialog::getOpenFileName(
        m_parentWidget, mwTr("Open launcher config"), listsDir,
        mwTr("TOML config (*.toml);;All files (*)"));
    if (path.isEmpty()) return;
    if (!maybeSave()) return;
    load(path);
}

void PersistenceController::load(const QString &path)
{
    if (path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
        emit statusMessage(mwTr("This is a JSON config. SmolLauncher reads TOML only; "
                                "convert it to .toml before opening."));
        return;
    }

    m_loadingConfig = true;

    ConfigFile::ReadResult parsed = ConfigFile::read(path);
    Debug::log(QStringLiteral("loadConfigFile: \"%1\" error=%2")
                   .arg(path).arg(static_cast<int>(parsed.error)));

    bool recovered = false;
    if (parsed.error != ConfigFile::ReadError::None) {
        QString reason;
        switch (parsed.error) {
        case ConfigFile::ReadError::ParseError:
            reason = mwTr("Invalid TOML (%1:%2): %3")
                         .arg(parsed.errorPath)
                         .arg(static_cast<qulonglong>(parsed.errorLine))
                         .arg(parsed.errorDescription);
            break;
        case ConfigFile::ReadError::MissingCategories:
            reason = mwTr("Config has no [[categories]]: %1").arg(path);
            break;
        case ConfigFile::ReadError::UnsupportedTopLevelKey:
            reason = mwTr("Unsupported key in config; not loaded: %1").arg(path);
            break;
        case ConfigFile::ReadError::UnsupportedStructure:
            reason = mwTr("Unsupported config structure; not loaded: %1").arg(path);
            break;
        case ConfigFile::ReadError::None:
            break;
        }

        const QString backup = ConfigFile::backupPath(path);
        if (QFileInfo::exists(backup)) {
            const auto answer = QMessageBox::question(
                m_parentWidget, mwTr("Config error"),
                mwTr("Could not load the list:\n\n%1\n\n"
                     "A backup exists:\n%2\n\nLoad the backup instead?")
                    .arg(reason, backup),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer == QMessageBox::Yes) {
                const ConfigFile::ReadResult fromBackup = ConfigFile::read(backup);
                if (fromBackup.error == ConfigFile::ReadError::None) {
                    parsed = fromBackup;
                    recovered = true;
                }
            }
        }

        if (!recovered) {
            emit statusMessage(reason);
            m_loadingConfig = false;
            return;
        }
    }

    QList<QStandardItem *> staged;
    QList<bool> collapsedFlags;

    const QVariantList savedExpanded =
        launcherSettings().value(
            QStringLiteral("categoryExpanded/") + path).toList();

    int categoryIndex = 0;
    for (const ConfigFile::Category &category : parsed.categories) {
        auto *catItem = m_list->createCategoryItem(category.name,
                                                   category.iconPath);
        for (const ConfigFile::App &entry : category.items) {
            if (entry.separator) {
                catItem->appendRow(m_list->createSeparatorItem());
                continue;
            }

            auto *app = m_list->createAppItem(entry.name);
            app->binaryPath = entry.binary;
            app->arguments = entry.arguments;
            app->workDir = entry.workDir;
            app->iconPath = entry.iconPath;
            app->desktopFileId = entry.desktopFileId;
            app->launchInTerminal = entry.launchInTerminal;
            app->launchWithDebugger = entry.launchWithDebugger;
            app->singleInstance = entry.singleInstance;
            app->isScript = entry.isScript;
            app->env = entry.env;

            if (!app->iconPath.isEmpty())
                app->setIcon(QIcon(app->iconPath));

            catItem->appendRow(app);
            m_list->updateBinaryIndicator(app);
        }

        bool expanded = !category.collapsed;
        if (categoryIndex < savedExpanded.size())
            expanded = savedExpanded.at(categoryIndex).toBool();
        ++categoryIndex;

        catItem->setData(expanded, ExpandedRole);
        staged.append(catItem);
        collapsedFlags.append(!expanded);
    }

    if (staged.isEmpty()) {
        auto *general = m_list->createCategoryItem(mwTr("General"));
        general->setData(true, ExpandedRole);
        staged.append(general);
        collapsedFlags.append(false);
    }

    m_list->clearUndoHistory();
    emit filterClearRequested();
    emit clearEditorRequested();
    emit selectionResetRequested();

    auto *model = m_list->model();
    model->clear();
    for (int i = 0; i < staged.size(); ++i) {
        auto *cat = staged.at(i);
        model->appendRow(cat);
        const QModelIndex proxyIdx = m_list->toProxy(cat->index());
        if (proxyIdx.isValid()) {
            emit expansionRequested(cat, !collapsedFlags.at(i));
        }
    }

    m_loadingConfig = false;

    m_configPath = path;
    setDirty(recovered);
    launcherSettings().setValue(QStringLiteral("lastConfigPath"), path);
    addToRecentLists(path);

    int broken = 0;
    for (int i = 0; i < model->rowCount(); ++i) {
        auto *cat = model->item(i);
        for (int j = 0; j < cat->rowCount(); ++j) {
            auto *app = dynamic_cast<AppItem *>(cat->child(j));
            if (app && !app->binaryPath.isEmpty()
                && !m_list->isBinaryValid(app->binaryPath))
                ++broken;
        }
    }

    QString msg = mwTr("Config loaded: %1").arg(path);
    if (recovered)
        msg += QLatin1Char(' ') + mwTr("(recovered from backup; save to keep it)");
    if (broken > 0)
        msg += QLatin1Char(' ') + QCoreApplication::translate(
            "MainWindow", "(%n broken)", nullptr, broken);
    emit statusMessage(msg);

    Debug::log(QStringLiteral("loadConfigFile done: categories=%1 broken=%2 recovered=%3")
                   .arg(parsed.categories.size()).arg(broken).arg(recovered));
}

bool PersistenceController::writeConfigTo(const QString &path)
{
    QString error;
    if (!ConfigFile::write(*m_list->model(), path, &error)) {
        QMessageBox::warning(m_parentWidget, mwTr("SmolLauncher"), error);
        return false;
    }
    return true;
}

bool PersistenceController::saveCurrent()
{
    Debug::log(QStringLiteral("saveCurrentConfig: path=\"%1\"").arg(m_configPath));
    emit flushEditorRequested(QStringLiteral("save-config"));

    QString path = m_configPath;
    if (path.isEmpty())
        path = launcherConfigFile();
    QDir().mkpath(QFileInfo(path).absolutePath());

    if (!writeConfigTo(path))
        return false;

    m_configPath = path;
    setDirty(false);
    launcherSettings().setValue(QStringLiteral("lastConfigPath"), path);
    addToRecentLists(path);
    Debug::log(QStringLiteral("saveCurrentConfig done: \"%1\"").arg(path));
    return true;
}

bool PersistenceController::maybeSave()
{
    if (!m_dirty)
        return true;

    const auto ans = QMessageBox::warning(
        m_parentWidget, mwTr("Unsaved changes"),
        mwTr("The current list has unsaved changes.\n"
             "Do you want to save them?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (ans == QMessageBox::Cancel)
        return false;
    if (ans == QMessageBox::Discard)
        return true;
    return saveCurrent();
}

void PersistenceController::save()
{
    if (!saveCurrent())
        return;
    emit statusMessage(mwTr("Saved: %1").arg(m_configPath));
}

void PersistenceController::saveAs()
{
    const QString suggested = m_configPath.isEmpty()
        ? launcherConfigFile()
        : m_configPath;

    QString path = QFileDialog::getSaveFileName(
        m_parentWidget, mwTr("Save list as"), suggested,
        mwTr("TOML config (*.toml);;All files (*)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".toml"), Qt::CaseInsensitive))
        path += QStringLiteral(".toml");

    emit flushEditorRequested(QStringLiteral("save-config-as"));
    if (!writeConfigTo(path)) return;

    m_configPath = path;
    setDirty(false);
    launcherSettings().setValue(QStringLiteral("lastConfigPath"), path);
    addToRecentLists(path);
    Debug::log(QStringLiteral("saved list as: \"%1\"").arg(path));
    emit statusMessage(mwTr("Saved as: %1").arg(path));
}

void PersistenceController::newList()
{
    if (!maybeSave())
        return;

    bool ok = false;
    QString name = QInputDialog::getText(
        m_parentWidget, mwTr("New list"), mwTr("List name:"),
        QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok) return;

    QString safeName;
    for (QChar c : name) {
        safeName += (c == QLatin1Char('/') || c == QLatin1Char('\\')
                     || !c.isPrint()) ? QLatin1Char('-') : c;
    }
    safeName = safeName.trimmed();
    if (safeName.isEmpty())
        safeName = mwTr("new list");

    const QString listsDir = launcherConfigDir() + QStringLiteral("/Lists");
    QDir().mkpath(listsDir);
    const QString path = listsDir + QLatin1Char('/') + safeName
                         + QStringLiteral(".toml");

    if (QFileInfo::exists(path)) {
        const auto answer = QMessageBox::question(
            m_parentWidget, mwTr("New list"),
            mwTr("A list named \"%1\" already exists.\n"
                 "Overwrite it?").arg(safeName));
        if (answer != QMessageBox::Yes) return;
    }

    emit clearEditorRequested();
    emit filterClearRequested();
    emit selectionResetRequested();
    m_list->clearUndoHistory();

    auto *model = m_list->model();
    model->clear();
    m_configPath = path;
    auto *general = m_list->createCategoryItem(mwTr("General"));
    model->appendRow(general);
    emit expansionRequested(general, true);

    if (!writeConfigTo(path)) {
        m_configPath.clear();
        setDirty(true);
        return;
    }

    launcherSettings().setValue(QStringLiteral("lastConfigPath"), path);
    addToRecentLists(path);
    setDirty(false);
    Debug::log(QStringLiteral("new list: \"%1\"").arg(path));
    emit statusMessage(mwTr("New list: %1").arg(safeName));
}

void PersistenceController::addToRecentLists(const QString &path)
{
    if (path.isEmpty()) return;

    QSettings settings = launcherSettings();
    QStringList list = settings.value(QStringLiteral("recentLists")).toStringList();
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 10)
        list.removeLast();
    settings.setValue(QStringLiteral("recentLists"), list);
}

void PersistenceController::saveCategoryExpansionState()
{
    if (m_loadingConfig || m_configPath.isEmpty())
        return;

    QVariantList states;
    auto *model = m_list->model();
    for (int i = 0; i < model->rowCount(); ++i) {
        auto *cat = model->item(i);
        if (!cat || cat->data(TypeRole).toInt() != TypeCategory)
            continue;
        const QVariant expanded = cat->data(ExpandedRole);
        states << (expanded.isValid() ? expanded.toBool() : true);
    }
    launcherSettings().setValue(
        QStringLiteral("categoryExpanded/") + m_configPath, states);
}
