/*
 * MeeDS for Nokia N9 - client for the Synology File Station Web API.
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 *
 * API used (Synology File Station Official API):
 *   /webapi/query.cgi  SYNO.API.Info           where each API lives, versions
 *   SYNO.API.Auth      login (format=sid, otp_code, device token) / logout
 *   SYNO.FileStation.List   list_share, list
 *   SYNO.FileStation.Thumb  get (small/medium/large)
 *   SYNO.FileStation.Download download (mode=download)
 */
#include "nas.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QDateTime>
#include <QtCore/QProcess>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QCryptographicHash>
#include <QtGui/QDesktopServices>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QSslCertificate>
#include <QtScript/QScriptEngine>
#include <QtScript/QScriptValue>
#include <QtScript/QScriptValueIterator>
#include <sys/statvfs.h>

#include "contentaction/contentaction.h"

static const int API_TIMEOUT_MS = 20000;
static const int THUMB_TIMEOUT_MS = 30000;
static const int THUMBS_AT_ONCE = 2;
static const int PAGE = 200;


Nas::Nas(QObject *parent)
    : QObject(parent),
      m_settings(APP_NAME, APP_NAME),
      m_net(new QNetworkAccessManager(this)),
      m_busy(0), m_haveInfo(false), m_relogin(false), m_js(0),
      m_certAsked(false), m_thumbRunning(0), m_thumbGeneration(0),
      m_download(0), m_openAfter(false), m_downloadDone(0), m_downloadTotal(0),
      m_searchIndexed(false), m_searchGot(0), m_uploadOverwrite(false), m_upload(0), m_uploadDone(0), m_uploadTotal(0)
{
    connect(m_net, SIGNAL(sslErrors(QNetworkReply*,QList<QSslError>)),
            this, SLOT(sslErrors(QNetworkReply*,QList<QSslError>)));

    // keep the thumbnail cache under ~40 MB: drop the oldest files
    QDir dir(QDir::homePath() + "/.cache/" APP_NAME "/thumbs");
    QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Time);   // newest first
    qint64 total = 0;
    for (int i = 0; i < files.size(); ++i) {
        total += files.at(i).size();
        if (total > 40 * 1024 * 1024)
            QFile::remove(files.at(i).absoluteFilePath());
    }
}

Nas::~Nas()
{
    delete m_js;
}

// ---------------------------------------------------------------- settings

QVariant Nas::setting(const QString &key, const QVariant &def)
{
    return m_settings.value(key, def);
}

void Nas::setSetting(const QString &key, const QVariant &value)
{
    QString before = m_settings.value(key).toString();
    m_settings.setValue(key, value);
    m_settings.sync();
    QFile::setPermissions(m_settings.fileName(), QFile::ReadOwner | QFile::WriteOwner);
    // a different NAS or account: forget the session and where the APIs live
    if ((key == "host" || key == "port" || key == "https" || key == "user") && before != value.toString()) {
        m_haveInfo = false;
        m_paths.clear();
        m_versions.clear();
        if (!m_sid.isEmpty()) {
            m_sid.clear();
            emit loggedInChanged();
        }
    }
}

// The phone has no password safe for apps. The password is kept in the
// settings file (readable only by the owner), scrambled so that it is not
// readable at a glance. This is not encryption.
static QByteArray scramble(const QByteArray &in)
{
    static const char key[] = "MeeDS-N9-Harmattan";
    QByteArray out = in;
    for (int i = 0; i < out.size(); ++i)
        out[i] = out[i] ^ key[i % (sizeof(key) - 1)];
    return out;
}

QString Nas::password()
{
    if (!m_password.isEmpty())
        return m_password;
    QByteArray b = QByteArray::fromBase64(m_settings.value("secret").toByteArray());
    return QString::fromUtf8(scramble(b));
}

void Nas::setPassword(const QString &password, bool remember)
{
    m_password = password;
    if (password.isEmpty() || !remember)
        m_settings.remove("secret");
    else
        m_settings.setValue("secret", scramble(password.toUtf8()).toBase64());
    m_settings.sync();
    QFile::setPermissions(m_settings.fileName(), QFile::ReadOwner | QFile::WriteOwner);
}

