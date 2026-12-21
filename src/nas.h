/*
 * MeeDS for Nokia N9 - client for the Synology File Station Web API.
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 */
#ifndef MEEDS_NAS_H
#define MEEDS_NAS_H

#include <QtCore/QObject>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include <QtCore/QSettings>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QSslError>

class QScriptEngine;

typedef QList<QPair<QString, QString> > Params;

// one API call that may have to be sent again after a new login
struct Call {
    QString kind;       // "shares", "list"
    QString api;
    int version;
    QString method;
    Params params;
    QString tag;        // folder path for "list"
    QString token;      // echoed back, so a page ignores old answers
    int offset;
};

class Nas : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString language READ language CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString downloadDir READ downloadDir CONSTANT)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadName READ downloadName NOTIFY downloadChanged)
    Q_PROPERTY(double downloadDone READ downloadDoneBytes NOTIFY downloadProgress)
    Q_PROPERTY(double downloadTotal READ downloadTotal NOTIFY downloadProgress)
    Q_PROPERTY(bool uploading READ uploading NOTIFY uploadChanged)
    Q_PROPERTY(QString uploadName READ uploadName NOTIFY uploadChanged)
    Q_PROPERTY(int uploadLeft READ uploadLeft NOTIFY uploadChanged)
    Q_PROPERTY(double uploadDone READ uploadDoneBytes NOTIFY uploadProgress)
    Q_PROPERTY(double uploadTotal READ uploadTotal NOTIFY uploadProgress)
    Q_PROPERTY(QString localRoot READ localRoot CONSTANT)

public:
    explicit Nas(QObject *parent = 0);
    ~Nas();

    bool busy() const { return m_busy > 0; }
    bool loggedIn() const { return !m_sid.isEmpty(); }
    QString language() const;
    QString version() const { return QString(APP_VERSION); }
    QString downloadDir() const;
    bool downloading() const { return m_download != 0; }
    QString downloadName() const { return m_downloadName; }
    double downloadDoneBytes() const { return m_downloadDone; }
    double downloadTotal() const { return m_downloadTotal; }
    bool uploading() const { return m_upload != 0; }
    QString uploadName() const { return m_uploadName; }
    int uploadLeft() const { return m_uploadQueue.size(); }
    double uploadDoneBytes() const { return m_uploadDone; }
    double uploadTotal() const { return m_uploadTotal; }
    QString localRoot() const;

    // settings (address, port, account...) kept in ~/.config/meeds-n9/meeds-n9.conf
    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &def);
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE QString password();
    Q_INVOKABLE void setPassword(const QString &password, bool remember);
    Q_INVOKABLE void forgetDevice();
    Q_INVOKABLE bool hasDeviceToken();

    // session
    Q_INVOKABLE void login(const QString &otp);
    Q_INVOKABLE void logout();
    Q_INVOKABLE void trustCertificate();

    // browsing
    Q_INVOKABLE void listShares();
    Q_INVOKABLE void listFolder(const QString &path, int offset, const QString &filetype, const QString &token);
    // file:// address of a cached thumbnail, or "" (then it is fetched and thumbReady follows)
    Q_INVOKABLE QString thumb(const QString &path, double mtime, const QString &size);
    Q_INVOKABLE void dropThumbQueue();

    // files on the phone
    Q_INVOKABLE QString localCopy(const QString &path, double size);
    Q_INVOKABLE void download(const QString &path, double size, bool openAfter);
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE bool openFile(const QString &localPath);
    Q_INVOKABLE double freeSpace();

    // changes on the NAS (0.2); the result comes in actionDone
    Q_INVOKABLE void createFolder(const QString &parent, const QString &name);
    Q_INVOKABLE void rename(const QString &path, const QString &name);
    Q_INVOKABLE void remove(const QString &path);
    // search in a folder and its sub-folders; folder "" = all shared folders
    // indexed=true uses the Universal Search index (instant), false walks the folders (File Station)
    Q_INVOKABLE void search(const QString &folder, const QString &pattern, bool indexed, const QString &token);
    Q_INVOKABLE bool hasIndex() const { return m_versions.contains("SYNO.Finder.FileIndexing.Search"); }
    Q_INVOKABLE bool indexCovers(const QString &folder) const;
    Q_INVOKABLE void stopSearch();
    Q_INVOKABLE QString errorMessage(int code) const;
    // send files from the phone, one after another
    Q_INVOKABLE void upload(const QStringList &localPaths, const QString &folder, bool overwrite);
    Q_INVOKABLE void cancelUpload();
    // files on the phone, for the upload chooser
    Q_INVOKABLE QVariantList localList(const QString &dir);
    Q_INVOKABLE QString localThumb(const QString &path);

