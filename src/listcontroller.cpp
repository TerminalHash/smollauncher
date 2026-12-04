#include "include/listcontroller.h"

#include "include/appitem.h"
#include "include/apputil.h"
#include "include/desktopentry.h"
#include "include/desktoppickerdialog.h"
#include "include/launcherfilterproxy.h"
#include "include/launchermodel.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QLineEdit>
#include <QMessageBox>
#include <QSet>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeView>
#include <QWidget>

#include <algorithm>

namespace {

QString mwTr(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

} // namespace

ListController::ListController(QObject *parent)
    : QObject(parent),
      m_model(new LauncherModel(this)),
      m_proxy(new LauncherFilterProxy(this))
{
    m_proxy->setSourceModel(m_model);
}

LauncherModel *ListController::model() const
{
    return m_model;
}

LauncherFilterProxy *ListController::proxy() const
{
    return m_proxy;
}

void ListController::setup(QTreeView *view, QLineEdit *filterField)
{
    m_view = view;
    m_filterField = filterField;

    m_view->setModel(m_proxy);
    m_view->setHeaderHidden(true);
    m_view->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setDragEnabled(true);
    m_view->setAcceptDrops(true);
    m_view->setDropIndicatorShown(true);
    m_view->setDragDropMode(QAbstractItemView::InternalMove);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setAutoExpandDelay(400);

    m_filterField->setClearButtonEnabled(true);
    m_filterField->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_model->appendRow(createCategoryItem(mwTr("General")));
    m_view->expandAll();

    connect(m_view, &QTreeView::expanded, this,
            [this](const QModelIndex &proxyIdx) {
        if (m_applyingFilter) return;
        auto *item = m_model->itemFromIndex(fromProxy(proxyIdx));
        if (item && item->data(TypeRole).toInt() == TypeCategory) {
            emit categoryExpansionChanged(item, true);
        }
    });
    connect(m_view, &QTreeView::collapsed, this,
            [this](const QModelIndex &proxyIdx) {
        if (m_applyingFilter) return;
        auto *item = m_model->itemFromIndex(fromProxy(proxyIdx));
        if (item && item->data(TypeRole).toInt() == TypeCategory) {
            emit categoryExpansionChanged(item, false);
        }
    });

    connect(m_model, &LauncherModel::itemMoved, this,
            &ListController::itemMoved);
}

QStandardItem *ListController::createCategoryItem(const QString &name,
                                                  const QString &iconPath)
{
    auto *it = new QStandardItem(name);
    it->setData(TypeCategory, TypeRole);
    it->setData(iconPath, IconPathRole);
    it->setToolTip(name);
    it->setData(true, ExpandedRole);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable
                 | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
    applyCategoryIcon(it);
    return it;
}

void ListController::applyCategoryIcon(QStandardItem *cat) const
{
    if (!cat) return;
    const QString path = cat->data(IconPathRole).toString();
    if (path.isEmpty() || !QFileInfo::exists(path))
        cat->setIcon(QIcon::fromTheme(QStringLiteral("folder")));
    else
        cat->setIcon(QIcon(path));
}

QStandardItem *ListController::createSeparatorItem()
{
    auto *it = new QStandardItem(QStringLiteral("——————"));
    it->setData(TypeSeparator, TypeRole);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable
                 | Qt::ItemIsDragEnabled);
    return it;
}

AppItem *ListController::createAppItem(const QString &name)
{
    auto *it = new AppItem(name);
    it->setData(TypeApp, TypeRole);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable
                 | Qt::ItemIsDragEnabled);
    it->setIcon(QIcon::fromTheme(QStringLiteral("application-x-executable")));
    return it;
}

QStandardItem *ListController::categoryForInsert() const
{
    const QModelIndex proxyCur = m_view->currentIndex();
    if (proxyCur.isValid()) {
        auto *it = m_model->itemFromIndex(fromProxy(proxyCur));
        if (it->data(TypeRole).toInt() == TypeCategory) return it;
        if (it->parent()) return it->parent();
    }
    for (int i = 0; i < m_model->rowCount(); ++i)
        if (m_model->item(i)->data(TypeRole).toInt() == TypeCategory)
            return m_model->item(i);
    return nullptr;
}

QStandardItem *ListController::selectedCategory() const
{
    const QModelIndex proxyCur = m_view->currentIndex();
    if (!proxyCur.isValid()) return nullptr;

    auto *it = m_model->itemFromIndex(fromProxy(proxyCur));
    if (!it) return nullptr;
    return it->data(TypeRole).toInt() == TypeCategory ? it : it->parent();
}