QString Nas::deviceKey() const
{
    QString k = m_settings.value("host").toString() + "_" + m_settings.value("user").toString();
    return "device/" + QString::fromLatin1(QCryptographicHash::hash(k.toUtf8(), QCryptographicHash::Md5).toHex());
}

bool Nas::hasDeviceToken()
{
    return !m_settings.value(deviceKey()).toString().isEmpty();
}

void Nas::forgetDevice()
{
    m_settings.remove(deviceKey());
    m_settings.sync();
}

QString Nas::language() const
{
    QByteArray env = qgetenv("APP_LANG");
    if (!env.isEmpty())
        return QString::fromLatin1(env);
    QProcess p;
    p.start("/usr/bin/gconftool-2", QStringList() << "-g" << "/meegotouch/i18n/language");
    if (p.waitForFinished(2000)) {
        QString l = QString::fromLatin1(p.readAllStandardOutput()).trimmed();
        if (!l.isEmpty())
            return l;
    }
    return QString::fromLatin1(qgetenv("LANG"));
}

// ---------------------------------------------------------------- helpers

QString Nas::baseUrl() const
{
    bool https = m_settings.value("https", false).toBool();
    QString host = m_settings.value("host").toString().trimmed();
    // accept "http://host:5000/" typed into the address field
    if (host.startsWith("http://"))  host = host.mid(7);
    if (host.startsWith("https://")) host = host.mid(8);
    while (host.endsWith("/")) host.chop(1);
    QString port = m_settings.value("port").toString().trimmed();
    if (port.isEmpty())
        port = https ? "5001" : "5000";
    if (host.contains(":"))                // the user typed host:port
        return QString(https ? "https://" : "http://") + host;
    return QString(https ? "https://" : "http://") + host + ":" + port;
}

QString Nas::q(const QString &s)
{
    QString r = s;
    r.replace("\\", "\\\\");
    r.replace("\"", "\\\"");
    return "\"" + r + "\"";
}

QUrl Nas::apiUrl(const QString &api, int version, const QString &method, const Params &params, bool withSid) const
{
    QString path = m_paths.value(api, "entry.cgi");
    QUrl url(baseUrl() + "/webapi/" + path);
    url.addQueryItem("api", api);
    url.addQueryItem("version", QString::number(version));
    url.addQueryItem("method", method);
    for (int i = 0; i < params.size(); ++i)
        url.addQueryItem(params.at(i).first, params.at(i).second);
    if (withSid)
        url.addQueryItem("_sid", m_sid);
    return url;
}

QNetworkRequest Nas::request(const QUrl &url) const
{
    QNetworkRequest r(url);
    r.setRawHeader("User-Agent", "MeeDS/" APP_VERSION " (Nokia N9)");
    return r;
}

// a request that takes too long is aborted (Qt 4.7 has no request timeout)
void Nas::armTimeout(QNetworkReply *reply, int ms)
{
    QTimer *t = new QTimer(reply);
    t->setSingleShot(true);
    connect(t, SIGNAL(timeout()), this, SLOT(abortReply()));
    t->start(ms);
}

void Nas::abortReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender() ? sender()->parent() : 0);
    if (reply && !reply->isFinished())
        reply->abort();
}

void Nas::setBusy(int delta)
{
    bool before = m_busy > 0;
    m_busy += delta;
    if (m_busy < 0) m_busy = 0;
    if (before != (m_busy > 0))
        emit busyChanged();
}

QVariantMap Nas::parse(const QByteArray &json, bool *ok) const
{
    Nas *self = const_cast<Nas *>(this);
    if (!self->m_js)
        self->m_js = new QScriptEngine();
    QScriptValue parser = m_js->evaluate("JSON.parse");
    QScriptValue v;
    if (parser.isFunction())
        v = parser.call(QScriptValue(), QScriptValueList() << QScriptValue(m_js, QString::fromUtf8(json)));
    else
        v = m_js->evaluate("(" + QString::fromUtf8(json) + ")");
    if (m_js->hasUncaughtException() || !v.isObject()) {
        m_js->clearExceptions();
        *ok = false;
        return QVariantMap();
    }
    *ok = true;
    return v.toVariant().toMap();
}

