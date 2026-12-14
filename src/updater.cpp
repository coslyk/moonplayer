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

#include "updater.h"
#include "accessManager.h"
#include "archiveExtractor.h"
#include "platform/paths.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QStringConverter>
#include <QSysInfo>
#include <qlogging.h>

namespace
{

const int kComponentCount = 3;
const int kMaxRedirects = 5;
const int kTransferTimeoutMs = 60000;

// Replace a file without destroying the old one until the new copy exists
bool replaceFile(const QString& sourcePath, const QString& destinationPath, QString* error)
{
    const QString newPath = destinationPath + QStringLiteral(".new");
    const QString oldPath = destinationPath + QStringLiteral(".old");

    QFile::remove(newPath);
    if (!QFile::copy(sourcePath, newPath))
    {
        if (error)
            *error = QStringLiteral("Cannot copy to \"%1\".").arg(newPath);
        return false;
    }

    QFile::remove(oldPath);
    const bool hadOldFile = QFile::exists(destinationPath);
    if (hadOldFile && !QFile::rename(destinationPath, oldPath))
    {
        QFile::remove(newPath);
        if (error)
            *error = QStringLiteral("Cannot replace \"%1\".").arg(destinationPath);
        return false;
    }

    if (!QFile::rename(newPath, destinationPath))
    {
        if (hadOldFile)
            QFile::rename(oldPath, destinationPath);
        QFile::remove(newPath);
        if (error)
            *error = QStringLiteral("Cannot replace \"%1\".").arg(destinationPath);
        return false;
    }

    if (hadOldFile)
        QFile::remove(oldPath);
    return true;
}

} // namespace


Updater::Updater(QObject* parent) :
    QObject(parent),
    m_running(false),
    m_indeterminate(false),
    m_progress(0),
    m_componentIndex(0),
    m_downloadFile(nullptr),
    m_downloadReply(nullptr),
    m_downloadRedirects(0),
    m_lastPercent(-1),
    m_downloadWriteError(false),
    m_anyUpdated(false)
{
    m_components << Component{QStringLiteral("lux"), QStringLiteral("iawia002/lux")}
                 << Component{QStringLiteral("yt-dlp"), QStringLiteral("yt-dlp/yt-dlp")}
                 << Component{QStringLiteral("plugins"), QStringLiteral("coslyk/moonplayer-plugins")};
}


void Updater::start()
{
    if (m_running)
        return;

    m_running = true;
    emit runningChanged();

    m_errorText.clear();
    emit errorTextChanged();
    m_progress = 0;
    emit progressChanged();
    m_indeterminate = false;
    emit indeterminateChanged();

    m_componentIndex = 0;
    m_anyUpdated = false;
    m_latestTag.clear();
    m_assetName.clear();
    m_assetUrl.clear();
    m_lastPercent = -1;
    m_downloadRedirects = 0;

    m_tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
              + QStringLiteral("/moonplayer-update");
    QDir(m_tempDir).removeRecursively();
    QDir().mkpath(m_tempDir);

    emit started();
    checkComponent(0);
}


void Updater::checkComponent(int index)
{
    if (index >= m_components.size())
    {
        finishSuccess();
        return;
    }

    m_componentIndex = index;
    setIndeterminate(true);
    setStatus(tr("Checking %1 for updates…").arg(m_components[index].id));

    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/releases/latest")
                       .arg(m_components[index].repo));
    fetch(url, [this](QNetworkReply* reply) { onReleaseInfo(reply); });
}


void Updater::fetch(const QUrl& url, std::function<void(QNetworkReply*)> handler, int redirectsLeft)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(kTransferTimeoutMs);
    QNetworkReply* reply = NetworkAccessManager::instance()->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, handler, redirectsLeft]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 300 && status < 400 && redirectsLeft > 0)
        {
            const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (target.isValid())
            {
                const QUrl resolved = reply->url().resolved(target);
                reply->deleteLater();
                fetch(resolved, handler, redirectsLeft - 1);
                return;
            }
        }

        handler(reply);
        reply->deleteLater();
    });
}


