#include <QtTest>

#include "include/mainwindow.h"
#include "include/appitem.h"
#include "include/launcherfilterproxy.h"
#include "include/launchermodel.h"
#include "include/terminalsettings.h"
#include "include/terminalsettingsdialog.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeView>

namespace {

const char kConfig[] = R"(# test list
[[categories]]
name = 'Test'

[[categories.items]]
name = 'Game A'
binary = '/opt/gameA/bin'
workDir = '/opt/gameA'

[categories.items.env]
A = '1'
B = '2'

[[categories.items]]
name = 'Game B'
binary = '/opt/gameB/bin'
workDir = '/opt/gameB'
)";

} // namespace

class EditorTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();

    void languageChangeKeepsEditorPaths();
    void removingEnvVarUpdatesEntry();
    void removingAppCanBeUndone();
    void removalSelectsNextApp();
    void russianMenusAreRetranslated();
    void runtimeLanguageSwitchUpdatesMenus();
    void sortAllCategoriesCanBeUndone();
    void filterKeepsCollapseState();
    void savedIconSizeIsAppliedWithoutRowGaps();
    void expansionDoesNotMarkDirty();
    void contextMenuIsWired();
    void freeWindowSizeIsRemembered();
    void terminalPrefixesAreCorrect();
    void terminalSettingsRoundTrip();
    void terminalDialogReflectsSettings();

private:
    AppItem *selectFirstApp(MainWindow &window);

    QTemporaryDir m_dir;
};

void EditorTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    // Keep logs, settings and test lists away from the real user config.
    qputenv("SL_CONFIG_DIR", m_dir.path().toLocal8Bit());
}

void EditorTest::init()
{
    const QString listPath = m_dir.path() + QStringLiteral("/list.toml");
    QFile list(listPath);
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write(kConfig);
    list.close();

    QSettings settings(m_dir.path() + QStringLiteral("/SmolLauncher.conf"),
                       QSettings::IniFormat);
    settings.clear();
    settings.setValue(QStringLiteral("lastConfigPath"), listPath);
    settings.setValue(QStringLiteral("language"), QStringLiteral("en"));
    settings.setValue(QStringLiteral("fixedWindowSize"), true);
    settings.sync();
}

AppItem *EditorTest::selectFirstApp(MainWindow &window)
{
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    if (!tree)
        return nullptr;

    tree->expandAll();
    QAbstractItemModel *viewModel = tree->model();
    auto *proxy = qobject_cast<LauncherFilterProxy *>(viewModel);
    auto *source = proxy ? qobject_cast<QStandardItemModel *>(proxy->sourceModel())
                         : nullptr;
    if (!proxy || !source)
        return nullptr;

    const QModelIndex category = proxy->index(0, 0);
    const QModelIndex appIndex = proxy->index(0, 0, category);
    if (!category.isValid() || !appIndex.isValid())
        return nullptr;

    tree->setCurrentIndex(appIndex);
    return dynamic_cast<AppItem *>(
        source->itemFromIndex(proxy->mapToSource(appIndex)));
}

void EditorTest::languageChangeKeepsEditorPaths()
{
    MainWindow window;
    AppItem *app = selectFirstApp(window);
    QVERIFY(app);

    auto *binary = window.findChild<QLineEdit *>(QStringLiteral("BinField"));
    auto *workDir = window.findChild<QLineEdit *>(QStringLiteral("WorkDirField"));
    QVERIFY(binary);
    QVERIFY(workDir);
    QCOMPARE(binary->text(), QStringLiteral("/opt/gameA/bin"));
    QCOMPARE(workDir->text(), QStringLiteral("/opt/gameA"));

    binary->setText(QStringLiteral("/opt/gameA/bin2"));
    QCOMPARE(app->binaryPath, QStringLiteral("/opt/gameA/bin2"));

    QEvent event(QEvent::LanguageChange);
    QApplication::sendEvent(&window, &event);

    QCOMPARE(binary->text(), QStringLiteral("/opt/gameA/bin2"));
    QCOMPARE(workDir->text(), QStringLiteral("/opt/gameA"));
    QCOMPARE(app->binaryPath, QStringLiteral("/opt/gameA/bin2"));
    QCOMPARE(app->workDir, QStringLiteral("/opt/gameA"));
}

