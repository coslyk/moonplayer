/* Copyright 2013-2022 Yikun Liu <cos.lyk@gmail.com>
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

#include "parserYtdlp.h"
#include "accessManager.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QSettings>
#include "dialogs.h"
#include "platform/paths.h"

ParserYtdlp ParserYtdlp::s_instance;

ParserYtdlp::ParserYtdlp(QObject *parent) : ParserBase(parent)
{
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &ParserYtdlp::parseOutput);
    connect(&m_process, &QProcess::errorOccurred, [&]()
            { showErrorDialog(m_process.errorString()); });
}

ParserYtdlp::~ParserYtdlp()
{
    if (m_process.state() == QProcess::Running)
    {
        m_process.kill();
        m_process.waitForFinished();
    }
}

void ParserYtdlp::runParser(const QUrl &url)
{
    if (m_process.state() == QProcess::Running)
    {
        Q_ASSERT(Dialogs::instance() != nullptr);
        Dialogs::instance()->messageDialog(tr("Error"), tr("Another file is being parsed."));
        return;
    }

    QSettings settings;
    auto proxyType = (NetworkAccessManager::ProxyType)settings.value(QStringLiteral("network/proxy_type")).toInt();
    auto proxy = settings.value(QStringLiteral("network/proxy")).toString();

    QStringList args;
    args << QStringLiteral("-J") << QStringLiteral("--no-update") << QStringLiteral("--no-playlist");
    args << QStringLiteral("--user-agent") << QStringLiteral(DEFAULT_UA);
    if (!proxy.isEmpty() && proxyType == NetworkAccessManager::HTTP_PROXY)
    {
        args << QStringLiteral("--proxy") << proxy;
    }
    else if (!proxy.isEmpty() && proxyType == NetworkAccessManager::SOCKS5_PROXY)
    {
        args << QStringLiteral("--proxy") << QStringLiteral("socks5://%1/").arg(proxy);
    }
    const QString cookiesFromBrowser = settings.value(QStringLiteral("network/cookies_from_browser")).toString().trimmed();
    if (!cookiesFromBrowser.isEmpty())
    {
        args << QStringLiteral("--cookies-from-browser") << cookiesFromBrowser;
    }
    args << url.toString();
    m_process.start(userResourcesPath() + QStringLiteral("/yt-dlp"), args, QProcess::ReadOnly);
}

static double audioScore(const QJsonObject &item)
{
    const double asr = item[QStringLiteral("asr")].toDouble();
    if (asr > 0)
        return asr;
    const double abr = item[QStringLiteral("abr")].toDouble();
    if (abr > 0)
        return abr;
    return item[QStringLiteral("tbr")].toDouble();
}

void ParserYtdlp::parseOutput()
{
    QByteArray output = m_process.readAllStandardOutput();
#ifdef Q_OS_WIN
    output = QString::fromLocal8Bit(output).simplified().toUtf8();
#endif

    QJsonParseError json_error;
    QJsonObject root = QJsonDocument::fromJson(output, &json_error).object();
    if (json_error.error != QJsonParseError::NoError)
    {
        showErrorDialog(QString::fromUtf8(m_process.readAllStandardError()));
        return;
    }
    if (root.contains(QStringLiteral("entries")) || root[QStringLiteral("_type")].toString() == QStringLiteral("playlist"))
    {
        parsePlaylist(root);
    }
    else if (root.contains(QStringLiteral("formats")))
    {
        parseVideo(root, QString());
    }
    else
    {
        showErrorDialog(QString::fromUtf8(m_process.readAllStandardError()));
    }
}

void ParserYtdlp::collectEntries(const QJsonArray &entries, QJsonArray &videos) const
{
    for (const auto &entry : entries)
    {
        if (!entry.isObject())
            continue;
        const QJsonObject item = entry.toObject();
        if (item[QStringLiteral("formats")].toArray().isEmpty())
        {
            collectEntries(item[QStringLiteral("entries")].toArray(), videos);
        }
        else
        {
            videos << item;
        }
    }
}

void ParserYtdlp::parsePlaylist(const QJsonObject &root)
{
    QJsonArray videos;
    collectEntries(root[QStringLiteral("entries")].toArray(), videos);

    if (videos.isEmpty())
    {
        showErrorDialog(tr("The playlist has no playable videos."));
        return;
    }

    const QString playlistTitle = root[QStringLiteral("title")].toString();
    if (videos.size() == 1)
    {
        parseVideo(videos.at(0).toObject(), playlistTitle);
        return;
    }

    QStringList titles;
    for (const auto &video : videos)
    {
        const QJsonObject item = video.toObject();
        QString title = item[QStringLiteral("title")].toString();
        if (title.isEmpty())
            title = item[QStringLiteral("id")].toString();
        titles << title;
    }

    Q_ASSERT(Dialogs::instance() != nullptr);
    Dialogs::instance()->selectionDialog(playlistTitle, titles, [this, videos, playlistTitle](int index, bool) {
        if (index >= 0 && index < static_cast<int>(videos.size()))
            parseVideo(videos.at(index).toObject(), playlistTitle);
    }, QString());
}

void ParserYtdlp::parseVideo(const QJsonObject &item, const QString &playlistTitle)
{
    QString title = item[QStringLiteral("title")].toString();
    if (!playlistTitle.isEmpty() && playlistTitle != title)
    {
        title = title.isEmpty() ? playlistTitle : playlistTitle + QStringLiteral(" - ") + title;
    }
    result.title = title;

    // Get all available videos
    QJsonArray formats = item[QStringLiteral("formats")].toArray();
    QJsonArray videos;
    Stream bestMp4Audio, bestWebmAudio;
    double bestMp4AudioScore = -1;
    double bestWebmAudioScore = -1;

    for (const auto &format : formats)
    {
        QJsonObject formatObj = format.toObject();

        // DASH Audio
        if (formatObj[QStringLiteral("vcodec")].toString() == QStringLiteral("none"))
        {
            const QString ext = formatObj[QStringLiteral("ext")].toString();
            const double score = audioScore(formatObj);
            if (ext == QStringLiteral("webm") && score > bestWebmAudioScore)
            {
                convertToStream(formatObj, bestWebmAudio);
                bestWebmAudioScore = score;
            }
            else if (ext == QStringLiteral("m4a") && score > bestMp4AudioScore)
            {
                convertToStream(formatObj, bestMp4Audio);
                bestMp4AudioScore = score;
            }
        }
        // Videos
        else
        {
            videos << formatObj;
        }
    }

    // Fill stream infos
    for (const auto &video : videos)
    {
        QJsonObject videoObj = video.toObject();
        Stream stream;
        convertToStream(videoObj, stream);

        // Video has no audio track? => Dash video, audio in seperate file
        if (videoObj[QStringLiteral("acodec")] == QStringLiteral("none"))
        {
            if (stream.container == QStringLiteral("webm") && bestWebmAudioScore >= 0)
            {
                stream.is_dash = true;
                stream.urls << bestWebmAudio.urls[0];
            }
            else if (stream.container == QStringLiteral("mp4") && bestMp4AudioScore >= 0)
            {
                stream.is_dash = true;
                stream.urls << bestMp4Audio.urls[0];
            }
            else
            {
                continue;
            }
        }
        result.stream_types << QStringLiteral("%1 (%2)").arg(videoObj[QStringLiteral("format")].toString(), videoObj[QStringLiteral("ext")].toString());
        result.streams << stream;
    }

    // Add audio only options
    if (bestWebmAudioScore >= 0)
    {
        result.stream_types << tr("Audio only (webm)");
        result.streams << bestWebmAudio;
    }
    if (bestMp4AudioScore >= 0)
    {
        result.stream_types << tr("Audio only (m4a)");
        result.streams << bestMp4Audio;
    }

    finishParsing();
}

void ParserYtdlp::convertToStream(const QJsonObject &item, Stream &stream)
{
    // Basic stream infos
    stream.container = item[QStringLiteral("protocol")].toString() == QStringLiteral("m3u8") ? QStringLiteral("m3u8") : item[QStringLiteral("ext")].toString();
    stream.referer = item[QStringLiteral("http_headers")].toObject()[QStringLiteral("Referer")].toString();
    stream.seekable = true;
    stream.is_dash = false;

    QString ua = item[QStringLiteral("http_headers")].toObject()[QStringLiteral("User-Agent")].toString();
    if (ua != QStringLiteral(DEFAULT_UA))
    {
        stream.ua = ua;
    }
    // Urls
    stream.urls.clear();
    stream.urls << item[QStringLiteral("url")].toString();
}