void Updater::onReleaseInfo(QNetworkReply* reply)
{
    const Component& component = m_components[m_componentIndex];
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError || status != 200)
    {
        qWarning("Update check failed for %s: HTTP %d, %s",
                 qUtf8Printable(component.id), status, qUtf8Printable(reply->errorString()));
        fail(tr("Cannot get the latest version of %1.").arg(component.id));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        fail(tr("Cannot get the latest version of %1.").arg(component.id));
        return;
    }

    const QJsonObject release = document.object();
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    if (tag.isEmpty())
    {
        fail(tr("Cannot get the latest version of %1.").arg(component.id));
        return;
    }

    m_assets = parseAssets(release);

    if (readVersionFile(versionFilePath(component.id)) == tag)
    {
        setStatus(tr("%1 is up to date.").arg(component.id));
        setProgress((m_componentIndex + 1) * 100 / kComponentCount);
        checkComponent(m_componentIndex + 1);
        return;
    }

    const ReleaseAsset asset = selectAsset(component);
    if (asset.name.isEmpty() || !asset.url.isValid())
    {
        fail(tr("No download available for this platform."));
        return;
    }

    m_latestTag = tag;
    m_assetName = asset.name;
    m_assetUrl = asset.url;
    downloadAsset();
}


QList<Updater::ReleaseAsset> Updater::parseAssets(const QJsonObject& release) const
{
    QList<ReleaseAsset> assets;
    const QJsonArray array = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& value : array)
    {
        const QJsonObject object = value.toObject();
        ReleaseAsset asset;
        asset.name = object.value(QStringLiteral("name")).toString();
        asset.url = QUrl(object.value(QStringLiteral("browser_download_url")).toString());
        if (!asset.name.isEmpty() && asset.url.isValid())
            assets << asset;
    }
    return assets;
}


Updater::ReleaseAsset Updater::selectAsset(const Component& component) const
{
    if (component.id == QStringLiteral("plugins"))
    {
        for (const ReleaseAsset& asset : m_assets)
        {
            if (asset.name == QStringLiteral("plugins.zip"))
                return asset;
        }
        return ReleaseAsset();
    }

    const QString arch = QSysInfo::currentCpuArchitecture();

    if (component.id == QStringLiteral("lux"))
    {
        QString suffix;
#if defined(Q_OS_WIN)
        if (arch == QStringLiteral("x86_64"))
            suffix = QStringLiteral("Windows_x86_64.zip");
        else if (arch == QStringLiteral("i386"))
            suffix = QStringLiteral("Windows_i386.zip");
        else if (arch == QStringLiteral("arm64"))
            suffix = QStringLiteral("Windows_arm64.zip");
        else if (arch == QStringLiteral("arm"))
            suffix = QStringLiteral("Windows_armv6.zip");
#elif defined(Q_OS_MACOS)
        if (arch == QStringLiteral("x86_64"))
            suffix = QStringLiteral("Darwin_x86_64.tar.gz");
        else if (arch == QStringLiteral("arm64"))
            suffix = QStringLiteral("Darwin_arm64.tar.gz");
#else
        if (arch == QStringLiteral("x86_64"))
            suffix = QStringLiteral("Linux_x86_64.tar.gz");
        else if (arch == QStringLiteral("i386"))
            suffix = QStringLiteral("Linux_i386.tar.gz");
        else if (arch == QStringLiteral("arm64"))
            suffix = QStringLiteral("Linux_arm64.tar.gz");
        else if (arch == QStringLiteral("arm"))
            suffix = QStringLiteral("Linux_armv6.tar.gz");
#endif

        if (suffix.isEmpty())
            return ReleaseAsset();

        const QString tail = QLatin1Char('_') + suffix;
        for (const ReleaseAsset& asset : m_assets)
        {
            if (asset.name.startsWith(QStringLiteral("lux_")) && asset.name.endsWith(tail))
                return asset;
        }
        return ReleaseAsset();
    }

    if (component.id == QStringLiteral("yt-dlp"))
    {
        QString preferred;
#if defined(Q_OS_WIN)
        if (arch == QStringLiteral("arm64"))
            preferred = QStringLiteral("yt-dlp_arm64.exe");
        else if (arch == QStringLiteral("i386"))
            preferred = QStringLiteral("yt-dlp_x86.exe");
        else
            preferred = QStringLiteral("yt-dlp.exe");
#elif defined(Q_OS_MACOS)
        preferred = QStringLiteral("yt-dlp_macos");
#else
        if (arch == QStringLiteral("arm64"))
            preferred = QStringLiteral("yt-dlp_linux_aarch64");
        else if (arch == QStringLiteral("arm"))
            preferred = QStringLiteral("yt-dlp_linux_armv7l");
        else if (arch == QStringLiteral("x86_64"))
            preferred = QStringLiteral("yt-dlp_linux");
        else
            preferred = QStringLiteral("yt-dlp");
#endif

        for (const ReleaseAsset& asset : m_assets)
        {
            if (asset.name == preferred)
                return asset;
        }

#if defined(Q_OS_WIN)
        const QString fallback = QStringLiteral("yt-dlp.exe");
#else
        const QString fallback = QStringLiteral("yt-dlp");
#endif
        for (const ReleaseAsset& asset : m_assets)
        {
            if (asset.name == fallback)
                return asset;
        }
    }

    return ReleaseAsset();
}