QString Nas::netError(QNetworkReply *reply) const
{
    switch (reply->error()) {
    case QNetworkReply::ConnectionRefusedError: return "refused";
    case QNetworkReply::HostNotFoundError:      return "host";
    case QNetworkReply::OperationCanceledError: return "timeout";
    case QNetworkReply::SslHandshakeFailedError: return "ssl";
    case QNetworkReply::RemoteHostClosedError:  return "closed";
    case QNetworkReply::TimeoutError:           return "timeout";
    default: break;
    }
    int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status > 0)
        return "http " + QString::number(status);
    return "net " + QString::number((int)reply->error());
}

// message keys are English; QML translates them
QString Nas::errorText(int code, bool auth) const
{
    if (auth) {
        switch (code) {
        case 400: return "Wrong user name or password.";
        case 401: return "This account is disabled.";
        case 402: return "This account may not use File Station.";
        case 403: return "Enter the 6-digit code from your authenticator app.";
        case 404: return "The code is wrong. Try the current one.";
        case 406: return "The NAS requires 2-step verification for this account. Set it up in DSM first.";
        case 407: return "The NAS blocked this phone's address after failed logins.";
        case 408: case 409: case 410: return "The password has expired. Change it in DSM.";
        default: break;
        }
    }
    switch (code) {
    case 102: case 103: case 104: return "The NAS does not support this function.";
    case 105: case 407: return "No permission.";
    case 106: case 107: case 119: return "The session has ended. Log in again.";
    case 408: return "The file or folder does not exist any more.";
    case 414: return "A file or folder with this name already exists.";
    case 415: case 416: return "The NAS has no free space here.";
    case 418: case 419: case 420: return "This name is not allowed.";
    case 411: return "This folder is read-only.";
    case 1800: case 1801: case 1803: return "The upload was interrupted.";
    case 1804: return "The file is too big for this folder (FAT).";
    case 1805: return "A file or folder with this name already exists.";
    case 402: return "The NAS is busy. Try again.";
    default: break;
    }
    return "NAS error %1";
}

// ---------------------------------------------------------------- login

void Nas::login(const QString &otp)
{
    m_otp = otp.trimmed();
    m_certAsked = false;
    if (m_settings.value("host").toString().trimmed().isEmpty()) {
        emit loginDone(false, -1, "Enter the address of your NAS.");
        return;
    }
    if (!m_haveInfo) {
        QUrl url(baseUrl() + "/webapi/query.cgi");
        url.addQueryItem("api", "SYNO.API.Info");
        url.addQueryItem("version", "1");
        url.addQueryItem("method", "query");
        url.addQueryItem("query", "SYNO.API.Auth,SYNO.FileStation.List,SYNO.FileStation.Thumb,SYNO.FileStation.Download,SYNO.FileStation.Upload,SYNO.FileStation.Search,SYNO.Finder.FileIndexing.Search,SYNO.Finder.FileIndexing.Folder");
        QNetworkReply *reply = m_net->get(request(url));
        armTimeout(reply, API_TIMEOUT_MS);
        connect(reply, SIGNAL(finished()), this, SLOT(infoFinished()));
        setBusy(+1);
        return;
    }
    startLogin();
}

void Nas::infoFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    setBusy(-1);
    if (reply->error() != QNetworkReply::NoError) {
        if (reply->error() == QNetworkReply::SslHandshakeFailedError && m_certAsked) {
            m_certAsked = false;
            return;      // the certificate question is on the screen
        }
        m_relogin = false;
        m_waiting.clear();
        emit loginDone(false, -2, netError(reply));
        return;
    }
    bool ok = false;
    QVariantMap m = parse(reply->readAll(), &ok);
    if (!ok || !m.value("success").toBool()) {
        m_relogin = false;
        m_waiting.clear();
        emit loginDone(false, -3, "This address does not answer like a Synology NAS.");
        return;
    }
    QVariantMap data = m.value("data").toMap();
    QMapIterator<QString, QVariant> it(data);
    while (it.hasNext()) {
        it.next();
        QVariantMap a = it.value().toMap();
        m_paths.insert(it.key(), a.value("path").toString());
        m_versions.insert(it.key(), a.value("maxVersion").toInt());
    }
    m_haveInfo = true;
    startLogin();
}