void EditorTest::removingEnvVarUpdatesEntry()
{
    MainWindow window;
    AppItem *app = selectFirstApp(window);
    QVERIFY(app);

    auto *env = window.findChild<QTableWidget *>(QStringLiteral("envVars"));
    auto *remove = window.findChild<QPushButton *>(QStringLiteral("RemoveEnvBtn"));
    QVERIFY(env);
    QVERIFY(remove);
    QCOMPARE(env->rowCount(), 2);
    QVERIFY(app->env.contains(QStringLiteral("A")));
    QVERIFY(app->env.contains(QStringLiteral("B")));

    env->setCurrentCell(0, 0);
    remove->click();

    QCOMPARE(env->rowCount(), 1);
    QVERIFY(!app->env.contains(QStringLiteral("A")));
    QVERIFY(app->env.contains(QStringLiteral("B")));
}

void EditorTest::removingAppCanBeUndone()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    AppItem *app = selectFirstApp(window);
    QVERIFY(app);

    QStandardItem *category = app->parent();
    QVERIFY(category);
    const int before = category->rowCount();

    QVERIFY(QMetaObject::invokeMethod(&window, "onRemoveFromList",
                                      Qt::DirectConnection));
    QCOMPARE(category->rowCount(), before - 1);
    QVERIFY(!app->parent());

    QVERIFY(QMetaObject::invokeMethod(&window, "undoLastAction",
                                      Qt::DirectConnection));
    QCOMPARE(category->rowCount(), before);
    QCOMPARE(app->parent(), category);

    // Same via the tree shortcut, which is how users reach it. Activate the
    // shortcut object directly: synthetic key events need an active window,
    // and the offscreen platform on Windows does not provide one.
    const int beforeShortcut = category->rowCount();
    QVERIFY(QMetaObject::invokeMethod(&window, "onRemoveFromList",
                                      Qt::DirectConnection));
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    QVERIFY(tree);
    QShortcut *undoShortcut = nullptr;
    for (QShortcut *shortcut : tree->findChildren<QShortcut *>()) {
        if (shortcut->key() == QKeySequence(QKeySequence::Undo)) {
            undoShortcut = shortcut;
            break;
        }
    }
    QVERIFY(undoShortcut);
    QVERIFY(undoShortcut->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(undoShortcut, "activated"));
    QCoreApplication::processEvents();
    QCOMPARE(category->rowCount(), beforeShortcut);
}

void EditorTest::removalSelectsNextApp()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    QVERIFY(selectFirstApp(window));

    QVERIFY(QMetaObject::invokeMethod(&window, "onRemoveFromList",
                                      Qt::DirectConnection));
    QCoreApplication::processEvents();

    auto *name = window.findChild<QLineEdit *>(QStringLiteral("AppNameField"));
    QVERIFY(name);
    QCOMPARE(name->text(), QStringLiteral("Game B"));
}

void EditorTest::russianMenusAreRetranslated()
{
    QSettings settings(m_dir.path() + QStringLiteral("/SmolLauncher.conf"),
                       QSettings::IniFormat);
    settings.setValue(QStringLiteral("language"), QStringLiteral("ru"));
    settings.sync();

    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    auto *imports = window.findChild<QAction *>(QStringLiteral("actionImportApps"));
    auto *language = window.findChild<QAction *>(QStringLiteral("actionLanguage"));
    QVERIFY(imports);
    QVERIFY(language);
    QVERIFY(imports->menu());
    QVERIFY(language->menu());

    QCOMPARE(imports->menu()->title(), QString::fromUtf8("Импортировать игры"));
    QCOMPARE(language->menu()->title(), QString::fromUtf8("Язык"));
    QVERIFY(!imports->menu()->actions().isEmpty());
    QCOMPARE(imports->menu()->actions().first()->text(),
             QString::fromUtf8("Steam..."));
}

void EditorTest::runtimeLanguageSwitchUpdatesMenus()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto *language = window.findChild<QAction *>(QStringLiteral("actionLanguage"));
    auto *imports = window.findChild<QAction *>(QStringLiteral("actionImportApps"));
    QVERIFY(language);
    QVERIFY(language->menu());
    QVERIFY(imports);
    QVERIFY(imports->menu());

    QAction *russian = nullptr;
    for (QAction *action : language->menu()->actions()) {
        if (action->data().toString() == QLatin1String("ru")) {
            russian = action;
            break;
        }
    }
    QVERIFY(russian);
    russian->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(imports->menu()->title(), QString::fromUtf8("Импортировать игры"));
    QCOMPARE(language->menu()->title(), QString::fromUtf8("Язык"));
}

