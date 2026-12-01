#ifndef LISTUNDO_H
#define LISTUNDO_H

#include <QList>
#include <QPair>
#include <QString>

class QStandardItem;

// One entry in the in-memory undo history for destructive tree edits.
struct ListUndoEntry
{
    enum class Kind { Removed, Sorted };

    Kind kind = Kind::Sorted;
    QStandardItem *parent = nullptr;   // Removed: original parent (null = top level)
    int row = 0;                       // Removed: original row
    QStandardItem *item = nullptr;     // Removed: owned while on the undo stack
    QList<QPair<QStandardItem *, QList<QStandardItem *>>> orders; // Sorted
    QString description;
};

// Owns removed items while they are on the undo stack.
class ListUndo
{
public:
    static constexpr int kMaxEntries = 20;

    void push(const ListUndoEntry &entry);
    bool isEmpty() const { return m_entries.isEmpty(); }
    ListUndoEntry takeLast();
    void clear();

private:
    QList<ListUndoEntry> m_entries;
};

#endif // LISTUNDO_H