void Nas::startLogin()
{
    int max = m_versions.value("SYNO.API.Auth", 3);
    int v = max >= 6 ? 6 : (max >= 3 ? 3 : max);
    QString did = m_settings.value(deviceKey()).toString();

    QUrl body;
    body.addQueryItem("api", "SYNO.API.Auth");
    body.addQueryItem("version", QString::number(v));
    body.addQueryItem("method", "login");
    body.addQueryItem("account", m_settings.value("user").toString());
    body.addQueryItem("passwd", password());
    body.addQueryItem("session", "FileStation");
    body.addQueryItem("format", "sid");
    if (!m_otp.isEmpty()) {
        body.addQueryItem("otp_code", m_otp);
        if (v >= 6) {
            body.addQueryItem("enable_device_token", "yes");
            body.addQueryItem("device_name", "Nokia N9 (MeeDS)");
        }
    } else if (!did.isEmpty() && v >= 6) {
        body.addQueryItem("device_name", "Nokia N9 (MeeDS)");
        body.addQueryItem("device_id", did);
    }
    // POST, so the password is not part of an address in any log
    QNetworkRequest r = request(QUrl(baseUrl() + "/webapi/" + m_paths.value("SYNO.API.Auth", "entry.cgi")));
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    QNetworkReply *reply = m_net->post(r, body.encodedQuery());
    reply->setProperty("withDevice", !did.isEmpty() && m_otp.isEmpty());
    armTimeout(reply, API_TIMEOUT_MS);
    connect(reply, SIGNAL(finished()), this, SLOT(loginFinished()));
    setBusy(+1);
}

void Nas::loginFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    setBusy(-1);
    bool wasRelogin = m_relogin;
    m_relogin = false;
    if (reply->error() != QNetworkReply::NoError) {
        m_waiting.clear();
        emit loginDone(false, -2, netError(reply));
        return;
    }
    bool ok = false;
    QVariantMap m = parse(reply->readAll(), &ok);
    if (!ok) {
        m_waiting.clear();
        emit loginDone(false, -3, "This address does not answer like a Synology NAS.");
        return;
    }
    if (!m.value("success").toBool()) {
        int code = m.value("error").toMap().value("code").toInt();
        // a remembered device that the NAS no longer trusts: ask for a code
        if (code == 403 && reply->property("withDevice").toBool())
            forgetDevice();
        m_waiting.clear();
        if (!m_sid.isEmpty()) {
            m_sid.clear();
            emit loggedInChanged();
        }
        emit loginDone(false, code, errorText(code, true));
        return;
    }
    QVariantMap data = m.value("data").toMap();
    m_sid = data.value("sid").toString();
    QString did = data.value("did").toString();
    if (!did.isEmpty()) {
        m_settings.setValue(deviceKey(), did);
        m_settings.sync();
    }
    m_otp.clear();
    emit loggedInChanged();
    if (!wasRelogin)
        emit loginDone(true, 0, QString());
    loadIndexFolders();
    QList<Call> again = m_waiting;
    m_waiting.clear();
    for (int i = 0; i < again.size(); ++i)
        send(again.at(i));
    nextThumb();
}

void Nas::logout()
{
    if (m_sid.isEmpty())
        return;
    Params p;
    p << qMakePair(QString("session"), QString("FileStation"));
    QNetworkReply *reply = m_net->get(request(apiUrl("SYNO.API.Auth", 1, "logout", p, true)));
    connect(reply, SIGNAL(finished()), reply, SLOT(deleteLater()));
    m_sid.clear();
    emit loggedInChanged();
}

