/*
 * MeeDS for Nokia N9 - changes on the NAS, search and uploads (0.2).
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 *
 * APIs: SYNO.FileStation.CreateFolder / Rename / Delete (start + status),
 *       SYNO.FileStation.Search (start + list + stop + clean),
 *       SYNO.Finder.FileIndexing.Search (Universal Search index, used by DSM's own search),
 *       SYNO.FileStation.Upload (multipart/form-data, RFC 1867).
 */
#include "nas.h"

#include <QtCore/QDir>
#include <QtCore/QDateTime>
#include <cstring>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtCore/QCryptographicHash>
#include <QtCore/QStringList>
#include <QtNetwork/QNetworkRequest>

static const int SEARCH_PAGE = 200;
static const int SEARCH_MAX = 2000;     // enough to scroll through on a phone

// ---------------------------------------------------------------- simple changes

void Nas::fire(const QString &api, int version, const QString &method, const Params &params)
{
    if (m_sid.isEmpty())
        return;
    QNetworkReply *reply = m_net->get(request(apiUrl(api, version, method, params, true)));
    connect(reply, SIGNAL(finished()), reply, SLOT(deleteLater()));
}

void Nas::createFolder(const QString &parent, const QString &name)
{
    Call c;
    c.kind = "mkdir";
    c.api = "SYNO.FileStation.CreateFolder";
    c.version = 2;
    c.method = "create";
    c.offset = 0;
    c.tag = parent + "/" + name;
    c.params << qMakePair(QString("folder_path"), "[" + q(parent) + "]")
             << qMakePair(QString("name"), "[" + q(name) + "]")
             << qMakePair(QString("force_parent"), QString("false"));
    send(c);
}

void Nas::rename(const QString &path, const QString &name)
{
    Call c;
    c.kind = "rename";
    c.api = "SYNO.FileStation.Rename";
    c.version = 2;
    c.method = "rename";
    c.offset = 0;
    c.tag = path;
    c.params << qMakePair(QString("path"), "[" + q(path) + "]")
             << qMakePair(QString("name"), "[" + q(name) + "]");
    send(c);
}

void Nas::remove(const QString &path)
{
    Call c;
    c.kind = "delstart";
    c.api = "SYNO.FileStation.Delete";
    c.version = 2;
    c.method = "start";
    c.offset = 0;
    c.tag = path;
    c.params << qMakePair(QString("path"), "[" + q(path) + "]")
             << qMakePair(QString("recursive"), QString("true"))
             << qMakePair(QString("accurate_progress"), QString("false"));
    send(c);
}

void Nas::pollDelete()
{
    if (m_deleteTask.isEmpty())
        return;
    Call c;
    c.kind = "delstatus";
    c.api = "SYNO.FileStation.Delete";
    c.version = 2;
    c.method = "status";
    c.offset = 0;
    c.tag = m_deletePath;
    c.params << qMakePair(QString("taskid"), q(m_deleteTask));
    send(c);
}

// ---------------------------------------------------------------- search

void Nas::search(const QString &folder, const QString &pattern, bool indexed, const QString &token)
{
    stopSearch();
    m_searchToken = token;
    m_searchPattern = pattern.trimmed();
    m_searchFolder = folder;
    // the index only where it really covers the folder (often just a few
    // folders are indexed); otherwise File Station searches on the NAS
    m_searchIndexed = indexed && !folder.isEmpty() && indexCovers(folder);
    m_searchGot = 0;
    if (m_searchIndexed) {
        pollSearch();
        return;
    }
    if (!folder.isEmpty()) {
        startSearch(QStringList() << folder);
        return;
    }
    // the whole NAS: all shared folders first
    Call c;
    c.kind = "searchshares";
    c.api = "SYNO.FileStation.List";
    c.version = 2;
    c.method = "list_share";
    c.offset = 0;
    c.token = token;
    c.tag = indexed ? "indexed" : "";
    send(c);
}

static void collectPaths(const QVariant &v, QStringList &out)
{
    if (v.type() == QVariant::Map) {
        QVariantMap m = v.toMap();
        for (QVariantMap::const_iterator it = m.constBegin(); it != m.constEnd(); ++it)
            collectPaths(it.value(), out);
    } else if (v.type() == QVariant::List) {
        QVariantList l = v.toList();
        for (int i = 0; i < l.size(); ++i)
            collectPaths(l.at(i), out);
    } else if (v.type() == QVariant::String) {
        QString p = v.toString();
        if (!p.startsWith('/'))
            return;
        if (p.startsWith("/volume")) {
            int s = p.indexOf('/', 1);
            p = s > 0 ? p.mid(s) : QString();
        }
        while (p.endsWith('/') && p.size() > 1)
            p.chop(1);
        if (p.size() > 1 && !out.contains(p))
            out << p;
    }
}