signals:
    void busyChanged();
    void loggedInChanged();
    void loginDone(bool ok, int code, const QString &message);
    void sharesListed(const QVariantList &items, int error);
    void folderListed(const QString &path, const QString &token, const QVariantList &items, int error, int offset, int total);
    void thumbReady(const QString &path, const QString &size, const QString &url);
    void downloadChanged();
    void downloadProgress();
    void downloadFinished(const QString &localPath, bool ok, bool openAfter, const QString &error);
    void certificateQuestion(const QString &fingerprint, bool changed);
    void networkError(const QString &message);
    void actionDone(const QString &kind, bool ok, const QString &error, const QString &path);
    void searchResults(const QString &token, const QVariantList &items, bool finished, int total, int error, bool indexed);
    void uploadChanged();
    void uploadProgress();
    void uploadFinished(const QString &folder, const QString &name, bool ok, const QString &error, bool last);

private slots:
    void infoFinished();
    void loginFinished();
    void callFinished();
    void thumbFinished();
    void downloadReadyRead();
    void downloadFinishedSlot();
    void downloadProgressSlot(qint64 done, qint64 total);
    void sslErrors(QNetworkReply *reply, const QList<QSslError> &errors);
    void abortReply();
    void pollDelete();
    void pollSearch();
    void uploadProgressSlot(qint64 done, qint64 total);
    void uploadFinishedSlot();

private:
    QString baseUrl() const;
    QUrl apiUrl(const QString &api, int version, const QString &method, const Params &params, bool withSid) const;
    QNetworkRequest request(const QUrl &url) const;
    void send(const Call &call);
    void startLogin();
    void setBusy(int delta);
    void armTimeout(QNetworkReply *reply, int ms);
    QVariantMap parse(const QByteArray &json, bool *ok) const;
    QString errorText(int code, bool auth) const;
    QString netError(QNetworkReply *reply) const;
    void nextThumb();
    void handleOp(const Call &call, int error, const QVariantMap &data);
    void startSearch(const QStringList &folders);
    void fire(const QString &api, int version, const QString &method, const Params &params);
    void nextUpload();
    QString thumbFile(const QString &path, double mtime, const QString &size) const;
    QString deviceKey() const;
    static QString q(const QString &s);    // JSON string for API version 2 parameters

    QSettings m_settings;
    QNetworkAccessManager *m_net;
    QString m_sid;
    QString m_password;         // this run only, when it is not remembered
    int m_busy;

    // API.Info result: api name -> path and highest version
    QHash<QString, QString> m_paths;
    QHash<QString, int> m_versions;
    bool m_haveInfo;

    // login flow
    QString m_otp;
    bool m_relogin;
    QList<Call> m_waiting;      // calls sent again after a new login
    QHash<QNetworkReply *, Call> m_calls;
    QScriptEngine *m_js;

    // HTTPS: fingerprint the user accepted for this address
    QString m_pendingFingerprint;
    bool m_certAsked;

    // thumbnails
    struct ThumbJob { QString path; QString size; QString file; };
    QList<ThumbJob> m_thumbQueue;
    int m_thumbRunning;
    QSet<QString> m_thumbFailed;
    QSet<QString> m_thumbWanted;
    int m_thumbGeneration;

    // the one running download
    QNetworkReply *m_download;
    QFile m_downloadFile;
    QString m_downloadName;
    QString m_downloadTarget;
    bool m_openAfter;
    double m_downloadDone;
    double m_downloadTotal;

    // delete task, search task
    QString m_deleteTask;
    QString m_deletePath;
    QString m_searchTask;
    QString m_searchToken;
    QString m_searchPattern;
    QString m_searchFolder;
    bool m_searchIndexed;
    QStringList m_indexFolders;     // share paths indexed by Universal Search
    void loadIndexFolders();
    int m_searchGot;

    // uploads
    QStringList m_uploadQueue;
    QString m_uploadFolder;
    bool m_uploadOverwrite;
    QNetworkReply *m_upload;
    QString m_uploadName;
    double m_uploadDone;
    double m_uploadTotal;
};

#endif