void Nas::trustCertificate()
{
    if (m_pendingFingerprint.isEmpty())
        return;
    m_settings.setValue("certificate/" + QString::fromLatin1(QCryptographicHash::hash(baseUrl().toUtf8(), QCryptographicHash::Md5).toHex()),
                        m_pendingFingerprint);
    m_settings.sync();
    m_pendingFingerprint.clear();
}

void Nas::sslErrors(QNetworkReply *reply, const QList<QSslError> &errors)
{
    Q_UNUSED(errors);
    QSslCertificate cert = reply->sslConfiguration().peerCertificate();
    QByteArray hex = cert.digest(QCryptographicHash::Sha1).toHex().toUpper();
    QString fp;
    for (int i = 0; i < hex.size(); i += 2) {
        if (i) fp += ":";
        fp += QString::fromLatin1(hex.mid(i, 2));
    }
    QString key = "certificate/" + QString::fromLatin1(QCryptographicHash::hash(baseUrl().toUtf8(), QCryptographicHash::Md5).toHex());
    QString known = m_settings.value(key).toString();
    if (!fp.isEmpty() && fp == known) {
        reply->ignoreSslErrors();
        return;
    }
    // ask once per attempt; the request fails, the user decides, then logs in again
    if (m_pendingFingerprint != fp || !m_certAsked) {
        m_pendingFingerprint = fp;
        m_certAsked = true;
        emit certificateQuestion(fp, !known.isEmpty());
    }
}

// ---------------------------------------------------------------- listing

void Nas::send(const Call &call)
{
    if (m_sid.isEmpty()) {
        // not logged in yet (or the session ended): log in first, then send
        m_waiting << call;
        if (!m_relogin) {
            m_relogin = true;
            login(QString());
        }
        return;
    }
    QNetworkReply *reply = m_net->get(request(apiUrl(call.api, call.version, call.method, call.params, true)));
    armTimeout(reply, API_TIMEOUT_MS);
    m_calls.insert(reply, call);
    connect(reply, SIGNAL(finished()), this, SLOT(callFinished()));
    setBusy(+1);
}

void Nas::listShares()
{
    Call c;
    c.kind = "shares";
    c.offset = 0;
    c.api = "SYNO.FileStation.List";
    c.version = 2;
    c.method = "list_share";
    c.params << qMakePair(QString("sort_by"), QString("name"))
             << qMakePair(QString("additional"), QString("[\"time\"]"));
    send(c);
}

// one page of a folder: folders first (filetype "dir"), then files ("file").
// Big folders (thousands of entries) come in pages, so the phone stays responsive.
void Nas::listFolder(const QString &path, int offset, const QString &filetype, const QString &token)
{
    QString sortBy = m_settings.value("sortBy", "name").toString();
    bool desc = m_settings.value("sortDesc", false).toBool();
    Call c;
    c.kind = "list";
    c.api = "SYNO.FileStation.List";
    c.version = 2;
    c.method = "list";
    c.tag = path;
    c.token = token;
    c.offset = offset;
    c.params << qMakePair(QString("folder_path"), q(path))
             << qMakePair(QString("offset"), QString::number(offset))
             << qMakePair(QString("limit"), QString::number(PAGE))
             << qMakePair(QString("filetype"), q(filetype))
             << qMakePair(QString("sort_by"), q(sortBy))
             << qMakePair(QString("sort_direction"), q(desc ? "desc" : "asc"))
             << qMakePair(QString("additional"), QString("[\"size\",\"time\"]"));
    send(c);
}

static QVariantMap item(const QVariantMap &f)
{
    QVariantMap it;
    QString name = f.value("name").toString();
    it.insert("name", name);
    it.insert("path", f.value("path").toString());
    it.insert("isdir", f.value("isdir").toBool());
    QVariantMap add = f.value("additional").toMap();
    it.insert("size", add.value("size").toDouble());
    it.insert("mtime", add.value("time").toMap().value("mtime").toDouble());
    int dot = name.lastIndexOf('.');
    it.insert("ext", (dot > 0 && !f.value("isdir").toBool()) ? name.mid(dot + 1).toLower() : QString());
    return it;
}