void Updater::downloadAsset()
{
    m_downloadPath = m_tempDir + QLatin1Char('/') + m_assetName;
    m_downloadRedirects = 0;
    m_lastPercent = -1;
    m_downloadWriteError = false;

    if (m_downloadFile)
    {
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }

    m_downloadFile = new QFile(m_downloadPath);
    if (!m_downloadFile->open(QIODevice::WriteOnly))
    {
        fail(tr("Cannot write %1.").arg(m_downloadPath));
        return;
    }

    setIndeterminate(false);
    startDownload(m_assetUrl);
}


void Updater::startDownload(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(kTransferTimeoutMs);
    QNetworkReply* reply = NetworkAccessManager::instance()->get(request);
    m_downloadReply = reply;

    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (!m_downloadFile)
            return;
        const QByteArray data = reply->readAll();
        if (!data.isEmpty() && m_downloadFile->write(data) != data.size())
            m_downloadWriteError = true;
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total <= 0)
        {
            setIndeterminate(true);
            return;
        }

        setIndeterminate(false);
        const int percent = static_cast<int>(received * 100 / total);
        if (percent == m_lastPercent)
            return;

        m_lastPercent = percent;
        setProgress(currentBaseProgress()
                    + static_cast<int>(received * 100.0 / (kComponentCount * static_cast<double>(total))));
        setStatus(tr("Downloading %1… %2%")
                      .arg(m_components[m_componentIndex].id)
                      .arg(percent));
    });

    connect(reply, &QNetworkReply::finished, this, &Updater::onDownloadFinished);
}


void Updater::onDownloadFinished()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;

    if (m_downloadReply == reply)
        m_downloadReply = nullptr;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (status >= 300 && status < 400)
    {
        const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (target.isValid() && m_downloadRedirects < kMaxRedirects)
        {
            const QUrl resolved = reply->url().resolved(target);
            ++m_downloadRedirects;
            reply->deleteLater();

            if (m_downloadFile)
            {
                m_downloadFile->close();
                if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate))
                {
                    fail(tr("Cannot write %1.").arg(m_downloadPath));
                    return;
                }
            }
            m_lastPercent = -1;
            m_downloadWriteError = false;
            startDownload(resolved);
            return;
        }

        reply->deleteLater();
        fail(tr("Network error: %1").arg(tr("Too many redirects.")));
        return;
    }

    if (m_downloadFile)
    {
        const QByteArray remaining = reply->readAll();
        if (!remaining.isEmpty() && m_downloadFile->write(remaining) != remaining.size())
            m_downloadWriteError = true;
        m_downloadFile->close();
        if (m_downloadFile->error() != QFileDevice::NoError)
            m_downloadWriteError = true;
    }

    const bool ok = reply->error() == QNetworkReply::NoError && status == 200;
    const QString errorString = reply->errorString();
    reply->deleteLater();

    if (!ok)
    {
        qWarning("Download failed for %s: HTTP %d, %s",
                 qUtf8Printable(m_assetName), status, qUtf8Printable(errorString));
        fail(tr("Network error: %1").arg(errorString));
        return;
    }

    if (m_downloadWriteError)
    {
        fail(tr("Cannot write %1.").arg(m_downloadPath));
        return;
    }

    installCurrent();
}


void Updater::installCurrent()
{
    setIndeterminate(true);
    const Component& component = m_components[m_componentIndex];
    setStatus(tr("Installing %1…").arg(component.id));

    QString error;
    bool ok = false;
    if (component.id == QStringLiteral("lux"))
        ok = installLux(m_downloadPath, &error);
    else if (component.id == QStringLiteral("yt-dlp"))
        ok = installYtdlp(m_downloadPath, &error);
    else
        ok = installPlugins(m_downloadPath, &error);

    if (!ok)
    {
        fail(tr("Failed to install %1: %2").arg(component.id, error));
        return;
    }

    if (!writeVersionFile(versionFilePath(component.id), m_latestTag))
        qWarning("Cannot save version info for %s", qUtf8Printable(component.id));

    m_anyUpdated = true;
    setProgress((m_componentIndex + 1) * 100 / kComponentCount);
    checkComponent(m_componentIndex + 1);
}


