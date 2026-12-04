// ---------------------------------------------
#include "include/mainwindow.h"
#include "include/appitem.h"
#include "ui_smollauncher_UI.h"
#include "include/desktoppickerdialog.h"
#include "include/aboutdialog.h"
#include "include/commandline.h"
#include "include/apputil.h"
#include "include/listcontroller.h"
#include "include/persistencecontroller.h"
#include "include/windowcontroller.h"
#include "include/menucontroller.h"
#include "include/uibindings.h"
#include "include/configfile.h"
#include "include/configpaths.h"
#include "include/debug.h"
#include "include/catwidget.h"
#include "include/iconpickerdialog.h"
#include "include/terminalsettingsdialog.h"
#include "include/launcherfilterproxy.h"
#include "launchcontroller.h"
#include "contextmenucontroller.h"
#include "editorcontroller.h"
#include "importers/importcontroller.h"

// ---------------------------------------------
#include <algorithm>

// ---------------------------------------------
#include <QApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QUrl>
#include <QSignalBlocker>
#include <QSettings>
#include <QSet>
#include <QCloseEvent>
#include <QTimer>
#include <QStyle>
#include <QMenu>
#include <QActionGroup>
#include <QLibraryInfo>
#include <QLocale>
#include <QShortcut>
#include <QColor>
#include <QVariant>

// ----------------------------------------------------------------------------------------

namespace {

// Pick the UI language from the system locale on first launch. Only the
// languages shipped with the launcher are considered; everything else
// falls back to English.
QString systemLanguageCode()
{
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString &tag : uiLanguages) {
        if (tag.startsWith(QLatin1String("ru"), Qt::CaseInsensitive))
            return QStringLiteral("ru");
        if (tag.startsWith(QLatin1String("en"), Qt::CaseInsensitive))
            return QStringLiteral("en");
    }
    return QStringLiteral("en");
}

QString itemDescription(const QStandardItem *item)
{
    if (!item)
        return QStringLiteral("null");
    return QStringLiteral("type=%1 text=\"%2\" ptr=%3")
        .arg(item->data(TypeRole).toInt())
        .arg(item->text())
        .arg(static_cast<qulonglong>(reinterpret_cast<quintptr>(item)));
}

// Marks item/model updates that are not user edits as non-dirtying.
struct DirtySuppressor
{
    explicit DirtySuppressor(int &counter) : m_counter(counter) { ++m_counter; }
    ~DirtySuppressor() { --m_counter; }
    int &m_counter;
};

} // namespace

// ---------------------------------------------------------------------------
// constructor / destructor
// ---------------------------------------------------------------------------
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    m_windowController = new WindowController(ui, this, this);
    m_windowController->initialize();

    // Repurpose placeholder checkboxes from the designer file
    ui->isSingleChk->setText(tr("Single instance"));
    ui->isSingleChk->setChecked(true);

    m_list = new ListController(this);
    m_model = m_list->model();
    m_proxy = m_list->proxy();
    m_list->setup(ui->AppList, ui->searchField);
    m_filterField = ui->searchField;

    m_persistence = new PersistenceController(m_list, this, this);
    m_menu = new MenuController(ui, this, m_persistence, this);
    m_menu->initialize();

    connect(m_menu, &MenuController::languageRequested,
            this, &MainWindow::switchLanguage);
    connect(m_menu, &MenuController::importSteam,
            this, &MainWindow::onImportFromSteam);
    connect(m_menu, &MenuController::importHeroicEpic,
            this, &MainWindow::onImportFromHeroicEpic);
    connect(m_menu, &MenuController::importHeroicGog,
            this, &MainWindow::onImportFromHeroicGog);
    connect(m_menu, &MenuController::importItch,
            this, &MainWindow::onImportFromItch);
    connect(m_menu, &MenuController::importRetroArch,
            this, &MainWindow::onImportFromRetroArch);
    connect(m_menu, &MenuController::importPrism,
            this, &MainWindow::onImportFromPrism);

    connect(m_list, &ListController::statusMessage,
            this, &MainWindow::updateStatus);
    connect(m_list, &ListController::editorClearRequested, this, [this]{
        m_currentItem = nullptr;
        EditorController(this).clear();
    });
    connect(m_list, &ListController::categoryExpansionChanged, this,
            [this](QStandardItem *item, bool expanded){
        ++m_dirtySuppress;      // UI state, not a user edit
        item->setData(expanded, ExpandedRole);
        --m_dirtySuppress;
        m_persistence->saveCategoryExpansionState();
    });

    connect(m_persistence, &PersistenceController::statusMessage,
            this, &MainWindow::updateStatus);
    connect(m_persistence, &PersistenceController::flushEditorRequested,
            this, [this](const QString &reason){
        EditorController(this).save(reason);
    });
    connect(m_persistence, &PersistenceController::clearEditorRequested, this, [this]{
        m_currentItem = nullptr;
        EditorController(this).clear();
    });
    connect(m_persistence, &PersistenceController::filterClearRequested, this, [this]{
        ui->searchField->clear();
    });
    connect(m_persistence, &PersistenceController::selectionResetRequested, this, [this]{
        m_selectionCommand.clear();
        ui->statusbar->clearMessage();
    });
    connect(m_persistence, &PersistenceController::expansionRequested, this,
            [this](QStandardItem *cat, bool expanded){
        const QModelIndex proxy = m_list->toProxy(cat->index());
        if (!proxy.isValid()) return;
        if (expanded) ui->AppList->expand(proxy);
        else          ui->AppList->collapse(proxy);
    });
    {
        const QString last = launcherSettings().value("lastConfigPath").toString();
        if (!last.isEmpty() && QFileInfo::exists(last))
        loadConfigFile(last);
    }

    // First launch: follow the system locale
    QSettings settings = launcherSettings();
    QString language = settings.value(QStringLiteral("language")).toString();
    if (language.isEmpty()) {
        language = systemLanguageCode();
        settings.setValue(QStringLiteral("language"), language);
        settings.sync();
    }

    m_bindings = new UiBindings(ui, this, this);
    m_bindings->setup();

    switchLanguage(language);

    ui->tabWidget->setEnabled(false);
    ui->statusbar->showMessage(tr("Ready"));
}

