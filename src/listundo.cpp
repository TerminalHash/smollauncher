#include "include/listundo.h"

#include <QStandardItem>

void ListUndo::push(const ListUndoEntry &entry)
{
    m_entries.append(entry);

    while (m_entries.size() > kMaxEntries) {
        const ListUndoEntry old = m_entries.takeFirst();
        if (old.kind == ListUndoEntry::Kind::Removed && old.item)
            delete old.item;
    }
}

ListUndoEntry ListUndo::takeLast()
{
    return m_entries.isEmpty() ? ListUndoEntry() : m_entries.takeLast();
}

void ListUndo::clear()
{
    for (const ListUndoEntry &entry : m_entries) {
        if (entry.kind == ListUndoEntry::Kind::Removed && entry.item)
            delete entry.item;
    }
    m_entries.clear();
}