void Nas::loadIndexFolders()
{
    m_indexFolders.clear();
    if (!hasIndex() || !m_versions.contains("SYNO.Finder.FileIndexing.Folder"))
        return;
    Call c;
    c.kind = "indexfolders";
    c.api = "SYNO.Finder.FileIndexing.Folder";
    c.version = 1;
    c.method = "list";
    c.offset = 0;
    send(c);
}

bool Nas::indexCovers(const QString &folder) const
{
    for (int i = 0; i < m_indexFolders.size(); ++i) {
        const QString &f = m_indexFolders.at(i);
        if (folder == f || folder.startsWith(f + "/"))
            return true;
    }
    return false;
}

void Nas::startSearch(const QStringList &folders)
{
    QStringList quoted;
    for (int i = 0; i < folders.size(); ++i)
        quoted << q(folders.at(i));
    Call c;
    c.kind = "searchstart";
    c.api = "SYNO.FileStation.Search";
    c.version = 2;
    c.method = "start";
    c.offset = 0;
    c.token = m_searchToken;
    c.params << qMakePair(QString("folder_path"), "[" + quoted.join(",") + "]")
             << qMakePair(QString("recursive"), QString("true"))
             << qMakePair(QString("pattern"), q(m_searchPattern))
             << qMakePair(QString("filetype"), q("all"));
    send(c);
}

void Nas::pollSearch()
{
    Call c;
    c.token = m_searchToken;
    c.offset = m_searchGot;
    if (m_searchIndexed) {
        // the index answers at once, page by page (from/size)
        c.kind = "indexsearch";
        c.api = "SYNO.Finder.FileIndexing.Search";
        c.version = 1;
        c.method = "search";
        c.params << qMakePair(QString("query_serial"), QString("1"))
                 << qMakePair(QString("indice"), QString("[]"))
                 << qMakePair(QString("keyword"), q(m_searchPattern))
                 << qMakePair(QString("orig_keyword"), q(m_searchPattern))
                 << qMakePair(QString("criteria_list"), QString("[]"))
                 << qMakePair(QString("from"), QString::number(m_searchGot))
                 << qMakePair(QString("size"), QString::number(SEARCH_PAGE))
                 << qMakePair(QString("file_type"), q(""))
                 << qMakePair(QString("fields"), QString("[\"SYNOMDSharePath\",\"SYNOMDFSName\",\"SYNOMDFSSize\",\"SYNOMDIsDir\",\"SYNOMDContentModificationDate\"]"))
                 << qMakePair(QString("search_weight_list"), QString("[{\"field\":\"SYNOMDSearchFileName\",\"weight\":1,\"trailing_wildcard\":true}]"))
                 << qMakePair(QString("sorter_field"), q("relevance"))
                 << qMakePair(QString("sorter_direction"), q("asc"))
                 << qMakePair(QString("sorter_use_nature_sort"), QString("false"))
                 << qMakePair(QString("sorter_show_directory_first"), QString("true"));
    } else {
        if (m_searchTask.isEmpty())
            return;
        c.kind = "searchlist";
        c.api = "SYNO.FileStation.Search";
        c.version = 2;
        c.method = "list";
        c.params << qMakePair(QString("taskid"), q(m_searchTask))
                 << qMakePair(QString("offset"), QString::number(m_searchGot))
                 << qMakePair(QString("limit"), QString::number(SEARCH_PAGE))
                 << qMakePair(QString("additional"), QString("[\"size\",\"time\"]"));
    }
    send(c);
}

QString Nas::errorMessage(int code) const
{
    QString t = errorText(code, false);
    t.replace("%1", QString::number(code));
    return t;
}

void Nas::stopSearch()
{
    if (!m_searchTask.isEmpty()) {
        Params p;
        p << qMakePair(QString("taskid"), q(m_searchTask));
        fire("SYNO.FileStation.Search", 2, "stop", p);
        fire("SYNO.FileStation.Search", 2, "clean", p);
    }
    m_searchTask.clear();
    m_searchToken.clear();
}

static QVariantMap fileItem(const QString &path, const QString &name, bool isdir, double size, double mtime)
{
    QVariantMap it;
    it.insert("name", name);
    it.insert("path", path);
    it.insert("isdir", isdir);
    it.insert("size", size);
    it.insert("mtime", mtime);
    int dot = name.lastIndexOf('.');
    it.insert("ext", (dot > 0 && !isdir) ? name.mid(dot + 1).toLower() : QString());
    return it;
}

