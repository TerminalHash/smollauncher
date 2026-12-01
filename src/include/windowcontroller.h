#ifndef WINDOWCONTROLLER_H
#define WINDOWCONTROLLER_H

#include <QObject>
#include <QString>

class QAction;
class QMainWindow;
class QTranslator;

namespace Ui { class MainWindow; }
class CatWidget;

// Owns window geometry, icon size, the easter-egg widget and translators.
class WindowController : public QObject
{
    Q_OBJECT
public:
    explicit WindowController(Ui::MainWindow *ui, QMainWindow *window,
                              QObject *parent = nullptr);

    void initialize();
    void applyFixedWindowSize(bool fixed);
    void saveFreeWindowSize();
    void updateCatWidth();
    void updateCatVisibility();
    void applyIconSize(int px);
    void switchLanguage(const QString &code);

signals:
    void languageChanged(const QString &code);

private:
    Ui::MainWindow *m_ui = nullptr;
    QMainWindow *m_window = nullptr;
    CatWidget *m_cat = nullptr;
    QTranslator *m_appTranslator = nullptr;
};

#endif // WINDOWCONTROLLER_H
