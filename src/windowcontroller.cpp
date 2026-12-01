#include "include/windowcontroller.h"

#include "include/catwidget.h"
#include "include/configpaths.h"
#include "ui_smollauncher_UI.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QMainWindow>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyle>
#include <QTranslator>
#include <QVBoxLayout>

WindowController::WindowController(Ui::MainWindow *ui, QMainWindow *window,
                                   QObject *parent)
    : QObject(parent), m_ui(ui), m_window(window)
{
}

void WindowController::initialize()
{
    m_ui->tabWidget->ensurePolished();
    m_ui->categoryPane->setPaletteSource(m_ui->tabWidget);
    m_ui->nothingPane->setPaletteSource(m_ui->tabWidget);

    m_cat = new CatWidget(m_ui->mainTab);
    m_ui->mainTabLayout->insertSpacerItem(
        3, new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding));
    m_ui->mainTabLayout->insertWidget(4, m_cat, 0, Qt::AlignHCenter);
    m_cat->hide();

    const int paneOffset =
        m_ui->tabWidget->tabBar()->sizeHint().height()
        - m_ui->tabWidget->style()->pixelMetric(
              QStyle::PM_TabBarBaseOverlap, nullptr, m_ui->tabWidget);
    for (QWidget *page : {m_ui->categoryEditorPage, m_ui->nothingPage}) {
        if (auto *outer = qobject_cast<QVBoxLayout *>(page->layout()))
            outer->setContentsMargins(0, paneOffset, 0, 0);
    }

    struct Entry { QAction *action; int px; };
    const Entry entries[] = {
        { m_ui->actionIconS16, 16 },
        { m_ui->actionIconS24, 24 },
        { m_ui->actionIconS32, 32 },
        { m_ui->actionIconS48, 48 },
    };
    auto *group = new QActionGroup(m_window);
    group->setExclusive(true);
    const int saved = launcherSettings().value(QStringLiteral("iconSize"), 24).toInt();
    for (const auto &e : entries) {
        e.action->setData(e.px);
        group->addAction(e.action);
        if (e.px == saved)
            e.action->setChecked(true);
    }
    connect(group, &QActionGroup::triggered, this, [this](QAction *a){
        applyIconSize(a->data().toInt());
        launcherSettings().setValue(QStringLiteral("iconSize"), a->data().toInt());
    });
    applyIconSize(saved);

    {
        QSignalBlocker block(m_ui->actionFixedWindowSize);
        m_ui->actionFixedWindowSize->setChecked(
            launcherSettings().value(QStringLiteral("fixedWindowSize"), true).toBool());
        applyFixedWindowSize(m_ui->actionFixedWindowSize->isChecked());
    }
}

void WindowController::applyFixedWindowSize(bool fixed)
{
    if (fixed) {
        m_window->resize(QSize(900, 600));
        m_window->setFixedSize(QSize(900, 600));
    } else {
        m_window->setMinimumSize(QSize(0, 0));
        m_window->setMaximumSize(QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX));

        const QSettings settings = launcherSettings();
        const int width = settings.value(QStringLiteral("freeWindowWidth"), 0).toInt();
        const int height = settings.value(QStringLiteral("freeWindowHeight"), 0).toInt();
        if (width > 0 && height > 0)
            m_window->resize(width, height);
    }
    updateCatVisibility();
}

void WindowController::saveFreeWindowSize()
{
    const QSize size = (m_window->isMaximized() || m_window->isFullScreen())
        ? m_window->normalGeometry().size()
        : QSize(m_window->width(), m_window->height());

    QSettings settings = launcherSettings();
    settings.setValue(QStringLiteral("freeWindowWidth"), size.width());
    settings.setValue(QStringLiteral("freeWindowHeight"), size.height());
}

void WindowController::updateCatWidth()
{
    if (!m_cat) return;

    const int natural = m_cat->sizeHint().width();
    const int available = qMax(natural, m_ui->mainTab->width() - 20);
    const int target = qBound(natural, natural + qMax(0, m_window->width() - 900),
                              available);
    if (m_cat->width() != target)
        m_cat->setFixedWidth(target);
}

void WindowController::updateCatVisibility()
{
    if (!m_cat) return;

    const bool requested =
        qEnvironmentVariable("SL_EBAKOT") == QLatin1String("1");
    m_cat->setVisible(requested && !m_ui->actionFixedWindowSize->isChecked());
    updateCatWidth();
}

void WindowController::applyIconSize(int px)
{
    if (px < 16) px = 16;
    if (px > 64) px = 64;

    m_ui->AppList->setIconSize(QSize(px, px));
    // Let the view size rows from the icon itself; a min-height stylesheet
    // only adds empty gaps between entries.
    m_ui->AppList->setStyleSheet(QString());
}

void WindowController::switchLanguage(const QString &code)
{
    qApp->removeTranslator(m_appTranslator);
    delete m_appTranslator;
    m_appTranslator = nullptr;

    if (code != QLatin1String("en")) {
        m_appTranslator = new QTranslator(this);
        if (m_appTranslator->load(":/i18n/smollauncher_" + code + ".qm"))
            qApp->installTranslator(m_appTranslator);
        else {
            delete m_appTranslator;
            m_appTranslator = nullptr;
        }
    }

    static QTranslator *qtTrans = nullptr;
    if (qtTrans) {
        qApp->removeTranslator(qtTrans);
        delete qtTrans;
        qtTrans = nullptr;
    }
    if (code != QLatin1String("en")) {
        qtTrans = new QTranslator(qApp);
        if (qtTrans->load(QLocale(code), "qt", "_",
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            qApp->installTranslator(qtTrans);
        else {
            delete qtTrans;
            qtTrans = nullptr;
        }
    }

    emit languageChanged(code);
}
