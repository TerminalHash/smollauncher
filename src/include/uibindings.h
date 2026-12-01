#ifndef UIBINDINGS_H
#define UIBINDINGS_H

#include <QObject>

namespace Ui { class MainWindow; }
class MainWindow;

// Wires designer widgets, actions and shortcuts to the application controllers.
class UiBindings : public QObject
{
    Q_OBJECT
public:
    explicit UiBindings(Ui::MainWindow *ui, MainWindow *window,
                        QObject *parent = nullptr);

    void setup();

private:
    Ui::MainWindow *m_ui = nullptr;
    MainWindow *m_window = nullptr;
};

#endif // UIBINDINGS_H
