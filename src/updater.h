/* Copyright 2013-2020 Yikun Liu <cos.lyk@gmail.com>
 *
 * This program is free software: you can redistribute it
 * and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be
 * useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see http://www.gnu.org/licenses/.
 */

#ifndef UPDATER_H
#define UPDATER_H

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqml.h>
#include <functional>

class QFile;
class QNetworkReply;

// Update lux, yt-dlp and the plugin bundle
class Updater : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool indeterminate READ indeterminate NOTIFY indeterminateChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    explicit Updater(QObject* parent = nullptr);
    Q_INVOKABLE void start();

    bool running() const { return m_running; }
    bool indeterminate() const { return m_indeterminate; }
    int progress() const { return m_progress; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

signals:
    void started();
    void finished(bool success);
    void runningChanged();
    void indeterminateChanged();
    void progressChanged();
    void statusTextChanged();
    void errorTextChanged();

private:
    struct Component
    {
        QString id;
        QString repo;
    };

    struct ReleaseAsset
    {
        QString name;
        QUrl url;
    };

    void checkComponent(int index);
    void onReleaseInfo(QNetworkReply* reply);
    void downloadAsset();
    void startDownload(const QUrl& url);
    void onDownloadFinished();
    void installCurrent();
    void finishSuccess();
    void fail(const QString& error);
    void fetch(const QUrl& url, std::function<void(QNetworkReply*)> handler,
               int redirectsLeft = 5);
    void setIndeterminate(bool value);
    void setProgress(int value);
    void setStatus(const QString& text);
    int currentBaseProgress() const;

    QList<Component> m_components;
    QList<ReleaseAsset> m_assets;
    QList<ReleaseAsset> parseAssets(const QJsonObject& release) const;
    ReleaseAsset selectAsset(const Component& component) const;
    QString versionFilePath(const QString& id) const;
    static QString readVersionFile(const QString& path);
    static bool writeVersionFile(const QString& path, const QString& tag);
    bool installLux(const QString& archivePath, QString* error);
    bool installYtdlp(const QString& downloadedPath, QString* error);
    bool installPlugins(const QString& archivePath, QString* error);

    bool m_running;
    bool m_indeterminate;
    int m_progress;
    QString m_statusText;
    QString m_errorText;
    int m_componentIndex;
    QString m_latestTag;
    QString m_assetName;
    QUrl m_assetUrl;
    QString m_tempDir;
    QString m_downloadPath;
    QFile* m_downloadFile;
    QNetworkReply* m_downloadReply;
    int m_downloadRedirects;
    int m_lastPercent;
    bool m_downloadWriteError;
    bool m_anyUpdated;
};

#endif // UPDATER_H