// ---------------------------------------------------------------- answers

void Nas::handleOp(const Call &call, int error, const QVariantMap &data)
{
    QString text;
    if (error != 0) {
        text = errorText(error, false);
        text.replace("%1", QString::number(error));
    }
    if (call.kind == "mkdir" || call.kind == "rename") {
        emit actionDone(call.kind, error == 0, text, call.tag);
    } else if (call.kind == "delstart") {
        if (error != 0) {
            emit actionDone("delete", false, text, call.tag);
            return;
        }
        m_deleteTask = data.value("taskid").toString();
        m_deletePath = call.tag;
        QTimer::singleShot(700, this, SLOT(pollDelete()));
    } else if (call.kind == "delstatus") {
        if (call.tag != m_deletePath)
            return;
        if (error != 0) {
            m_deleteTask.clear();
            emit actionDone("delete", false, text, call.tag);
        } else if (data.value("finished").toBool()) {
            m_deleteTask.clear();
            emit actionDone("delete", true, QString(), call.tag);
        } else {
            QTimer::singleShot(1000, this, SLOT(pollDelete()));
        }
    } else if (call.kind == "searchshares") {
        if (call.token != m_searchToken)
            return;
        if (error != 0) {
            emit searchResults(call.token, QVariantList(), true, 0, error, false);
            return;
        }
        QStringList folders;
        QVariantList shares = data.value("shares").toList();
        for (int i = 0; i < shares.size(); ++i)
            folders << shares.at(i).toMap().value("path").toString();
        bool all = !folders.isEmpty();
        for (int i = 0; i < folders.size() && all; ++i)
            all = indexCovers(folders.at(i));
        if (folders.isEmpty()) {
            emit searchResults(call.token, QVariantList(), true, 0, 0, false);
        } else if (all && call.tag == "indexed") {
            m_searchIndexed = true;
            pollSearch();
        } else {
            startSearch(folders);
        }
    } else if (call.kind == "indexfolders") {
        // DSM does not document this answer: take every string that looks like
        // a path, wherever it is; "/volume1/photo/x" -> "/photo/x"
        m_indexFolders.clear();
        if (error == 0)
            collectPaths(data, m_indexFolders);
    } else if (call.kind == "searchstart") {
        if (call.token != m_searchToken)
            return;
        if (error != 0) {
            emit searchResults(call.token, QVariantList(), true, 0, error, false);
            return;
        }
        m_searchTask = data.value("taskid").toString();
        QTimer::singleShot(1000, this, SLOT(pollSearch()));
    } else if (call.kind == "searchlist") {
        if (call.token != m_searchToken)
            return;
        if (error != 0) {
            emit searchResults(call.token, QVariantList(), true, m_searchGot, error, false);
            return;
        }
        QVariantList files = data.value("files").toList();
        QVariantList items;
        for (int i = 0; i < files.size(); ++i) {
            QVariantMap f = files.at(i).toMap();
            QVariantMap add = f.value("additional").toMap();
            items << fileItem(f.value("path").toString(), f.value("name").toString(), f.value("isdir").toBool(),
                              add.value("size").toDouble(), add.value("time").toMap().value("mtime").toDouble());
        }
        m_searchGot += items.size();
        int total = data.value("total").toInt();
        bool finished = data.value("finished").toBool();
        bool done = (finished && m_searchGot >= total) || m_searchGot >= SEARCH_MAX;
        emit searchResults(call.token, items, done, total, 0, false);
        if (done) {
            stopSearch();
            m_searchToken = call.token;      // keep answering nothing more, but stay "current"
        } else {
            // more already waiting: ask at once; otherwise give the NAS a moment
            QTimer::singleShot(m_searchGot < total ? 50 : 1200, this, SLOT(pollSearch()));
        }
    } else if (call.kind == "indexsearch") {
        if (call.token != m_searchToken)
            return;
        if (error != 0) {
            emit searchResults(call.token, QVariantList(), true, 0, error, true);
            return;
        }
        QVariantList hits = data.value("hits").toList();
        QVariantList items;
        QString prefix = m_searchFolder.isEmpty() ? QString() : m_searchFolder + "/";
        for (int i = 0; i < hits.size(); ++i) {
            QVariantMap h = hits.at(i).toMap();
            QString path = h.value("SYNOMDSharePath").toString();
            if (!prefix.isEmpty() && !path.startsWith(prefix))
                continue;
            QString name = h.value("SYNOMDFSName").toString();
            if (name.isEmpty())
                name = path.section('/', -1);
            items << fileItem(path, name, h.value("SYNOMDIsDir").toString() == "y",
                              h.value("SYNOMDFSSize").toDouble(), h.value("SYNOMDContentModificationDate").toDouble());
        }
        m_searchGot += hits.size();
        int total = data.value("total").toInt();
        bool done = hits.isEmpty() || m_searchGot >= total || m_searchGot >= SEARCH_MAX;
        // hits outside the folder were dropped, so the index total says nothing here
        emit searchResults(call.token, items, done, prefix.isEmpty() ? total : 0, 0, true);
        if (!done)
            QTimer::singleShot(50, this, SLOT(pollSearch()));
    }
}