void EditorTest::sortAllCategoriesCanBeUndone()
{
    const QString path = m_dir.path() + QStringLiteral("/sort.toml");
    QFile list(path);
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write(R"([[categories]]
name = 'Cat A'

[[categories.items]]
name = 'Zeta'
binary = '/bin/true'

[[categories.items]]
name = 'Alpha'
binary = '/bin/true'

[[categories]]
name = 'Cat B'

[[categories.items]]
name = 'Gamma'
binary = '/bin/true'

[[categories.items]]
name = 'Beta'
binary = '/bin/true'
)");
    list.close();

    QSettings settings(m_dir.path() + QStringLiteral("/SmolLauncher.conf"),
                       QSettings::IniFormat);
    settings.setValue(QStringLiteral("lastConfigPath"), path);
    settings.sync();

    MainWindow window;
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    QVERIFY(tree);
    auto *proxy = qobject_cast<LauncherFilterProxy *>(tree->model());
    QVERIFY(proxy);
    auto *source = qobject_cast<QStandardItemModel *>(proxy->sourceModel());
    QVERIFY(source);
    QCOMPARE(source->rowCount(), 2);

    auto *action = window.findChild<QAction *>(
        QStringLiteral("actionSortAllCategories"));
    QVERIFY(action);
    action->trigger();

    QCOMPARE(source->item(0)->child(0)->text(), QStringLiteral("Alpha"));
    QCOMPARE(source->item(0)->child(1)->text(), QStringLiteral("Zeta"));
    QCOMPARE(source->item(1)->child(0)->text(), QStringLiteral("Beta"));
    QCOMPARE(source->item(1)->child(1)->text(), QStringLiteral("Gamma"));

    QVERIFY(QMetaObject::invokeMethod(&window, "undoLastAction",
                                      Qt::DirectConnection));
    QCOMPARE(source->item(0)->child(0)->text(), QStringLiteral("Zeta"));
    QCOMPARE(source->item(0)->child(1)->text(), QStringLiteral("Alpha"));
    QCOMPARE(source->item(1)->child(0)->text(), QStringLiteral("Gamma"));
    QCOMPARE(source->item(1)->child(1)->text(), QStringLiteral("Beta"));
}

void EditorTest::filterKeepsCollapseState()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    auto *filter = window.findChild<QLineEdit *>(QStringLiteral("searchField"));
    QVERIFY(tree);
    QVERIFY(filter);

    const QModelIndex category = tree->model()->index(0, 0);
    QVERIFY(category.isValid());
    tree->collapse(category);
    QCoreApplication::processEvents();
    QVERIFY(!tree->isExpanded(category));

    filter->setText(QStringLiteral("Game"));
    QCoreApplication::processEvents();
    QVERIFY(tree->isExpanded(category));

    filter->clear();
    QCoreApplication::processEvents();
    QVERIFY(!tree->isExpanded(category));
}

void EditorTest::savedIconSizeIsAppliedWithoutRowGaps()
{
    QSettings settings(m_dir.path() + QStringLiteral("/SmolLauncher.conf"),
                       QSettings::IniFormat);
    settings.setValue(QStringLiteral("iconSize"), 32);
    settings.sync();

    MainWindow window;
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    QVERIFY(tree);
    QCOMPARE(tree->iconSize(), QSize(32, 32));
    QVERIFY(tree->styleSheet().isEmpty());

    auto *large = window.findChild<QAction *>(QStringLiteral("actionIconS48"));
    QVERIFY(large);
    large->trigger();
    QCOMPARE(tree->iconSize(), QSize(48, 48));
    QVERIFY(tree->styleSheet().isEmpty());
}

void EditorTest::expansionDoesNotMarkDirty()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    QVERIFY(tree);
    QVERIFY(!window.isDirty());

    const QModelIndex category = tree->model()->index(0, 0);
    QVERIFY(category.isValid());

    tree->collapse(category);
    QCoreApplication::processEvents();
    QVERIFY(!window.isDirty());

    tree->expand(category);
    QCoreApplication::processEvents();
    QVERIFY(!window.isDirty());
}

