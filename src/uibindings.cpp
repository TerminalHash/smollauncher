#include "include/uibindings.h"

#include "include/mainwindow.h"
#include "include/aboutdialog.h"
#include "include/appitem.h"
#include "include/configpaths.h"
#include "include/terminalsettingsdialog.h"
#include "editorcontroller.h"
#include "ui_smollauncher_UI.h"

#include <QAction>
#include <QCheckBox>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QPushButton>
#include <QShortcut>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QTreeView>

UiBindings::UiBindings(Ui::MainWindow *ui, MainWindow *window, QObject *parent)
    : QObject(parent), m_ui(ui), m_window(window)
{
}

void UiBindings::setup()
{
    // ---- toolbar buttons -------------------------------------------------
    connect(m_ui->AddAppBtn, &QPushButton::clicked, m_window,
            &MainWindow::onAddApplication);
    connect(m_ui->AddCatBtn, &QPushButton::clicked, m_window,
            &MainWindow::onAddCategory);
    connect(m_ui->AddSepBtn, &QPushButton::clicked, m_window,
            &MainWindow::onAddSeparator);
    connect(m_ui->MoveUpBtn, &QPushButton::clicked, m_window,
            &MainWindow::onMoveUp);
    connect(m_ui->MoveDownBtn, &QPushButton::clicked, m_window,
            &MainWindow::onMoveDown);
    connect(m_ui->OpenDirBtn, &QPushButton::clicked, m_window,
            &MainWindow::onOpenDirectory);
    connect(m_ui->RemoveBtn, &QPushButton::clicked, m_window,
            &MainWindow::onRemoveFromList);
    connect(m_ui->LaunchAppBtn, &QPushButton::clicked, m_window,
            &MainWindow::onLaunchApp);

    // ---- editor widgets --------------------------------------------------
    connect(m_ui->ChooseWorkDir, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).chooseWorkDir();
    });
    connect(m_ui->ChooseBin, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).chooseBinary();
    });
    connect(m_ui->IconChooseButton, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).chooseIcon();
    });
    connect(m_ui->AddEnvBtn, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).addEnvVar();
    });
    connect(m_ui->RemoveEnvBtn, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).removeEnvVar();
    });

    using Field = EditorController::Field;
    connect(m_ui->AppNameField, &QLineEdit::textChanged, m_window,
            [this]{ EditorController(m_window).saveField(Field::Name); });
    connect(m_ui->ArgField, &QLineEdit::textChanged, m_window,
            [this]{ EditorController(m_window).saveField(Field::Arguments); });
    connect(m_ui->IconField, &QLineEdit::textChanged, m_window,
            [this]{ EditorController(m_window).saveField(Field::Icon); });
    connect(m_ui->WorkDirField, &QLineEdit::textChanged, m_window,
            [this]{ EditorController(m_window).saveField(Field::WorkDir); });
    connect(m_ui->BinField, &QLineEdit::textChanged, m_window,
            [this]{ EditorController(m_window).saveField(Field::Binary); });
    connect(m_ui->isTerminalChk, &QCheckBox::toggled, m_window,
            [this]{ EditorController(m_window).saveField(Field::Terminal); });
    connect(m_ui->isDebugChk, &QCheckBox::toggled, m_window,
            [this]{ EditorController(m_window).saveField(Field::Debug); });
    connect(m_ui->isSingleChk, &QCheckBox::toggled, m_window,
            [this]{ EditorController(m_window).saveField(Field::Single); });
    connect(m_ui->envVars, &QTableWidget::itemChanged, m_window,
            [this](QTableWidgetItem *){
        EditorController(m_window).saveField(Field::Environment);
    });

    connect(m_ui->categoryNameField, &QLineEdit::textChanged, m_window, [this]{
        EditorController(m_window).saveField(Field::CategoryName);
    });
    connect(m_ui->categoryIconField, &QLineEdit::textChanged, m_window, [this]{
        EditorController(m_window).saveField(Field::CategoryIcon);
    });
    connect(m_ui->chooseCatIconBtn, &QPushButton::clicked, m_window, [this]{
        EditorController(m_window).chooseCategoryIcon();
    });
    connect(m_ui->categoryRemove, &QPushButton::clicked, m_window,
            &MainWindow::onRemoveFromList);

    // ---- tree ------------------------------------------------------------
    connect(m_ui->AppList->selectionModel(), &QItemSelectionModel::currentChanged,
            m_window, &MainWindow::onTreeSelectionChanged);
    connect(m_ui->AppList, &QTreeView::doubleClicked, m_window,
            &MainWindow::onTreeDoubleClicked);
    // The .ui file disables Qt's default tree menu; restore the custom policy
    // and wire the right-click signal to the context menu controller.
    m_ui->AppList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_ui->AppList, &QTreeView::customContextMenuRequested,
            m_window, &MainWindow::onTreeContextMenu);

    // ---- menu actions ----------------------------------------------------
    connect(m_ui->actionFile, &QAction::triggered, m_window, &MainWindow::onFileOpen);
    connect(m_ui->actionSaveList, &QAction::triggered, m_window, &MainWindow::onSaveConfig);
    connect(m_ui->actionSaveListAs, &QAction::triggered, m_window, &MainWindow::onSaveConfigAs);
    connect(m_ui->actionNewList, &QAction::triggered, m_window, &MainWindow::onNewList);
    connect(m_ui->actionAddFromMenu, &QAction::triggered, m_window, &MainWindow::onAddFromDesktop);
    connect(m_ui->actionExit, &QAction::triggered, m_window, [this]{
        m_window->close();
    });
    connect(m_ui->actionFixedWindowSize, &QAction::toggled, m_window, [this](bool fixed){
        if (fixed)
            m_window->saveFreeWindowSize();
        m_window->applyFixedWindowSize(fixed);
        launcherSettings().setValue(QStringLiteral("fixedWindowSize"), fixed);
    });
    connect(m_ui->actionAbout, &QAction::triggered, m_window, [this]{
        AboutDialog dlg(m_window);
        dlg.exec();
    });
    connect(m_ui->actionSortApps, &QAction::triggered, m_window, [this]{
        if (auto *cat = m_window->selectedCategory())
            m_window->sortCategoryApps(cat);
    });
    connect(m_ui->actionSortAllCategories, &QAction::triggered, m_window,
            &MainWindow::sortAllCategories);
    connect(m_ui->menuSort, &QMenu::aboutToShow, m_window, [this]{
        auto *cat = m_window->selectedCategory();
        int appCount = 0;
        if (cat) {
            for (int i = 0; i < cat->rowCount(); ++i)
                if (cat->child(i)->data(TypeRole).toInt() == TypeApp)
                    ++appCount;
        }
        m_ui->actionSortApps->setEnabled(appCount >= 2);

        bool anySortable = false;
        auto *model = m_window->model();
        for (int i = 0; i < model->rowCount() && !anySortable; ++i) {
            auto *item = model->item(i);
            if (item->data(TypeRole).toInt() != TypeCategory)
                continue;
            int count = 0;
            for (int j = 0; j < item->rowCount(); ++j)
                if (item->child(j)->data(TypeRole).toInt() == TypeApp)
                    ++count;
            anySortable = count >= 2;
        }
        m_ui->actionSortAllCategories->setEnabled(anySortable);
    });