MainWindow::~MainWindow()
{
    m_list->clearUndoHistory();

    // Detach processes
    // Their finished-handlers use QPointer<MainWindow> and self-delete.
    for (QProcess *p : std::as_const(m_running)) {
        p->disconnect(this);
    }
    delete ui;
}

// ---------------------------------------------------------------------------
// model / connections
// ---------------------------------------------------------------------------


// ---------------------------------------------------------------------------
// item factories
// ---------------------------------------------------------------------------
QStandardItem *MainWindow::createCategoryItem(const QString &name,
                                               const QString &iconPath)
{
    return m_list->createCategoryItem(name, iconPath);
}

void MainWindow::applyCategoryIcon(QStandardItem *cat)
{
    m_list->applyCategoryIcon(cat);
}

QStandardItem *MainWindow::createSeparatorItem()
{
    return m_list->createSeparatorItem();
}

AppItem *MainWindow::createAppItem(const QString &name)
{
    return m_list->createAppItem(name);
}

// ---------------------------------------------------------------------------
// add / move / remove
// ---------------------------------------------------------------------------
QStandardItem *MainWindow::categoryForInsert() const
{
    return m_list->categoryForInsert();
}

QStandardItem *MainWindow::selectedCategory() const
{
    return m_list->selectedCategory();
}

void MainWindow::onAddCategory()
{
    m_list->addCategory();
}

void MainWindow::onAddApplication()
{
    m_list->addApplication();
}

void MainWindow::onAddFromDesktop()
{
    m_list->addFromDesktop();
}

void MainWindow::onAddSeparator()
{
    m_list->addSeparator();
}

void MainWindow::onMoveUp()
{
    m_list->moveUp();
}

void MainWindow::onMoveDown()
{
    m_list->moveDown();
}

void MainWindow::onRemoveFromList()
{
    m_list->removeCurrent();
}

void MainWindow::onLaunchApp()
{
    if (!m_currentItem || m_currentItem->data(TypeRole).toInt() != TypeApp) {
        QMessageBox::information(this, tr("SmolLauncher"),
            tr("Select an application in the list first."));
        return;
    }

    // Pick up any edits the user typed but hasn't confirmed elsewhere
    EditorController(this).save(QStringLiteral("launch"));

    LaunchController(this).launch(static_cast<AppItem *>(m_currentItem));
}

