/*
 * MeeDS for Nokia N9 - the files of one folder, for QML lists.
 * Kept in C++ so folders with thousands of entries stay fast: items are
 * added page by page and filtered here, not in JavaScript.
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 */
#ifndef MEEDS_FILEMODEL_H
#define MEEDS_FILEMODEL_H

#include <QtCore/QAbstractListModel>
#include <QtCore/QVariant>
#include <QtCore/QRegExp>
#include <QtCore/QList>

class FileModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int loaded READ loaded NOTIFY countChanged)
public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, IsDirRole, SizeRole, MtimeRole, ExtRole };
    explicit FileModel(QObject *parent = 0);

    int rowCount(const QModelIndex &parent = QModelIndex()) const;
    QVariant data(const QModelIndex &index, int role) const;
    int count() const { return m_view.size(); }
    int loaded() const { return m_all.size(); }

    Q_INVOKABLE void clear();
    Q_INVOKABLE void append(const QVariantList &items);
    Q_INVOKABLE bool hasName(const QString &name) const;
    // * = any text, ? = one character, found anywhere in the name, case ignored
    Q_INVOKABLE void setFilter(const QString &pattern);
    Q_INVOKABLE QVariantMap get(int row) const;
    // pictures shown in the viewer: {"list": [...], "index": n}
    Q_INVOKABLE QVariantMap pictures(const QString &tappedPath) const;

signals:
    void countChanged();

private:
    struct Entry { QString name, path, ext; bool isdir; double size, mtime; };
    bool matches(const Entry &e) const;
    QList<Entry> m_all;
    QList<int> m_view;          // rows of m_all that pass the filter
    QRegExp m_re;
    bool m_filtered;
};

#endif