void Nas::callFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    setBusy(-1);
    Call call = m_calls.take(reply);
    int error = 0;
    QVariantMap data;
    if (reply->error() != QNetworkReply::NoError) {
        error = -2;
        emit networkError(netError(reply));
    } else {
        bool ok = false;
        QVariantMap m = parse(reply->readAll(), &ok);
        if (!ok) {
            error = -3;
        } else if (!m.value("success").toBool()) {
            QVariantMap e = m.value("error").toMap();
            error = e.value("code").toInt();
            // rename, delete...: the reason is in "errors" (e.g. 414 name exists)
            QVariantList errs = e.value("errors").toList();
            if (!errs.isEmpty() && errs.first().toMap().value("code").toInt() > 0)
                error = errs.first().toMap().value("code").toInt();
            if (error == 106 || error == 107 || error == 119) {
                // the session ended (timeout, or the NAS restarted): log in again and repeat
                if (!m_sid.isEmpty()) {
                    m_sid.clear();
                    emit loggedInChanged();
                }
                send(call);
                return;
            }
        } else {
            data = m.value("data").toMap();
        }
    }
    QVariantList items;
    if (call.kind == "shares") {
        QVariantList shares = data.value("shares").toList();
        for (int i = 0; i < shares.size(); ++i) {
            QVariantMap it = item(shares.at(i).toMap());
            it.insert("isdir", true);
            items << it;
        }
        emit sharesListed(items, error);
    } else if (call.kind != "list") {
        handleOp(call, error, data);
    } else {
        QVariantList files = data.value("files").toList();
        for (int i = 0; i < files.size(); ++i)
            items << item(files.at(i).toMap());
        emit folderListed(call.tag, call.token, items, error, call.offset, data.value("total").toInt());
    }
}

// ---------------------------------------------------------------- thumbnails

QString Nas::thumbFile(const QString &path, double mtime, const QString &size) const
{
    QString k = m_settings.value("host").toString() + "|" + path + "|" + QString::number(mtime, 'f', 0) + "|" + size;
    return QDir::homePath() + "/.cache/" APP_NAME "/thumbs/"
           + QString::fromLatin1(QCryptographicHash::hash(k.toUtf8(), QCryptographicHash::Md5).toHex()) + ".jpg";
}

QString Nas::thumb(const QString &path, double mtime, const QString &size)
{
    QString file = thumbFile(path, mtime, size);
    if (QFile::exists(file))
        return QUrl::fromLocalFile(file).toString();
    if (m_thumbFailed.contains(file))
        return "-";
    if (!m_thumbWanted.contains(file)) {
        m_thumbWanted.insert(file);
        ThumbJob j;
        j.path = path;
        j.size = size;
        j.file = file;
        if (size == "large")
            m_thumbQueue.prepend(j);     // the picture on the screen comes first
        else
            m_thumbQueue.append(j);
        nextThumb();
    }
    return "";
}

void Nas::dropThumbQueue()
{
    for (int i = 0; i < m_thumbQueue.size(); ++i)
        m_thumbWanted.remove(m_thumbQueue.at(i).file);
    m_thumbQueue.clear();
}

void Nas::nextThumb()
{
    while (m_thumbRunning < THUMBS_AT_ONCE && !m_thumbQueue.isEmpty() && !m_sid.isEmpty()) {
        ThumbJob j = m_thumbQueue.takeFirst();
        Params p;
        p << qMakePair(QString("path"), q(j.path)) << qMakePair(QString("size"), j.size);
        QNetworkReply *reply = m_net->get(request(apiUrl("SYNO.FileStation.Thumb", 2, "get", p, true)));
        reply->setProperty("path", j.path);
        reply->setProperty("size", j.size);
        reply->setProperty("file", j.file);
        armTimeout(reply, THUMB_TIMEOUT_MS);
        connect(reply, SIGNAL(finished()), this, SLOT(thumbFinished()));
        ++m_thumbRunning;
    }
}