void EditorTest::contextMenuIsWired()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto *tree = window.findChild<QTreeView *>(QStringLiteral("AppList"));
    QVERIFY(tree);
    QCOMPARE(tree->contextMenuPolicy(), Qt::CustomContextMenu);
    QVERIFY(selectFirstApp(window));

    // Close the popup as soon as it appears so exec() returns.
    bool sawLaunchAction = false;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&]{
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!popup)
            return;
        for (QAction *act : popup->actions()) {
            if (act->text() == QLatin1String("Launch"))
                sawLaunchAction = true;
        }
        popup->close();
        poll.stop();
    });
    QTimer::singleShot(2000, &poll, &QTimer::stop);
    poll.start();

    const QRect rect = tree->visualRect(tree->currentIndex());
    QVERIFY(rect.isValid());
    QMetaObject::invokeMethod(tree, "customContextMenuRequested",
                              Q_ARG(QPoint, rect.center()));
    poll.stop();

    QVERIFY(sawLaunchAction);
}

void EditorTest::freeWindowSizeIsRemembered()
{
    QSettings settings(m_dir.path() + QStringLiteral("/SmolLauncher.conf"),
                       QSettings::IniFormat);
    settings.setValue(QStringLiteral("fixedWindowSize"), false);
    settings.setValue(QStringLiteral("freeWindowWidth"), 1000);
    settings.setValue(QStringLiteral("freeWindowHeight"), 700);
    settings.sync();

    MainWindow window;
    QCOMPARE(window.size(), QSize(1000, 700));

    auto *fixed = window.findChild<QAction *>(
        QStringLiteral("actionFixedWindowSize"));
    QVERIFY(fixed);

    fixed->setChecked(true);
    QCOMPARE(window.size(), QSize(900, 600));

    fixed->setChecked(false);
    QCOMPARE(window.size(), QSize(1000, 700));
}

void EditorTest::terminalPrefixesAreCorrect()
{
    QCOMPARE(TerminalSettings::commandPrefix(QStringLiteral("gnome-terminal")),
             QStringList({ QStringLiteral("--") }));
    QCOMPARE(TerminalSettings::commandPrefix(QStringLiteral("xfce4-terminal")),
             QStringList({ QStringLiteral("-x") }));
    QCOMPARE(TerminalSettings::commandPrefix(QStringLiteral("konsole")),
             QStringList({ QStringLiteral("-e") }));
    QCOMPARE(TerminalSettings::commandPrefix(QStringLiteral("xterm")),
             QStringList({ QStringLiteral("-e") }));
}

void EditorTest::terminalSettingsRoundTrip()
{
    TerminalSettings::Config config;
    config.program    = QStringLiteral("konsole");
    config.custom     = true;
    config.customBin  = QStringLiteral("/opt/term");
    config.customArgs = QStringLiteral("-e --hold");
    TerminalSettings::save(config);

    const TerminalSettings::Config loaded = TerminalSettings::load();
    QCOMPARE(loaded.program, config.program);
    QCOMPARE(loaded.custom, true);
    QCOMPARE(loaded.customBin, config.customBin);
    QCOMPARE(loaded.customArgs, config.customArgs);
}

void EditorTest::terminalDialogReflectsSettings()
{
    TerminalSettings::Config config;
    config.program    = QStringLiteral("xterm");
    config.custom     = true;
    config.customBin  = QStringLiteral("/bin/term");
    config.customArgs = QStringLiteral("-e");
    TerminalSettings::save(config);

    TerminalSettingsDialog dlg;
    auto *combo = dlg.findChild<QComboBox *>(QStringLiteral("terminalCombo"));
    auto *custom = dlg.findChild<QCheckBox *>(QStringLiteral("customCheck"));
    auto *bin = dlg.findChild<QLineEdit *>(QStringLiteral("binField"));
    auto *args = dlg.findChild<QLineEdit *>(QStringLiteral("argsField"));
    QVERIFY(combo);
    QVERIFY(custom);
    QVERIFY(bin);
    QVERIFY(args);

    QCOMPARE(combo->currentData().toString(), QStringLiteral("xterm"));
    QCOMPARE(custom->isChecked(), true);
    QCOMPARE(combo->isEnabled(), false);
    QCOMPARE(bin->text(), QStringLiteral("/bin/term"));
    QCOMPARE(bin->isEnabled(), true);
    QCOMPARE(args->text(), QStringLiteral("-e"));
    QCOMPARE(args->isEnabled(), true);

    custom->setChecked(false);
    QCOMPARE(combo->isEnabled(), true);
    QCOMPARE(bin->isEnabled(), false);
    QCOMPARE(args->isEnabled(), false);
}

QTEST_MAIN(EditorTest)
#include "tst_editor.moc"