// ---------------------------------------------------------------------------
// selection / editors
// ---------------------------------------------------------------------------
void MainWindow::onTreeSelectionChanged(const QModelIndex &current,
                                        const QModelIndex &previous)
{
    Q_UNUSED(previous);

    Debug::detail(QStringLiteral("selectionChanged: current=%1 previous=%2 currentItem=%3")
        .arg(current.isValid() ? QStringLiteral("row=%1").arg(current.row())
                               : QStringLiteral("invalid"))
        .arg(previous.isValid() ? QStringLiteral("row=%1").arg(previous.row())
                                : QStringLiteral("invalid"))
        .arg(itemDescription(m_currentItem)));

    if (m_currentItem &&
        m_currentItem->data(TypeRole).toInt() == TypeApp) {
        EditorController(this).save(QStringLiteral("selection-change"));
    }

    if (!current.isValid()) {
        m_currentItem = nullptr;
        ui->tabWidget->setEnabled(false);
        EditorController(this).clear();
        refreshSelectionStatus();
        return;
    }

    auto *item = m_model->itemFromIndex(fromProxy(current));
    if (!item) {
        Debug::detail(QStringLiteral("selectionChanged: itemFromIndex returned null"));
        m_currentItem = nullptr;
        EditorController(this).clear();
        refreshSelectionStatus();
        return;
    }
    const int type = item->data(TypeRole).toInt();
    Debug::detail(QStringLiteral("selectionChanged: resolved %1").arg(itemDescription(item)));

    if (type == TypeApp || type == TypeCategory) {
        m_currentItem = item;
        EditorController editor(this);
        editor.loadItem(item);
        editor.applyMode(type);
    } else {
        ui->tabWidget->setEnabled(false);
        EditorController(this).clear();
    }

    refreshSelectionStatus();
}

