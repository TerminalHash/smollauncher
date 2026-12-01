#ifndef MENUCONTROLLER_H
#define MENUCONTROLLER_H

#include <QObject>
#include <QString>

class QMenu;
class QWidget;
class QAction;
class QActionGroup;
class PersistenceController;

namespace Ui { class MainWindow; }

// Builds and retranslated the code-created menus and shortcuts.
class MenuController : public QObject
{
    Q_OBJECT
public:
    explicit MenuController(Ui::MainWindow *ui, QWidget *window,
                            PersistenceController *persistence,
                            QObject *parent = nullptr);

    void initialize();
    void retranslateMenus();

public slots:
    void rebuildRecentMenu();

signals:
    void languageRequested(const QString &code);
    void importSteam();
    void importHeroicEpic();
    void importHeroicGog();
    void importItch();
    void importRetroArch();
    void importPrism();

private:
    Ui::MainWindow *m_ui = nullptr;
    QWidget *m_window = nullptr;
    PersistenceController *m_persistence = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_languageMenu = nullptr;
    QMenu *m_importMenu = nullptr;
};

#endif // MENUCONTROLLER_H