// ---------------------------------------------------------------- uploads

// multipart/form-data body read straight from the file: head + file + tail,
// so a big video never has to fit in the phone's memory
class MultipartDevice : public QIODevice
{
public:
    MultipartDevice(const QByteArray &head, const QString &file, const QByteArray &tail, QObject *parent)
        : QIODevice(parent), m_head(head), m_tail(tail), m_file(file) {}
    bool openAll()
    {
        if (!m_file.open(QIODevice::ReadOnly))
            return false;
        return open(QIODevice::ReadOnly);
    }
    qint64 size() const { return m_head.size() + m_file.size() + m_tail.size(); }
    bool isSequential() const { return false; }
    void close() { m_file.close(); QIODevice::close(); }
protected:
    qint64 readData(char *data, qint64 max)
    {
        qint64 p = pos(), done = 0;
        qint64 h = m_head.size(), f = m_file.size(), t = m_tail.size();
        while (done < max) {
            qint64 at = p + done;
            qint64 n = 0;
            if (at < h) {
                n = qMin(max - done, h - at);
                memcpy(data + done, m_head.constData() + at, n);
            } else if (at < h + f) {
                if (!m_file.seek(at - h))
                    return done ? done : -1;
                n = m_file.read(data + done, qMin(max - done, h + f - at));
                if (n <= 0)
                    return done ? done : -1;
            } else if (at < h + f + t) {
                n = qMin(max - done, h + f + t - at);
                memcpy(data + done, m_tail.constData() + (at - h - f), n);
            } else {
                break;
            }
            done += n;
        }
        return done;
    }
    qint64 writeData(const char *, qint64) { return -1; }
private:
    QByteArray m_head, m_tail;
    QFile m_file;
};

static QByteArray part(const QByteArray &boundary, const QByteArray &name, const QByteArray &value)
{
    return "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n" + value + "\r\n";
}

void Nas::upload(const QStringList &localPaths, const QString &folder, bool overwrite)
{
    if (m_upload || !m_uploadQueue.isEmpty()) {
        emit uploadFinished(folder, QString(), false, "Another upload is running.", true);
        return;
    }
    m_uploadQueue = localPaths;
    m_uploadFolder = folder;
    m_uploadOverwrite = overwrite;
    nextUpload();
}

void Nas::nextUpload()
{
    if (m_uploadQueue.isEmpty() || m_upload)
        return;
    if (m_sid.isEmpty()) {
        // log in again, then go on (uploads are not sent again automatically)
        emit uploadFinished(m_uploadFolder, QString(), false, "The session has ended. Log in again.", true);
        m_uploadQueue.clear();
        emit uploadChanged();
        return;
    }
    QString local = m_uploadQueue.takeFirst();
    QFileInfo fi(local);
    QByteArray boundary = "MeeDS" + QCryptographicHash::hash(local.toUtf8() + QByteArray::number(qrand()), QCryptographicHash::Md5).toHex();
    QByteArray fname = fi.fileName().toUtf8();
    fname.replace('"', '\'');
    QByteArray head = part(boundary, "path", m_uploadFolder.toUtf8())
                      + part(boundary, "create_parents", "false")
                      + part(boundary, "overwrite", m_uploadOverwrite ? "true" : "false")
                      + part(boundary, "mtime", QByteArray::number(fi.lastModified().toMSecsSinceEpoch()))
                      + "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"" + fname
                      + "\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    QByteArray tail = "\r\n--" + boundary + "--\r\n";
    MultipartDevice *body = new MultipartDevice(head, local, tail, this);
    if (!body->openAll()) {
        delete body;
        emit uploadFinished(m_uploadFolder, fi.fileName(), false, "Cannot read this file.", m_uploadQueue.isEmpty());
        nextUpload();
        emit uploadChanged();
        return;
    }
    int max = m_versions.value("SYNO.FileStation.Upload", 2);
    QUrl url = apiUrl("SYNO.FileStation.Upload", max >= 2 ? 2 : max, "upload", Params(), true);
    QNetworkRequest r = request(url);
    r.setHeader(QNetworkRequest::ContentTypeHeader, QByteArray("multipart/form-data; boundary=") + boundary);
    r.setHeader(QNetworkRequest::ContentLengthHeader, body->size());
    m_upload = m_net->post(r, body);
    body->setParent(m_upload);
    m_upload->setProperty("name", fi.fileName());
    connect(m_upload, SIGNAL(uploadProgress(qint64,qint64)), this, SLOT(uploadProgressSlot(qint64,qint64)));
    connect(m_upload, SIGNAL(finished()), this, SLOT(uploadFinishedSlot()));
    m_uploadName = fi.fileName();
    m_uploadDone = 0;
    m_uploadTotal = fi.size();
    emit uploadChanged();
    emit uploadProgress();
}

