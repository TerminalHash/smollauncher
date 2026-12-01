#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStandardItemModel>
#include <QHash>
#include <QProcess>
#include <QLineEdit>

#include "appitem.h"
#include "launchermodel.h"
#include "launcherfilterproxy.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class ImportController;
class LaunchController;
class ContextMenuController;
class EditorController;
class ListController;
class PersistenceController;
class WindowController;
class MenuController;
class UiBindings;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Accessors used by extracted controllers.
    LauncherModel *model() const { return m_model; }
    int dirtySuppressed() const { return m_dirtySuppress; }
    QStandardItem *currentItem() const { return m_currentItem; }
    QString selectionCommand() const { return m_selectionCommand; }
    bool isDirty() const;

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onAddApplication();
    void onAddCategory();
    void onAddSeparator();
    void onAddFromDesktop();
    void onMoveUp();
    void onMoveDown();
    void onRemoveFromList();
    void onOpenDirectory();

    void onNewList();

    void onTreeSelectionChanged(const QModelIndex &current, const QModelIndex &previous);
    void onTreeDoubleClicked(const QModelIndex &index);

    void onFileOpen();
    void onSaveConfig();
    void onSaveConfigAs();

    void onLaunchApp();
    void onTreeContextMenu(const QPoint &pos);
    void onFilterChanged(const QString &text);
    void undoLastAction();

    // importers
    void onImportFromSteam();
    void onImportFromHeroicEpic();
    void onImportFromHeroicGog();
    void onImportFromItch();
    void onImportFromRetroArch();
    void onImportFromPrism();

private:
    friend class ImportController;
    friend class LaunchController;
    friend class ContextMenuController;
    friend class EditorController;
    friend class UiBindings;

    Ui::MainWindow *ui;
    ListController *m_list = nullptr;
    PersistenceController *m_persistence = nullptr;
    WindowController *m_windowController = nullptr;
    MenuController *m_menu = nullptr;
    UiBindings *m_bindings = nullptr;
    LauncherModel *m_model = nullptr;      // was QStandardItemModel*
    QStandardItem *m_currentItem = nullptr;
    QHash<QString, QProcess *> m_running;

    int     m_dirtySuppress = 0;   // >0 while applying internal updates

    void loadConfigFile(const QString &path);   // extracted from onFileOpen
    void setDirty(bool dirty = true);

    bool maybeSave();                   // false when the user cancels
    bool saveCurrentConfig();           // flush editor + atomic write

    // helpers ------------------------------------------------------------
    void retranslateCodeMenus();

    QStandardItem *createCategoryItem(const QString &name,
                                      const QString &iconPath = QString());
    void applyCategoryIcon(QStandardItem *cat);

    QStandardItem *createSeparatorItem();
    AppItem       *createAppItem(const QString &name);

    void updateStatus(const QString &msg);

    static bool isScriptFile(const QString &path);

    QStandardItem *categoryForInsert() const;
    QStandardItem *selectedCategory() const;

    void switchLanguage(const QString &code);

    void applyFixedWindowSize(bool fixed);
    void saveFreeWindowSize();
    void updateCatWidth();




    bool isBinaryValid(const QString &path) const;
    void updateBinaryIndicator(AppItem *app);

    QModelIndex toProxy(const QModelIndex &sourceIdx) const;
    QModelIndex fromProxy(const QModelIndex &proxyIdx) const;

    LauncherFilterProxy *m_proxy       = nullptr;
    QLineEdit           *m_filterField = nullptr;
    
    void sortCategoryApps(QStandardItem *cat);
    void sortAllCategories();
    void refreshSelectionStatus();

    QString m_selectionCommand;      // empty when no app is selected

    AppItem *findExistingApp(const QString &binary,
                             const QStringList &arguments) const;
};

#endif // MAINWINDOW_H