QModelIndex ListController::toProxy(const QModelIndex &sourceIdx) const
{
    return m_proxy->mapFromSource(sourceIdx);
}

QModelIndex ListController::fromProxy(const QModelIndex &proxyIdx) const
{
    return m_proxy->mapToSource(proxyIdx);
}

void ListController::addCategory()
{
    auto *cat = createCategoryItem(mwTr("New category"));
    m_model->appendRow(cat);
    const QModelIndex proxyIdx = toProxy(cat->index());
    m_view->setCurrentIndex(proxyIdx);
    m_view->edit(proxyIdx);
}

void ListController::addApplication()
{
    auto *parent = categoryForInsert();
    if (!parent) {
        parent = createCategoryItem(mwTr("General"));
        m_model->appendRow(parent);
    }

    auto *app = createAppItem(mwTr("New application"));
    int insertRow = parent->rowCount();
    const QModelIndex proxyCur = m_view->currentIndex();
    if (proxyCur.isValid()) {
        auto *it = m_model->itemFromIndex(fromProxy(proxyCur));
        if (it && it->parent() == parent)
            insertRow = it->row() + 1;
    }
    parent->insertRow(insertRow, app);
    m_view->expand(toProxy(parent->index()));
    m_view->setCurrentIndex(toProxy(app->index()));
}

