#include "include/menucontroller.h"

#include "include/configpaths.h"
#include "include/persistencecontroller.h"
#include "ui_smollauncher_UI.h"

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>

namespace {

QString mwTr(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

} // namespace

MenuController::MenuController(Ui::MainWindow *ui, QWidget *window,
                               PersistenceController *persistence,
                               QObject *parent)
    : QObject(parent), m_ui(ui), m_window(window), m_persistence(persistence)
{
}

void MenuController::initialize()
{
    m_languageMenu = new QMenu(mwTr("Language"), m_window);
    m_ui->actionLanguage->setMenu(m_languageMenu);

    struct Lang { const char *label; const char *code; };
    const Lang langs[] = {
        { "English", "en" },
        { "Русский", "ru" }
    };
    auto *languageGroup = new QActionGroup(m_languageMenu);
    languageGroup->setExclusive(true);

    const QString current = launcherSettings().value(QStringLiteral("language"),
                                                     QStringLiteral("en")).toString();
    for (const auto &l : langs) {
        auto *a = m_languageMenu->addAction(QString::fromUtf8(l.label));
        a->setCheckable(true);
        a->setChecked(current == QLatin1String(l.code));
        a->setData(QString::fromLatin1(l.code));
        languageGroup->addAction(a);
    }
    connect(languageGroup, &QActionGroup::triggered, this,
            [this](QAction *a){ emit languageRequested(a->data().toString()); });

    m_importMenu = new QMenu(mwTr("Import games"), m_window);
    m_ui->actionImportApps->setMenu(m_importMenu);

    auto addImport = [this](const QString &text, auto signal){
        QAction *action = m_importMenu->addAction(text);
        connect(action, &QAction::triggered, this, signal);
    };
    addImport(mwTr("Steam…"), &MenuController::importSteam);
#ifndef Q_OS_WIN
    addImport(mwTr("Heroic — Epic Games…"), &MenuController::importHeroicEpic);
    addImport(mwTr("Heroic — GOG…"), &MenuController::importHeroicGog);
#endif
    addImport(mwTr("itch.io…"), &MenuController::importItch);
    addImport(mwTr("RetroArch…"), &MenuController::importRetroArch);
    addImport(mwTr("Prism Launcher…"), &MenuController::importPrism);

    m_recentMenu = new QMenu(m_window);
    m_ui->actionRecentLists->setMenu(m_recentMenu);
    connect(m_recentMenu, &QMenu::aboutToShow, this,
            &MenuController::rebuildRecentMenu);
}

void MenuController::retranslateMenus()
{
    if (m_languageMenu)
        m_languageMenu->setTitle(mwTr("Language"));
    if (!m_importMenu)
        return;

    m_importMenu->setTitle(mwTr("Import games"));

    const QStringList texts = {
        mwTr("Steam…"),
#ifndef Q_OS_WIN
        mwTr("Heroic — Epic Games…"),
        mwTr("Heroic — GOG…"),
#endif
        mwTr("itch.io…"),
        mwTr("RetroArch…"),
        mwTr("Prism Launcher…"),
    };
    const QList<QAction *> actions = m_importMenu->actions();
    for (int i = 0; i < actions.size() && i < texts.size(); ++i)
        actions[i]->setText(texts[i]);
}

void MenuController::rebuildRecentMenu()
{
    if (!m_recentMenu) return;
    m_recentMenu->clear();

    const QStringList list = m_persistence->recentPaths();
    if (list.isEmpty()) {
        QAction *empty = m_recentMenu->addAction(mwTr("(no recent lists)"));
        empty->setEnabled(false);
        return;
    }

    for (const QString &path : list) {
        const QFileInfo fi(path);
        QAction *a = m_recentMenu->addAction(fi.fileName());
        a->setToolTip(path);
        a->setEnabled(fi.exists());

        if (path == m_persistence->configPath()) {
            a->setCheckable(true);
            a->setChecked(true);
        }

        connect(a, &QAction::triggered, this, [this, path]{
            if (!QFileInfo::exists(path)) {
                QMessageBox::warning(m_window, mwTr("SmolLauncher"),
                                     mwTr("File not found:\n%1").arg(path));
                return;
            }
            if (!m_persistence->maybeSave()) return;
            m_persistence->load(path);
        });
    }

    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(mwTr("Clear recent lists"));
    connect(clear, &QAction::triggered, this, [this]{
        launcherSettings().remove(QStringLiteral("recentLists"));
    });
}
