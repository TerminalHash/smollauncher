#ifndef LISTCONTROLLER_H
#define LISTCONTROLLER_H

#include <QObject>
#include <QModelIndex>
#include <QStringList>

#include "include/listundo.h"

class QLineEdit;
class QMessageBox;
class QStandardItem;
class QTreeView;
class QWidget;
class AppItem;
class LauncherFilterProxy;
class LauncherModel;

// Owns the application list model and all structural tree operations.
// MainWindow only forwards UI slots to this controller.
class ListController : public QObject
{
    Q_OBJECT
public:
    explicit ListController(QObject *parent = nullptr);

    void setup(QTreeView *view, QLineEdit *filterField);

    LauncherModel *model() const;
    LauncherFilterProxy *proxy() const;

    QStandardItem *createCategoryItem(const QString &name,
                                      const QString &iconPath = QString());
    QStandardItem *createSeparatorItem();
    AppItem *createAppItem(const QString &name);

    QStandardItem *categoryForInsert() const;
    QStandardItem *selectedCategory() const;
    QModelIndex toProxy(const QModelIndex &sourceIdx) const;
    QModelIndex fromProxy(const QModelIndex &proxyIdx) const;

    bool isBinaryValid(const QString &path) const;
    void updateBinaryIndicator(AppItem *app);
    AppItem *findExistingApp(const QString &binary,
                             const QStringList &arguments) const;

    void applyCategoryIcon(QStandardItem *cat) const;
    void sortCategoryApps(QStandardItem *cat);
    void sortAllCategories();
    void undoLastAction();
    void clearUndoHistory();

signals:
    void statusMessage(const QString &message);
    void editorClearRequested();
    void categoryExpansionChanged(QStandardItem *category, bool expanded);

public slots:
    void addCategory();
    void addApplication();
    void addFromDesktop();
    void addSeparator();
    void moveUp();
    void moveDown();
    void removeCurrent();
    void filterChanged(const QString &text);
    void itemMoved(QStandardItem *item);

private:
    int sortCategoryAppsCore(QStandardItem *cat);

    LauncherModel *m_model = nullptr;
    LauncherFilterProxy *m_proxy = nullptr;
    QTreeView *m_view = nullptr;
    QLineEdit *m_filterField = nullptr;
    ListUndo m_undo;
    bool m_applyingFilter = false;
};

#endif // LISTCONTROLLER_H
