#ifndef PERSISTENCECONTROLLER_H
#define PERSISTENCECONTROLLER_H

#include <QObject>
#include <QString>

class QLineEdit;
class QStandardItem;
class QWidget;
class ListController;

// Owns config paths, dirty state, list loading/saving and recent-list history.
class PersistenceController : public QObject
{
    Q_OBJECT
public:
    explicit PersistenceController(ListController *list, QWidget *parentWidget,
                                   QObject *parent = nullptr);

    QString configPath() const;
    bool isDirty() const;
    void setDirty(bool dirty = true);

    QStringList recentPaths() const;

public slots:
    void open();
    void save();
    void saveAs();
    void newList();
    void load(const QString &path);
    bool saveCurrent();
    bool maybeSave();
    void addToRecentLists(const QString &path);
    void saveCategoryExpansionState();

signals:
    void statusMessage(const QString &message);
    void dirtyChanged(bool dirty);
    void flushEditorRequested(const QString &reason);
    void clearEditorRequested();
    void filterClearRequested();
    void selectionResetRequested();
    void expansionRequested(QStandardItem *category, bool expanded);

private:
    bool writeConfigTo(const QString &path);

    ListController *m_list = nullptr;
    QWidget *m_parentWidget = nullptr;
    QString m_configPath;
    bool m_dirty = false;
    bool m_loadingConfig = false;
};

#endif // PERSISTENCECONTROLLER_H