void Nas::thumbFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    --m_thumbRunning;
    QString file = reply->property("file").toString();
    m_thumbWanted.remove(file);
    QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
    QByteArray bytes = reply->readAll();
    if (reply->error() == QNetworkReply::NoError && type.startsWith("image/") && bytes.size() > 0) {
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile f(file + ".tmp");
        if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size()) {
            f.close();
            QFile::remove(file);
            f.rename(file);
            emit thumbReady(reply->property("path").toString(), reply->property("size").toString(),
                            QUrl::fromLocalFile(file).toString());
        }
    } else if (reply->error() != QNetworkReply::OperationCanceledError) {
        // no thumbnail for this file (not a picture, or the NAS has none): show the icon
        m_thumbFailed.insert(file);
        emit thumbReady(reply->property("path").toString(), reply->property("size").toString(), "-");
    }
    nextThumb();
}

// ---------------------------------------------------------------- downloads

QString Nas::downloadDir() const
{
    QString docs = QDir::homePath() + "/MyDocs";
    if (!QFileInfo(docs).isDir())
        docs = QDir::homePath();
    return docs + "/Downloads/MeeDS";
}

QString Nas::localCopy(const QString &path, double size)
{
    QString name = path.section('/', -1);
    QFileInfo fi(downloadDir() + "/" + name);
    if (fi.exists() && (double)fi.size() == size)
        return fi.absoluteFilePath();
    return QString();
}

double Nas::freeSpace()
{
    QString dir = downloadDir();
    while (!QFileInfo(dir).isDir() && dir.contains('/'))
        dir = dir.section('/', 0, -2);
    struct statvfs s;
    if (statvfs(QFile::encodeName(dir).constData(), &s) != 0)
        return -1;
    return (double)s.f_bavail * (double)s.f_frsize;
}

void Nas::download(const QString &path, double size, bool openAfter)
{
    if (m_download) {
        emit downloadFinished(QString(), false, openAfter, "Another file is being downloaded.");
        return;
    }
    QString name = path.section('/', -1);
    QString have = localCopy(path, size);
    if (!have.isEmpty()) {
        emit downloadFinished(have, true, openAfter, QString());
        return;
    }
    if (size >= 4294967295.0) {
        emit downloadFinished(QString(), false, openAfter, "Files of 4 GB or more do not fit on the phone's memory card format (FAT).");
        return;
    }
    double free = freeSpace();
    if (free >= 0 && size + 20.0 * 1024 * 1024 > free) {
        emit downloadFinished(QString(), false, openAfter, "Not enough free space on the phone.");
        return;
    }
    QDir().mkpath(downloadDir());
    // a different file with the same name is already there: keep both
    QString target = downloadDir() + "/" + name;
    if (QFile::exists(target)) {
        QString base = name, ext;
        int dot = name.lastIndexOf('.');
        if (dot > 0) { base = name.left(dot); ext = name.mid(dot); }
        for (int n = 2; QFile::exists(target); ++n)
            target = downloadDir() + "/" + base + " (" + QString::number(n) + ")" + ext;
    }
    m_downloadFile.setFileName(target + ".part");
    if (!m_downloadFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit downloadFinished(QString(), false, openAfter, "Cannot write to the phone's memory.");
        return;
    }
    Params p;
    p << qMakePair(QString("path"), "[" + q(path) + "]") << qMakePair(QString("mode"), QString("\"download\""));
    m_download = m_net->get(request(apiUrl("SYNO.FileStation.Download", 2, "download", p, true)));
    m_download->setReadBufferSize(256 * 1024);
    connect(m_download, SIGNAL(readyRead()), this, SLOT(downloadReadyRead()));
    connect(m_download, SIGNAL(finished()), this, SLOT(downloadFinishedSlot()));
    connect(m_download, SIGNAL(downloadProgress(qint64,qint64)), this, SLOT(downloadProgressSlot(qint64,qint64)));
    m_downloadName = name;
    m_downloadTarget = target;
    m_openAfter = openAfter;
    m_downloadDone = 0;
    m_downloadTotal = size;
    emit downloadChanged();
    emit downloadProgress();
}

void Nas::downloadReadyRead()
{
    if (m_download)
        m_downloadFile.write(m_download->readAll());
}