bool Updater::installLux(const QString& archivePath, QString* error)
{
    const QString extractDir = m_tempDir + QStringLiteral("/extract-lux");
    QDir(extractDir).removeRecursively();
    QDir().mkpath(extractDir);

    const bool extracted = m_assetName.endsWith(QStringLiteral(".zip"))
        ? ArchiveExtractor::extractZip(archivePath, extractDir, error)
        : ArchiveExtractor::extractTarGz(archivePath, extractDir, error);
    if (!extracted)
        return false;

    QString found;
    QDirIterator it(extractDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString filePath = it.next();
        const QString fileName = QFileInfo(filePath).fileName();
        if (fileName == QStringLiteral("lux") || fileName == QStringLiteral("lux.exe"))
        {
            found = filePath;
            break;
        }
    }

    if (found.isEmpty())
    {
        if (error)
            *error = QStringLiteral("lux binary not found in archive.");
        return false;
    }

    const QString destination = userResourcesPath()
                              + QLatin1Char('/') + QFileInfo(found).fileName();
    QDir().mkpath(userResourcesPath());
    if (!replaceFile(found, destination, error))
        return false;

#ifndef Q_OS_WIN
    QFile::setPermissions(destination,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                          QFile::ReadGroup | QFile::ExeGroup |
                          QFile::ReadOther | QFile::ExeOther);
#endif
    return true;
}


bool Updater::installYtdlp(const QString& downloadedPath, QString* error)
{
#ifdef Q_OS_WIN
    const QString destination = userResourcesPath() + QStringLiteral("/yt-dlp.exe");
#else
    const QString destination = userResourcesPath() + QStringLiteral("/yt-dlp");
#endif

    QDir().mkpath(userResourcesPath());
    if (!replaceFile(downloadedPath, destination, error))
        return false;

#ifndef Q_OS_WIN
    QFile::setPermissions(destination,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                          QFile::ReadGroup | QFile::ExeGroup |
                          QFile::ReadOther | QFile::ExeOther);
#endif
    return true;
}


bool Updater::installPlugins(const QString& archivePath, QString* error)
{
    return ArchiveExtractor::extractZip(archivePath,
                                        userResourcesPath() + QStringLiteral("/plugins"),
                                        error);
}


void Updater::finishSuccess()
{
    setIndeterminate(false);
    setProgress(100);
    setStatus(m_anyUpdated
                  ? tr("Finished. You need to restart MoonPlayer to load the new plugins.")
                  : tr("All components are up to date."));

    m_running = false;
    emit runningChanged();
    emit finished(true);
    QDir(m_tempDir).removeRecursively();
}


void Updater::fail(const QString& error)
{
    if (m_downloadReply)
    {
        m_downloadReply->disconnect(this);
        m_downloadReply->abort();
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }

    if (m_downloadFile)
    {
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }

    m_errorText = error;
    emit errorTextChanged();
    setIndeterminate(false);
    m_running = false;
    emit runningChanged();
    emit finished(false);
    QDir(m_tempDir).removeRecursively();
}


QString Updater::versionFilePath(const QString& id) const
{
    return userResourcesPath() + QStringLiteral("/version-") + id + QStringLiteral(".txt");
}


QString Updater::readVersionFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();

    const QByteArray data = file.readAll();
    file.close();

    QString text;
    if (data.size() >= 2 && static_cast<unsigned char>(data.at(0)) == 0xFF
        && static_cast<unsigned char>(data.at(1)) == 0xFE)
    {
        QStringDecoder decoder(QStringConverter::Utf16LE);
        text = decoder.decode(data.mid(2));
    }
    else if (data.size() >= 2 && static_cast<unsigned char>(data.at(0)) == 0xFE
             && static_cast<unsigned char>(data.at(1)) == 0xFF)
    {
        QStringDecoder decoder(QStringConverter::Utf16BE);
        text = decoder.decode(data.mid(2));
    }
    else if (data.size() >= 3 && static_cast<unsigned char>(data.at(0)) == 0xEF
             && static_cast<unsigned char>(data.at(1)) == 0xBB
             && static_cast<unsigned char>(data.at(2)) == 0xBF)
    {
        text = QString::fromUtf8(data.mid(3));
    }
    else
    {
        text = QString::fromUtf8(data);
    }

    return text.trimmed();
}


bool Updater::writeVersionFile(const QString& path, const QString& tag)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    const QByteArray data = tag.toUtf8() + '\n';
    const bool ok = file.write(data) == data.size();
    file.close();
    return ok;
}


void Updater::setIndeterminate(bool value)
{
    if (m_indeterminate == value)
        return;
    m_indeterminate = value;
    emit indeterminateChanged();
}


void Updater::setProgress(int value)
{
    const int bounded = qBound(0, value, 100);
    if (m_progress == bounded)
        return;
    m_progress = bounded;
    emit progressChanged();
}


void Updater::setStatus(const QString& text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}


int Updater::currentBaseProgress() const
{
    return m_componentIndex * 100 / kComponentCount;
}