#ifdef Q_OS_LINUX
    connect(m_ui->actionTerminalEmulator, &QAction::triggered, m_window, [this]{
        TerminalSettingsDialog dlg(m_window);
        dlg.exec();
    });
#else
    m_ui->actionTerminalEmulator->setVisible(false);
#endif

    // ---- keyboard shortcuts for menu actions -----------------------------
    m_ui->actionNewList->setShortcut(QKeySequence::New);
    m_ui->actionFile->setShortcut(QKeySequence::Open);
    m_ui->actionSaveList->setShortcut(QKeySequence::Save);
    m_ui->actionSaveListAs->setShortcut(QKeySequence::SaveAs);
    m_ui->actionExit->setShortcut(QKeySequence::Quit);
    m_ui->actionAddFromMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+A")));

    // ---- model item changes ----------------------------------------------
    connect(m_window->model(), &QStandardItemModel::itemChanged, m_window,
            [this](QStandardItem *item){
        if (!m_window->dirtySuppressed())
            m_window->setDirty();
        if (item == m_window->currentItem()) {
            QSignalBlocker b1(m_ui->categoryNameField),
                           b2(m_ui->categoryIconField);
            if (item->data(TypeRole).toInt() == TypeCategory) {
                m_ui->categoryNameField->setText(item->text());
                m_ui->categoryIconField->setText(
                    item->data(IconPathRole).toString());
            } else {
                QSignalBlocker b(m_ui->AppNameField);
                m_ui->AppNameField->setText(item->text());
            }
        }
        if (item->data(TypeRole).toInt() == TypeCategory) {
            if (!item->toolTip().isEmpty() && item->toolTip() != item->text()) {
                QSignalBlocker block(m_window->model());
                item->setToolTip(item->text());
            }
        }
        if (auto *app = dynamic_cast<AppItem *>(item))
            m_window->updateBinaryIndicator(app);
    });

    // ---- in-tree shortcuts ------------------------------------------------
    auto *returnKey = new QShortcut(QKeySequence(Qt::Key_Return), m_ui->AppList);
    returnKey->setContext(Qt::WidgetWithChildrenShortcut);
    connect(returnKey, &QShortcut::activated, m_window, &MainWindow::onLaunchApp);

    auto *enterKey = new QShortcut(QKeySequence(Qt::Key_Enter), m_ui->AppList);
    enterKey->setContext(Qt::WidgetWithChildrenShortcut);
    connect(enterKey, &QShortcut::activated, m_window, &MainWindow::onLaunchApp);

    auto *delKey = new QShortcut(QKeySequence(Qt::Key_Delete), m_ui->AppList);
    delKey->setContext(Qt::WidgetWithChildrenShortcut);
    connect(delKey, &QShortcut::activated, m_window, &MainWindow::onRemoveFromList);

    auto *undoKey = new QShortcut(QKeySequence::Undo, m_ui->AppList);
    undoKey->setContext(Qt::WidgetShortcut);
    connect(undoKey, &QShortcut::activated, m_window, [this]{
        m_window->undoLastAction();
    });

    auto *focusBin = new QShortcut(QKeySequence(QStringLiteral("Ctrl+L")), m_window);
    connect(focusBin, &QShortcut::activated, m_window, [this]{
        if (!m_ui->tabWidget->isTabEnabled(1)) return;
        m_ui->tabWidget->setCurrentIndex(1);
        m_ui->BinField->setFocus();
        m_ui->BinField->selectAll();
    });

    connect(m_ui->searchField, &QLineEdit::textChanged, m_window,
            &MainWindow::onFilterChanged);
    connect(m_ui->searchField, &QLineEdit::returnPressed, m_window, [this]{
        m_ui->AppList->setFocus();
    });

    auto *findShortcut = new QShortcut(QKeySequence::Find, m_window);
    connect(findShortcut, &QShortcut::activated, m_window, [this]{
        m_ui->searchField->setFocus();
        m_ui->searchField->selectAll();
    });

    connect(m_ui->statusbar, &QStatusBar::messageChanged, m_window,
            [this](const QString &msg){
        if (!msg.isEmpty()) return;
        if (m_window->selectionCommand().isEmpty()) return;
        QTimer::singleShot(0, m_window, [this]{
            if (!m_window->selectionCommand().isEmpty()
                && m_ui->statusbar->currentMessage().isEmpty())
                m_ui->statusbar->showMessage(m_window->selectionCommand());
        });
    });
}