// ---------------------------------------------------------------------------
// file pickers
// ---------------------------------------------------------------------------
void MainWindow::onOpenDirectory()
{
    if (!m_currentItem || m_currentItem->data(TypeRole).toInt() != TypeApp) return;
    auto *app = static_cast<AppItem *>(m_currentItem);

    QString dir = app->workDir;
    if (dir.isEmpty()) {
        const QString bin = CommandLine::resolveCommandPath(app->binaryPath);
        if (!bin.isEmpty() && QFileInfo(bin).isFile())
            dir = QFileInfo(bin).absolutePath();
    }
    if (dir.isEmpty() || !QDir(dir).exists()) {
        QMessageBox::warning(this, tr("Open directory"),
                             tr("Directory does not exist."));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

// ---------------------------------------------------------------------------
// environment variable table
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// launching
// ---------------------------------------------------------------------------
void MainWindow::onTreeDoubleClicked(const QModelIndex &index)
{
    if (!index.isValid()) return;
    auto *item = m_model->itemFromIndex(fromProxy(index));     // ← fromProxy
    if (!item) return;
    const int type = item->data(TypeRole).toInt();

    if (type == TypeApp) {
        LaunchController(this).launch(static_cast<AppItem *>(item));
    } else if (type == TypeCategory) {
        ui->AppList->edit(index);      // index is proxy — correct
    }
}

bool MainWindow::isScriptFile(const QString &path)
{
    return AppUtil::isScriptFile(path);
}

void MainWindow::updateStatus(const QString &msg)
{
    ui->statusbar->showMessage(msg, 8000);
}

// ---------------------------------------------------------------------------
// config persistence (File → Open / Save config)
// ---------------------------------------------------------------------------
bool MainWindow::isDirty() const
{
    return m_persistence ? m_persistence->isDirty() : false;
}

void MainWindow::onFileOpen()
{
    m_persistence->open();
}

void MainWindow::loadConfigFile(const QString &path)
{
    m_persistence->load(path);
}


void MainWindow::setDirty(bool dirty)
{
    m_persistence->setDirty(dirty);
}


bool MainWindow::saveCurrentConfig()
{
    return m_persistence->saveCurrent();
}

bool MainWindow::maybeSave()
{
    return m_persistence->maybeSave();
}

void MainWindow::onSaveConfig()
{
    m_persistence->save();
}

void MainWindow::onSaveConfigAs()
{
    m_persistence->saveAs();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!ui->actionFixedWindowSize->isChecked())
        saveFreeWindowSize();

    Debug::detail(QStringLiteral("closeEvent: dirty=%1 current=%2")
        .arg(m_persistence->isDirty())
        .arg(itemDescription(m_currentItem)));
    if (!m_persistence->maybeSave()) {
        e->ignore();
        Debug::detail(QStringLiteral("closeEvent: cancelled"));
        return;
    }
    QMainWindow::closeEvent(e);
}


void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updateCatWidth();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        // retranslateUi() resets some designer line edits (e.g. BinField,
        // WorkDirField) to empty strings. Their textChanged handlers write
        // straight into the selected app, which used to erase its paths.
        // Block them during retranslation and reload the item afterwards.
        {
            QSignalBlocker b1(ui->AppNameField), b2(ui->ArgField),
                           b3(ui->IconField), b4(ui->WorkDirField),
                           b5(ui->BinField), b6(ui->categoryNameField),
                           b7(ui->categoryIconField), b8(ui->envVars);

            ui->retranslateUi(this);
        }

        // Code-created widgets are not covered by retranslateUi().
        m_filterField->setPlaceholderText(tr("Filter…"));
        retranslateCodeMenus();

        // Restore the editor from the item — it owns the real values.
        if (m_currentItem) {
            const int type = m_currentItem->data(TypeRole).toInt();
            if (type == TypeApp || type == TypeCategory) {
                EditorController editor(this);
                editor.loadItem(m_currentItem);
                editor.applyMode(type);  // re-applies label_5 / label_6
            }
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::onNewList()
{
    m_persistence->newList();
}


void MainWindow::switchLanguage(const QString &code)
{
    m_windowController->switchLanguage(code);
}

void MainWindow::applyFixedWindowSize(bool fixed)
{
    m_windowController->applyFixedWindowSize(fixed);
}

void MainWindow::saveFreeWindowSize()
{
    m_windowController->saveFreeWindowSize();
}

void MainWindow::updateCatWidth()
{
    m_windowController->updateCatWidth();
}






void MainWindow::onTreeContextMenu(const QPoint &pos)
{
    ContextMenuController(this).showMenu(pos);
}

bool MainWindow::isBinaryValid(const QString &path) const
{
    return m_list->isBinaryValid(path);
}

void MainWindow::updateBinaryIndicator(AppItem *app)
{
    m_list->updateBinaryIndicator(app);
}

QModelIndex MainWindow::toProxy(const QModelIndex &sourceIdx) const
{
    return m_list->toProxy(sourceIdx);
}

QModelIndex MainWindow::fromProxy(const QModelIndex &proxyIdx) const
{
    return m_list->fromProxy(proxyIdx);
}

void MainWindow::onFilterChanged(const QString &text)
{
    m_list->filterChanged(text);
}

void MainWindow::sortCategoryApps(QStandardItem *cat)
{
    m_list->sortCategoryApps(cat);
}


void MainWindow::sortAllCategories()
{
    m_list->sortAllCategories();
}



void MainWindow::undoLastAction()
{
    m_list->undoLastAction();
}

void MainWindow::refreshSelectionStatus()
{
    // Only apps have a command line to display
    if (!m_currentItem || m_currentItem->data(TypeRole).toInt() != TypeApp) {
        m_selectionCommand.clear();
        ui->statusbar->clearMessage();
        return;
    }

    auto *app = static_cast<AppItem *>(m_currentItem);

    // Configured command = binary + args. This is what the user wrote, not
    // the wrapper that LaunchController::launch() might add (terminal / gdb). The wrapper
    // is an execution detail, not part of the entry's identity.
    QString cmd = app->binaryPath;
    if (!app->arguments.isEmpty())
        cmd += QLatin1Char(' ') + CommandLine::joinArgs(app->arguments);

    if (cmd.isEmpty()) {
        // Fresh app with no binary yet — nothing to show
        m_selectionCommand.clear();
        ui->statusbar->clearMessage();
        return;
    }

    m_selectionCommand = cmd;
    ui->statusbar->showMessage(cmd);   // no timeout → persistent
}

AppItem *MainWindow::findExistingApp(const QString &binary,
                                     const QStringList &arguments) const
{
    return m_list->findExistingApp(binary, arguments);
}

void MainWindow::onImportFromSteam()
{
    ImportController(this).fromSteam();
}

void MainWindow::onImportFromHeroicEpic()
{
    ImportController(this).fromHeroicEpic();
}

void MainWindow::onImportFromHeroicGog()
{
    ImportController(this).fromHeroicGog();
}

void MainWindow::onImportFromItch()
{
    ImportController(this).fromItch();
}

void MainWindow::onImportFromRetroArch()
{
    ImportController(this).fromRetroArch();
}

void MainWindow::onImportFromPrism()
{
    ImportController(this).fromPrism();
}


void MainWindow::retranslateCodeMenus()
{
    m_menu->retranslateMenus();
}