void Nas::downloadProgressSlot(qint64 done, qint64 total)
{
    m_downloadDone = done;
    if (total > 0)
        m_downloadTotal = total;
    emit downloadProgress();
}

void Nas::cancelDownload()
{
    if (m_download)
        m_download->abort();        // finished() follows and cleans up
}

void Nas::downloadFinishedSlot()
{
    QNetworkReply *reply = m_download;
    if (!reply)
        return;
    m_download = 0;
    reply->deleteLater();
    m_downloadFile.write(reply->readAll());
    qint64 written = m_downloadFile.size();
    m_downloadFile.close();
    QString part = m_downloadFile.fileName();
    QString error;
    if (reply->error() == QNetworkReply::OperationCanceledError) {
        error = "cancelled";
    } else if (reply->error() != QNetworkReply::NoError) {
        error = netError(reply);
    } else {
        QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        // the NAS answers an error with a short JSON text instead of the file
        if (written < 400 && (type.contains("json") || type.startsWith("text/plain"))) {
            QFile f(part);
            if (f.open(QIODevice::ReadOnly)) {
                bool ok = false;
                QVariantMap m = parse(f.readAll(), &ok);
                if (ok && m.contains("success") && !m.value("success").toBool()) {
                    int code = m.value("error").toMap().value("code").toInt();
                    error = errorText(code, false);
                    error.replace("%1", QString::number(code));
                }
            }
        }
    }
    if (!error.isEmpty()) {
        QFile::remove(part);
        emit downloadChanged();
        emit downloadFinished(QString(), false, m_openAfter, error);
        return;
    }
    QFile::rename(part, m_downloadTarget);
    emit downloadChanged();
    emit downloadFinished(m_downloadTarget, true, m_openAfter, QString());
}

// ---------------------------------------------------------------- opening

static QString mimeFor(const QString &ext)
{
    static const char *map[][2] = {
        {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"png", "image/png"}, {"gif", "image/gif"},
        {"bmp", "image/bmp"}, {"tif", "image/tiff"}, {"tiff", "image/tiff"},
        {"mp3", "audio/mpeg"}, {"m4a", "audio/mp4"}, {"aac", "audio/aac"}, {"ogg", "audio/ogg"},
        {"oga", "audio/ogg"}, {"flac", "audio/flac"}, {"wav", "audio/x-wav"}, {"wma", "audio/x-ms-wma"},
        {"amr", "audio/amr"},
        {"mp4", "video/mp4"}, {"m4v", "video/mp4"}, {"3gp", "video/3gpp"}, {"avi", "video/x-msvideo"},
        {"mkv", "video/x-matroska"}, {"wmv", "video/x-ms-wmv"}, {"mov", "video/quicktime"},
        {"pdf", "application/pdf"}, {"txt", "text/plain"},
        {"doc", "application/msword"}, {"docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
        {"xls", "application/vnd.ms-excel"}, {"xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
        {"ppt", "application/vnd.ms-powerpoint"}, {"pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation"},
        {"odt", "application/vnd.oasis.opendocument.text"}, {"ods", "application/vnd.oasis.opendocument.spreadsheet"},
        {"odp", "application/vnd.oasis.opendocument.presentation"},
        {"html", "text/html"}, {"htm", "text/html"}, {"vcf", "text/x-vcard"}, {"ics", "text/calendar"},
        {"deb", "application/x-debian-package"}
    };
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (ext == QLatin1String(map[i][0]))
            return QString::fromLatin1(map[i][1]);
    return QString();
}

bool Nas::openFile(const QString &localPath)
{
    QFileInfo fi(localPath);
    if (!fi.exists())
        return false;
    QUrl url = QUrl::fromLocalFile(fi.absoluteFilePath());
    QString mime = mimeFor(fi.suffix().toLower());
    ContentAction::Action a;
    if (!mime.isEmpty())
        a = ContentAction::Action::defaultActionForFile(url, mime);
    if (!a.isValid())
        a = ContentAction::Action::defaultActionForFile(url);
    if (a.isValid()) {
        a.trigger();
        return true;
    }
    return QDesktopServices::openUrl(url);
}