void ListController::addFromDesktop()
{
    DesktopPickerDialog dlg(qobject_cast<QWidget *>(parent()));
    if (dlg.exec() != QDialog::Accepted) return;

    const DesktopEntry e = dlg.selected();
    if (e.program.isEmpty()) return;

    if (!e.id.isEmpty()) {
        for (int i = 0; i < m_model->rowCount(); ++i) {
            auto *cat = m_model->item(i);
            if (cat->data(TypeRole).toInt() != TypeCategory) continue;
            for (int j = 0; j < cat->rowCount(); ++j) {
                auto *a = dynamic_cast<AppItem *>(cat->child(j));
                if (!a || a->desktopFileId != e.id) continue;

                const auto ans = QMessageBox::question(
                    qobject_cast<QWidget *>(parent()),
                    mwTr("Already imported"),
                    mwTr("\"%1\" was already imported from the same menu entry.\n\n"
                         "Add another copy?").arg(e.name),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                if (ans != QMessageBox::Yes) {
                    m_view->setCurrentIndex(toProxy(a->index()));
                    m_view->scrollTo(toProxy(a->index()));
                    return;
                }
                break;
            }
        }
    }

    if (AppItem *match = findExistingApp(e.program, e.arguments)) {
        const auto ans = QMessageBox::question(
            qobject_cast<QWidget *>(parent()),
            mwTr("Possible duplicate"),
            mwTr("An entry with the same binary and arguments already exists:\n"
                 "  \"%1\"  (%2)\n\nAdd another copy?")
                .arg(match->text(), match->binaryPath),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) {
            m_view->setCurrentIndex(toProxy(match->index()));
            m_view->scrollTo(toProxy(match->index()));
            return;
        }
    }

    auto *parentItem = categoryForInsert();
    if (!parentItem) {
        parentItem = createCategoryItem(mwTr("General"));
        m_model->appendRow(parentItem);
    }

    auto *app = createAppItem(e.name);
    app->binaryPath = e.program;
    app->arguments = e.arguments;
    app->workDir = e.path;
    app->launchInTerminal = e.terminal;
    app->singleInstance = true;
    app->isScript = AppUtil::isScriptFile(e.program);
    if (app->isScript)
        app->launchInTerminal = true;
    app->desktopFileId = e.id;

    const QString iconPath = DesktopEntryScanner::resolveIconName(e.icon);
    if (!iconPath.isEmpty()) {
        app->iconPath = iconPath;
        app->setIcon(QIcon(iconPath));
    }

    parentItem->appendRow(app);
    updateBinaryIndicator(app);
    m_view->expand(toProxy(parentItem->index()));
    m_view->setCurrentIndex(toProxy(app->index()));
    emit statusMessage(mwTr("Imported: %1").arg(e.name));
}

void ListController::addSeparator()
{
    auto *parent = categoryForInsert();
    if (!parent) return;

    int insertRow = parent->rowCount();
    const QModelIndex proxyCur = m_view->currentIndex();
    if (proxyCur.isValid()) {
        auto *it = m_model->itemFromIndex(fromProxy(proxyCur));
        if (it && it->parent() == parent)
            insertRow = it->row() + 1;
    }
    parent->insertRow(insertRow, createSeparatorItem());
}

void ListController::moveUp()
{
    const QModelIndex proxyCur = m_view->currentIndex();
    if (!proxyCur.isValid()) return;
    const QModelIndex cur = fromProxy(proxyCur);
    if (!cur.isValid()) return;

    const int row = cur.row();
    if (row <= 0) return;

    auto *it = m_model->itemFromIndex(cur);
    auto *parent = it->parent();
    QStandardItem *moved = nullptr;
    if (parent) {
        moved = parent->takeRow(row).first();
        parent->insertRow(row - 1, moved);
    } else {
        moved = m_model->takeRow(row).first();
        m_model->insertRow(row - 1, moved);
    }
    if (moved)
        m_view->setCurrentIndex(toProxy(moved->index()));
}

void ListController::moveDown()
{
    const QModelIndex proxyCur = m_view->currentIndex();
    if (!proxyCur.isValid()) return;
    const QModelIndex cur = fromProxy(proxyCur);
    if (!cur.isValid()) return;

    auto *it = m_model->itemFromIndex(cur);
    auto *parent = it->parent();
    const int row = cur.row();
    const int count = parent ? parent->rowCount() : m_model->rowCount();
    if (row >= count - 1) return;

    QStandardItem *moved = nullptr;
    if (parent) {
        moved = parent->takeRow(row).first();
        parent->insertRow(row + 1, moved);
    } else {
        moved = m_model->takeRow(row).first();
        m_model->insertRow(row + 1, moved);
    }
    if (moved)
        m_view->setCurrentIndex(toProxy(moved->index()));
}

void ListController::removeCurrent()
{
    const QModelIndex proxyCur = m_view->currentIndex();
    if (!proxyCur.isValid()) return;
    auto *it = m_model->itemFromIndex(fromProxy(proxyCur));
    if (!it) return;

    if (it->data(TypeRole).toInt() == TypeCategory) {
        int categories = 0;
        for (int i = 0; i < m_model->rowCount(); ++i)
            if (m_model->item(i)->data(TypeRole).toInt() == TypeCategory)
                ++categories;
        if (categories <= 1) {
            QMessageBox::information(qobject_cast<QWidget *>(parent()),
                                     mwTr("Remove category"),
                                     mwTr("At least one category is required."));
            return;
        }

        const auto answer = QMessageBox::question(
            qobject_cast<QWidget *>(parent()),
            mwTr("Remove category"),
            mwTr("Remove category \"%1\" and everything in it?").arg(it->text()));
        if (answer != QMessageBox::Yes) return;
    }

    auto *parentItem = it->parent();
    const int row = it->row();
    QStandardItem *next = nullptr;
    if (parentItem) {
        if (row + 1 < parentItem->rowCount())
            next = parentItem->child(row + 1);
        else if (row > 0)
            next = parentItem->child(row - 1);
    } else {
        if (row + 1 < m_model->rowCount())
            next = m_model->item(row + 1);
        else if (row > 0)
            next = m_model->item(row - 1);
    }

    emit editorClearRequested();

    ListUndoEntry undo;
    undo.kind = ListUndoEntry::Kind::Removed;
    undo.parent = parentItem;
    undo.row = row;
    undo.item = it;
    undo.description = mwTr("Remove \"%1\"").arg(it->text());

    if (parentItem) {
        if (parentItem->takeRow(row).isEmpty())
            return;
    } else {
        if (m_model->takeRow(row).isEmpty())
            return;
    }
    m_undo.push(undo);

    if (next) {
        const QModelIndex proxyNext = toProxy(next->index());
        if (proxyNext.isValid()) {
            m_view->setCurrentIndex(proxyNext);
            m_view->scrollTo(proxyNext);
        }
    }

    m_view->setFocus();
    emit statusMessage(mwTr("Removed \"%1\" (Ctrl+Z to undo)")
                           .arg(undo.item->text()));
}

void ListController::filterChanged(const QString &text)
{
    m_applyingFilter = true;
    m_proxy->setFilterText(text);
    const bool filtering = !m_proxy->filterText().isEmpty();

    m_view->setDragEnabled(!filtering);

    if (filtering) {
        m_view->expandAll();
    } else {
        for (int i = 0; i < m_model->rowCount(); ++i) {
            auto *cat = m_model->item(i);
            if (cat->data(TypeRole).toInt() != TypeCategory)
                continue;
            const QModelIndex proxy = toProxy(cat->index());
            if (!proxy.isValid())
                continue;
            if (cat->data(ExpandedRole).toBool())
                m_view->expand(proxy);
            else
                m_view->collapse(proxy);
        }
    }
    m_applyingFilter = false;
}

void ListController::itemMoved(QStandardItem *item)
{
    if (!item) return;

    m_view->selectionModel()->clearSelection();
    m_view->selectionModel()->clearCurrentIndex();

    QPersistentModelIndex srcIdx(item->index());
    QTimer::singleShot(0, this, [this, srcIdx]{
        if (!srcIdx.isValid()) return;
        const QModelIndex proxyIdx = toProxy(QModelIndex(srcIdx));
        if (!proxyIdx.isValid()) return;
        const QModelIndex proxyParent = proxyIdx.parent();
        if (proxyParent.isValid())
            m_view->expand(proxyParent);
        m_view->setCurrentIndex(proxyIdx);
        m_view->scrollTo(proxyIdx);
    });
}

bool ListController::isBinaryValid(const QString &path) const
{
    if (path.isEmpty()) return false;

    if (path.contains(QLatin1Char('/')) || QFileInfo(path).isAbsolute()) {
        const QFileInfo fi(path);
        return fi.exists() && fi.isFile() && fi.isExecutable();
    }
    return !QStandardPaths::findExecutable(path).isEmpty();
}

void ListController::updateBinaryIndicator(AppItem *app)
{
    if (!app) return;

    QVariant colour;
    QString tooltip;
    if (!app->binaryPath.isEmpty()) {
        if (isBinaryValid(app->binaryPath)) {
            tooltip = app->text();
        } else {
            colour = QColor(QStringLiteral("#d32f2f"));
            tooltip = mwTr("Binary not found or not executable:\n%1")
                          .arg(app->binaryPath);
        }
    }

    if (app->data(Qt::ForegroundRole) != colour)
        app->setData(colour, Qt::ForegroundRole);
    if (app->toolTip() != tooltip)
        app->setToolTip(tooltip);
}

AppItem *ListController::findExistingApp(const QString &binary,
                                         const QStringList &arguments) const
{
    if (binary.isEmpty()) return nullptr;

    for (int i = 0; i < m_model->rowCount(); ++i) {
        auto *cat = m_model->item(i);
        if (cat->data(TypeRole).toInt() != TypeCategory) continue;
        for (int j = 0; j < cat->rowCount(); ++j) {
            auto *app = dynamic_cast<AppItem *>(cat->child(j));
            if (!app) continue;
            if (app->binaryPath == binary && app->arguments == arguments)
                return app;
        }
    }
    return nullptr;
}

void ListController::sortCategoryApps(QStandardItem *cat)
{
    if (!cat || cat->data(TypeRole).toInt() != TypeCategory) return;

    int appCount = 0;
    for (int i = 0; i < cat->rowCount(); ++i)
        if (cat->child(i)->data(TypeRole).toInt() == TypeApp)
            ++appCount;
    if (appCount < 2) return;

    ListUndoEntry undo;
    undo.kind = ListUndoEntry::Kind::Sorted;
    undo.description = mwTr("Sort \"%1\"").arg(cat->text());
    QList<QStandardItem *> order;
    for (int i = 0; i < cat->rowCount(); ++i)
        order << cat->child(i);
    undo.orders.append({ cat, order });
    m_undo.push(undo);

    const int sorted = sortCategoryAppsCore(cat);
    if (sorted >= 2) {
        m_view->setFocus();
        emit statusMessage(mwTr("Sorted %1 entries in \"%2\"")
                               .arg(sorted).arg(cat->text()));
    }
}

int ListController::sortCategoryAppsCore(QStandardItem *cat)
{
    if (!cat || cat->data(TypeRole).toInt() != TypeCategory) return 0;

    int appCount = 0;
    for (int i = 0; i < cat->rowCount(); ++i)
        if (cat->child(i)->data(TypeRole).toInt() == TypeApp)
            ++appCount;
    if (appCount < 2) return 0;

    QStandardItem *selected = nullptr;
    const QModelIndex current = m_view->currentIndex();
    if (current.isValid()) {
        auto *it = m_model->itemFromIndex(fromProxy(current));
        if (it && it->parent() == cat)
            selected = it;
    }

    QList<QStandardItem *> all;
    while (cat->rowCount() > 0)
        all.append(cat->takeRow(0).first());

    QList<QStandardItem *> result;
    QList<QStandardItem *> buffer;

    auto flush = [&]() {
        std::sort(buffer.begin(), buffer.end(),
                  [](QStandardItem *a, QStandardItem *b){
            const int c = QString::localeAwareCompare(
                a->text().toLower(), b->text().toLower());
            if (c != 0) return c < 0;
            return QString::localeAwareCompare(a->text(), b->text()) < 0;
        });
        result.append(buffer);
        buffer.clear();
    };

    for (auto *it : all) {
        if (it->data(TypeRole).toInt() == TypeSeparator) {
            flush();
            result.append(it);
        } else {
            buffer.append(it);
        }
    }
    flush();

    for (auto *it : result)
        cat->appendRow(it);

    if (selected) {
        const QModelIndex proxyIdx = toProxy(selected->index());
        if (proxyIdx.isValid()) {
            m_view->setCurrentIndex(proxyIdx);
            m_view->scrollTo(proxyIdx);
        }
    }
    return appCount;
}

void ListController::sortAllCategories()
{
    QList<QPair<QStandardItem *, QList<QStandardItem *>>> orders;

    for (int i = 0; i < m_model->rowCount(); ++i) {
        auto *cat = m_model->item(i);
        if (cat->data(TypeRole).toInt() != TypeCategory)
            continue;

        int appCount = 0;
        for (int j = 0; j < cat->rowCount(); ++j)
            if (cat->child(j)->data(TypeRole).toInt() == TypeApp)
                ++appCount;
        if (appCount < 2)
            continue;

        QList<QStandardItem *> order;
        for (int j = 0; j < cat->rowCount(); ++j)
            order << cat->child(j);
        orders.append({ cat, order });
    }

    if (orders.isEmpty())
        return;

    ListUndoEntry undo;
    undo.kind = ListUndoEntry::Kind::Sorted;
    undo.description = mwTr("Sort all categories");
    undo.orders = orders;
    m_undo.push(undo);

    int categories = 0;
    int apps = 0;
    for (const auto &pair : orders) {
        const int sorted = sortCategoryAppsCore(pair.first);
        if (sorted >= 2) {
            ++categories;
            apps += sorted;
        }
    }

    if (categories > 0) {
        m_view->setFocus();
        emit statusMessage(mwTr("Sorted %1 entries in %2 categories")
                               .arg(apps).arg(categories));
    }
}

void ListController::undoLastAction()
{
    if (m_undo.isEmpty()) {
        emit statusMessage(mwTr("Nothing to undo"));
        return;
    }

    const ListUndoEntry undo = m_undo.takeLast();

    if (undo.kind == ListUndoEntry::Kind::Removed) {
        if (undo.parent && undo.parent->model() != m_model) {
            m_undo.push(undo);
            QMessageBox::warning(qobject_cast<QWidget *>(parent()),
                                 mwTr("Undo"),
                                 mwTr("Cannot undo this removal."));
            return;
        }

        if (undo.parent) {
            const int row = qBound(0, undo.row, undo.parent->rowCount());
            undo.parent->insertRow(row, undo.item);
        } else {
            const int row = qBound(0, undo.row, m_model->rowCount());
            m_model->insertRow(row, undo.item);
        }

        const QModelIndex proxy = toProxy(undo.item->index());
        if (proxy.isValid()) {
            m_view->setCurrentIndex(proxy);
            m_view->scrollTo(proxy);
        }
    } else {
        for (const auto &pair : undo.orders) {
            auto *cat = pair.first;
            if (!cat || cat->model() != m_model)
                continue;

            QList<QStandardItem *> current;
            while (cat->rowCount() > 0)
                current.append(cat->takeRow(0).first());

            QSet<QStandardItem *> currentSet;
            for (QStandardItem *item : current)
                currentSet.insert(item);

            QSet<QStandardItem *> ordered;
            for (QStandardItem *item : pair.second) {
                if (currentSet.contains(item)) {
                    cat->appendRow(item);
                    ordered.insert(item);
                }
            }
            for (QStandardItem *item : current) {
                if (!ordered.contains(item))
                    cat->appendRow(item);
            }
        }
    }

    m_view->setFocus();
    emit statusMessage(mwTr("Undone: %1").arg(undo.description));
}

void ListController::clearUndoHistory()
{
    m_undo.clear();
}
