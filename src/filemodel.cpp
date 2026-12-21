/*
 * MeeDS for Nokia N9 - the files of one folder, for QML lists.
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 */
#include "filemodel.h"
#include <QtCore/QHash>
#include <QtCore/QByteArray>

FileModel::FileModel(QObject *parent)
    : QAbstractListModel(parent), m_filtered(false)
{
    QHash<int, QByteArray> roles;
    roles[NameRole] = "name";
    roles[PathRole] = "path";
    roles[IsDirRole] = "isdir";
    roles[SizeRole] = "size";
    roles[MtimeRole] = "mtime";
    roles[ExtRole] = "ext";
    setRoleNames(roles);
}

int FileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_view.size();
}

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_view.size())
        return QVariant();
    const Entry &e = m_all.at(m_view.at(index.row()));
    switch (role) {
    case NameRole: return e.name;
    case PathRole: return e.path;
    case IsDirRole: return e.isdir;
    case SizeRole: return e.size;
    case MtimeRole: return e.mtime;
    case ExtRole: return e.ext;
    default: return QVariant();
    }
}

void FileModel::clear()
{
    beginResetModel();
    m_all.clear();
    m_view.clear();
    endResetModel();
    emit countChanged();
}

bool FileModel::matches(const Entry &e) const
{
    return !m_filtered || m_re.indexIn(e.name) >= 0;
}

void FileModel::append(const QVariantList &items)
{
    if (items.isEmpty())
        return;
    QList<int> added;
    for (int i = 0; i < items.size(); ++i) {
        QVariantMap m = items.at(i).toMap();
        Entry e;
        e.name = m.value("name").toString();
        e.path = m.value("path").toString();
        e.ext = m.value("ext").toString();
        e.isdir = m.value("isdir").toBool();
        e.size = m.value("size").toDouble();
        e.mtime = m.value("mtime").toDouble();
        m_all.append(e);
        if (matches(e))
            added.append(m_all.size() - 1);
    }
    if (!added.isEmpty()) {
        beginInsertRows(QModelIndex(), m_view.size(), m_view.size() + added.size() - 1);
        m_view += added;
        endInsertRows();
    }
    emit countChanged();
}

void FileModel::setFilter(const QString &pattern)
{
    QString p = pattern.trimmed();
    beginResetModel();
    m_filtered = !p.isEmpty();
    if (m_filtered)
        m_re = QRegExp("*" + p + "*", Qt::CaseInsensitive, QRegExp::Wildcard);
    m_view.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (matches(m_all.at(i)))
            m_view.append(i);
    endResetModel();
    emit countChanged();
}

QVariantMap FileModel::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_view.size())
        return m;
    const Entry &e = m_all.at(m_view.at(row));
    m.insert("name", e.name);
    m.insert("path", e.path);
    m.insert("isdir", e.isdir);
    m.insert("size", e.size);
    m.insert("mtime", e.mtime);
    m.insert("ext", e.ext);
    return m;
}

static bool viewable(const QString &ext)
{
    static const char *list[] = { "jpg", "jpeg", "png", "gif", "bmp", "tif", "tiff", "heic", "heif", "webp" };
    for (unsigned i = 0; i < sizeof(list) / sizeof(list[0]); ++i)
        if (ext == QLatin1String(list[i]))
            return true;
    return false;
}

QVariantMap FileModel::pictures(const QString &tappedPath) const
{
    QVariantList list;
    int index = 0;
    for (int r = 0; r < m_view.size(); ++r) {
        const Entry &e = m_all.at(m_view.at(r));
        if (e.isdir || !viewable(e.ext))
            continue;
        if (e.path == tappedPath)
            index = list.size();
        QVariantMap m;
        m.insert("name", e.name);
        m.insert("path", e.path);
        m.insert("size", e.size);
        m.insert("mtime", e.mtime);
        list.append(m);
    }
    QVariantMap out;
    out.insert("list", list);
    out.insert("index", index);
    return out;
}

// is there already a file or folder with this name (NAS names: case-insensitive)
bool FileModel::hasName(const QString &name) const
{
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all.at(i).name.compare(name, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}