void Nas::uploadProgressSlot(qint64 done, qint64 total)
{
    Q_UNUSED(total);
    m_uploadDone = qMin((double)done, m_uploadTotal);
    emit uploadProgress();
}

void Nas::cancelUpload()
{
    m_uploadQueue.clear();
    if (m_upload)
        m_upload->abort();
    emit uploadChanged();
}

void Nas::uploadFinishedSlot()
{
    QNetworkReply *reply = m_upload;
    if (!reply)
        return;
    m_upload = 0;
    reply->deleteLater();
    QString name = reply->property("name").toString();
    QString error;
    if (reply->error() == QNetworkReply::OperationCanceledError) {
        error = "cancelled";
    } else if (reply->error() != QNetworkReply::NoError) {
        error = netError(reply);
    } else {
        bool ok = false;
        QVariantMap m = parse(reply->readAll(), &ok);
        if (!ok) {
            error = "This address does not answer like a Synology NAS.";
        } else if (!m.value("success").toBool()) {
            int code = m.value("error").toMap().value("code").toInt();
            error = errorText(code, false);
            error.replace("%1", QString::number(code));
            if ((code == 1805 || code == 414) && !m_uploadOverwrite)
                error = "skipped";
        } else if (m.value("data").toMap().value("skip").toBool()
                   || m.value("data").toMap().value("blSkip").toBool()) {
            error = "skipped";          // the user chose to keep the file on the NAS
        }
    }
    bool last = m_uploadQueue.isEmpty() || error == "cancelled";
    if (error == "cancelled")
        m_uploadQueue.clear();
    emit uploadFinished(m_uploadFolder, name, error.isEmpty(), error, last);
    emit uploadChanged();
    nextUpload();
}

// ---------------------------------------------------------------- files on the phone

QString Nas::localRoot() const
{
    QString docs = QDir::homePath() + "/MyDocs";
    return QFileInfo(docs).isDir() ? docs : QDir::homePath();
}

QVariantList Nas::localList(const QString &dir)
{
    QDir d(dir.isEmpty() ? localRoot() : dir);
    QVariantList out;
    QFileInfoList dirs = d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (int i = 0; i < dirs.size(); ++i)
        out << fileItem(dirs.at(i).absoluteFilePath(), dirs.at(i).fileName(), true, 0,
                        dirs.at(i).lastModified().toTime_t());
    QFileInfoList files = d.entryInfoList(QDir::Files, QDir::Time);     // newest first (photos)
    for (int i = 0; i < files.size(); ++i)
        out << fileItem(files.at(i).absoluteFilePath(), files.at(i).fileName(), false, files.at(i).size(),
                        files.at(i).lastModified().toTime_t());
    return out;
}

// the phone's own thumbnail of a picture or video (made by the Gallery / tracker)
QString Nas::localThumb(const QString &path)
{
    QByteArray uri = QUrl::fromLocalFile(path).toEncoded();
    QString md5 = QString::fromLatin1(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex());
    static const char *flavors[] = { "grid", "normal", "cropped", "screen" };
    for (unsigned i = 0; i < sizeof(flavors) / sizeof(flavors[0]); ++i) {
        QString base = QDir::homePath() + "/.thumbnails/" + flavors[i] + "/" + md5;
        if (QFile::exists(base + ".jpeg")) return QUrl::fromLocalFile(base + ".jpeg").toString();
        if (QFile::exists(base + ".png")) return QUrl::fromLocalFile(base + ".png").toString();
    }
    return QString();
}
