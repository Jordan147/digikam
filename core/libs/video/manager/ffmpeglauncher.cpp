/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-07-04
 * Description : FFmpeg launcher to encode frames as video
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "ffmpeglauncher.h"

// C++ includes

#include <cmath>

// Qt includes

#include <QDir>
#include <QDateTime>
#include <QEventLoop>
#include <QStringList>

// Local includes

#include "digikam_debug.h"
#include "digikam_version.h"

namespace Digikam
{

FFmpegLauncher::FFmpegLauncher(QObject* const parent)
    : ProcessLauncher(parent)
{
}

void FFmpegLauncher::setSettings(VidSlideSettings* const settings)
{
    m_settings = settings;
}

void FFmpegLauncher::encodeFrames()
{
    // Run FFmpeg CLI to encode temporary JPEG frames
    // https://shotstack.io/learn/use-ffmpeg-to-convert-images-to-video/
    // ffmpeg -f concat -i fileslist.txt -b:v 200000 -r 25 -vcodec mpeg4 -y output.mp4

    qCDebug(DIGIKAM_GENERAL_LOG) << "Start encoding with FFmpeg";

    const QString ffmpegBin = VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath);

    if (!ffmpegBin.isEmpty() && ffmpegBin != m_settings->ffmpegPath)
    {
        m_settings->ffmpegPath = ffmpegBin;
    }

    setWorkingDirectory(m_settings->outputDir);
    setProgram(ffmpegBin);
    m_lastPct = -1;
    connect(this, &ProcessLauncher::signalOutputChunk,
            this, &FFmpegLauncher::slotParseProgressChunk,
            Qt::DirectConnection);
    QStringList args;

    args << QLatin1String("-progress")
         << QLatin1String("pipe:1");

    // Frames input

    args << QLatin1String("-f")
         << QLatin1String("concat")
         << QLatin1String("-safe")
         << QLatin1String("0")
         << QLatin1String("-i")
         << QDir::toNativeSeparators(m_settings->filesList);      // File list of frames to encode.

    // Audio input

    const QString activeAudio = !m_settings->effectiveAudioTrack.isEmpty()
                                    ? m_settings->effectiveAudioTrack
                                    : ((m_settings->audioMood == VidSlideSettings::AudioCustomFile)
                                           ? m_settings->audioTrack
                                           : QString());

    if (!activeAudio.isEmpty() && QFileInfo::exists(activeAudio))
    {
        args << QLatin1String("-stream_loop")
             << QLatin1String("-1")
             << QLatin1String("-i")
             << QDir::toNativeSeparators(activeAudio); // Audio file to use as soundtrack.

        if (m_settings->vFormat == VidSlideSettings::MP4)
        {
            args << QLatin1String("-c:a")
                 << QLatin1String("aac")
                 << QLatin1String("-b:a")
                 << QLatin1String("192k");
        }
        else
        {
            args << QLatin1String("-c:a")
                 << QLatin1String("copy");
        }

        args << QLatin1String("-shortest");
    }

    // Metadata (not supported by all media containers - work fine with MP4)

    args << QLatin1String("-metadata")
         << QString::fromLatin1("date=\"%1\"").arg(QDateTime::currentDateTime().toString(Qt::ISODate))
         << QLatin1String("-metadata")
         << QString::fromLatin1("description=\"Encoded with digiKam VideoSlideShow tool version %1\"").arg(digiKamVersion());

    // Post-cache video synthesis: apply Ken Burns effect, luminosity equalization, and convert
    // JPEG full-range (yuvj420p) to standard yuv420p so QuickTime and all players open cleanly.

    QStringList vfFilters;
    const QSize osize = m_settings->videoSize();
    const int fps     = qMax(1, static_cast<int>(ceil(m_settings->videoFrameRate())));
    const int outW    = qMax(2, (osize.width()  / 2) * 2);
    const int outH    = qMax(2, (osize.height() / 2) * 2);

    vfFilters << QString::fromLatin1("fps=%1").arg(fps);

    if (m_settings->vEffect != EffectMngr::None)
    {
        const int segF    = qMax(1, m_settings->imgFrames);

        QString cropExpr;
        QString extraFilter;

        switch (m_settings->vEffect)
        {
            case EffectMngr::KenBurnsZoomIn:
                cropExpr = QString::fromLatin1("crop=w='iw/(1+0.12*mod(n,%1)/%1)':h='ih/(1+0.12*mod(n,%1)/%1)':x='(iw-ow)/2':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsZoomOut:
                cropExpr = QString::fromLatin1("crop=w='iw/(1.12-0.12*mod(n,%1)/%1)':h='ih/(1.12-0.12*mod(n,%1)/%1)':x='(iw-ow)/2':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsPanLR:
                cropExpr = QString::fromLatin1("crop=w='iw/1.12':h='ih/1.12':x='(iw-ow)*mod(n,%1)/%1':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsPanRL:
                cropExpr = QString::fromLatin1("crop=w='iw/1.12':h='ih/1.12':x='(iw-ow)*(1-mod(n,%1)/%1)':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsPanTB:
                cropExpr = QString::fromLatin1("crop=w='iw/1.12':h='ih/1.12':x='(iw-ow)/2':y='(ih-oh)*mod(n,%1)/%1'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsPanBT:
                cropExpr = QString::fromLatin1("crop=w='iw/1.12':h='ih/1.12':x='(iw-ow)/2':y='(ih-oh)*(1-mod(n,%1)/%1)'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsZoomInDiagTL:
                cropExpr = QString::fromLatin1("crop=w='iw/(1+0.14*mod(n,%1)/%1)':h='ih/(1+0.14*mod(n,%1)/%1)':x='(iw-ow)*0.25*mod(n,%1)/%1':y='(ih-oh)*0.25*mod(n,%1)/%1'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsZoomInDiagBR:
                cropExpr = QString::fromLatin1("crop=w='iw/(1+0.14*mod(n,%1)/%1)':h='ih/(1+0.14*mod(n,%1)/%1)':x='(iw-ow)*(1-0.25*mod(n,%1)/%1)':y='(ih-oh)*(1-0.25*mod(n,%1)/%1)'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsSwingLR:
                cropExpr = QString::fromLatin1("crop=w='iw/1.12':h='ih/1.12':x='(iw-ow)*(0.5+0.45*sin(6.28318*mod(n,%1)/%1))':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::KenBurnsPulse:
                cropExpr = QString::fromLatin1("crop=w='iw/(1+0.12*sin(3.14159*mod(n,%1)/%1))':h='ih/(1+0.12*sin(3.14159*mod(n,%1)/%1))':x='(iw-ow)/2':y='(ih-oh)/2'")
                               .arg(segF);
                break;

            case EffectMngr::VignetteWarm:
                extraFilter = QLatin1String("vignette=PI/4,eq=gamma_r=1.08:gamma_b=0.92");
                break;

            case EffectMngr::SepiaTone:
                extraFilter = QLatin1String("colorchannelmixer=.393:.769:.189:0:.349:.686:.168:0:.272:.534:.131");
                break;

            case EffectMngr::BlackAndWhite:
                extraFilter = QLatin1String("hue=s=0");
                break;

            case EffectMngr::External:
                extraFilter = EffectMngr::ffmpegFilterForExternalEffect(m_settings->externalEffectId, ffmpegBin);
                break;

            case EffectMngr::Random:
            default:
                cropExpr = QString::fromLatin1("crop=w='iw/(1+0.12*abs(sin(n*3.14159/%1)))':h='ih/(1+0.12*abs(sin(n*3.14159/%1)))':x='(iw-ow)*(0.5+0.4*sin(n*0.025))':y='(ih-oh)*(0.5+0.4*cos(n*0.021))'")
                               .arg(segF);
                break;
        }

        if (!cropExpr.isEmpty())
        {
            vfFilters << cropExpr
                      << QString::fromLatin1("scale=%1:%2").arg(outW).arg(outH);
        }

        if (!extraFilter.isEmpty())
        {
            vfFilters << extraFilter;
        }
    }

    if (m_settings->equalize)
    {
        vfFilters << QString::fromLatin1("tmidequalizer=sigma=%1")
                         .arg(m_settings->strength / 10.0);
    }

    vfFilters << QLatin1String("format=yuv420p");

    args << QLatin1String("-vf")
         << vfFilters.join(QLatin1Char(','));

    // Video encoding

    args << QLatin1String("-pix_fmt")
         << QLatin1String("yuv420p")
         << QLatin1String("-color_range")
         << QLatin1String("tv")
         << QLatin1String("-b:v")                                 // Video bits-rate/
         << QString::number(m_settings->videoBitRate())
         << QLatin1String("-r")                                   // Video frames-rate.
         << QString::number(ceil(m_settings->videoFrameRate()))
         << QLatin1String("-vcodec")                              // Video codec.
         << m_settings->videoCodec();

    if (m_settings->vFormat == VidSlideSettings::MP4)
    {
        args << QLatin1String("-movflags")
             << QLatin1String("+faststart");
    }

    args << QLatin1String("-y")                                   // Overwrite target.
         << QDir::toNativeSeparators(m_settings->outputFile);     // Target video stream.

    setArguments(args);
    startProcess();
}

QMap<QString, QString> FFmpegLauncher::supportedCodecs()
{
    qCDebug(DIGIKAM_GENERAL_LOG) << "Get FFmpeg supported codecs";

    setConsoleTraces(false);
    setProgram(VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath));
    setArguments(QStringList() << QLatin1String("-v")
                               << QLatin1String("quiet")
                               << QLatin1String("-codecs"));

    QEventLoop loop;

    connect(this, &ProcessLauncher::signalComplete,
            &loop, &QEventLoop::quit);

    startProcess();
    loop.exec();

    QMap<QString, QString> codecMap;        // name, features
    const QStringList lines = output().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    bool afterHeader        = false;

    for (const QString& line : lines)
    {
        const QString trimmed = line.trimmed();

        if (!afterHeader)
        {
            if (trimmed.startsWith(QLatin1String("---")))
            {
                afterHeader = true;
            }

            continue;
        }

        const QStringList sections = line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);

        if (sections.size() >= 2)
        {
            codecMap.insert(sections[1], sections[0]);
        }
    }

    return codecMap;
}

QMap<QString, QString> FFmpegLauncher::supportedFormats()
{
    qCDebug(DIGIKAM_GENERAL_LOG) << "Get FFmpeg supported formats";

    setConsoleTraces(false);
    setProgram(VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath));
    setArguments(QStringList() << QLatin1String("-v")
                               << QLatin1String("quiet")
                               << QLatin1String("-formats"));

    QEventLoop loop;

    connect(this, &ProcessLauncher::signalComplete,
            &loop, &QEventLoop::quit);

    startProcess();
    loop.exec();

    QMap<QString, QString> formatMap;        // name, features
    const QStringList lines = output().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    bool afterHeader        = false;

    for (const QString& line : lines)
    {
        const QString trimmed = line.trimmed();

        if (!afterHeader)
        {
            if (trimmed.startsWith(QLatin1String("---")) || trimmed == QLatin1String("--"))
            {
                afterHeader = true;
            }

            continue;
        }

        const QStringList sections = line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);

        if (sections.size() >= 2)
        {
            const QStringList names = sections[1].split(QLatin1Char(','), Qt::SkipEmptyParts);

            for (const QString& name : names)
            {
                formatMap.insert(name, sections[0]);
            }
        }
    }

    return formatMap;
}

QTime FFmpegLauncher::soundTrackLength(const QString& audioPath)
{
    qCDebug(DIGIKAM_GENERAL_LOG) << "Get soundtrack length with FFmpeg";

    setConsoleTraces(false);
    setProgram(VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath));
    setArguments(QStringList() << QLatin1String("-i")
                               << QDir::toNativeSeparators(audioPath));

    QEventLoop loop;

    connect(this, &ProcessLauncher::signalComplete,
            &loop, &QEventLoop::quit);

    startProcess();
    loop.exec();

    QStringList lines = output().split(QLatin1Char('\n'), Qt::SkipEmptyParts);

    for (const QString& line : std::as_const(lines))
    {
        if (line.contains(QLatin1String("Duration")))
        {
            QStringList sections = line.simplified().split(QLatin1Char(','), Qt::SkipEmptyParts);

            if (!sections.isEmpty())
            {
                QStringList sections2 = sections[0].split(QLatin1String(" "), Qt::SkipEmptyParts);

                if (sections2.size() == 2)
                {
                    return QTime::fromString(sections2[1], QLatin1String("hh:mm:ss.zz"));
                }
            }
        }
    }

    return QTime();
}

void FFmpegLauncher::slotParseProgressChunk(const QString& chunk)
{
    if (!m_settings || m_settings->totalDurationSec <= 0.0)
    {
        return;
    }

    double currentSec = -1.0;
    const int usIdx   = chunk.lastIndexOf(QLatin1String("out_time_us="));

    if (usIdx >= 0)
    {
        const int start = usIdx + 12;
        int end         = start;

        while (end < chunk.size() && chunk.at(end).isDigit())
        {
            ++end;
        }

        bool ok          = false;
        const qint64 us  = chunk.mid(start, end - start).toLongLong(&ok);

        if (ok)
        {
            currentSec = static_cast<double>(us) / 1000000.0;
        }
    }

    if (currentSec < 0.0)
    {
        const int tIdx = chunk.lastIndexOf(QLatin1String("time="));

        if (tIdx >= 0)
        {
            const QString sub   = chunk.mid(tIdx + 5, 12);
            const QStringList p = sub.split(QLatin1Char(':'));

            if (p.size() == 3)
            {
                bool ok1 = false, ok2 = false, ok3 = false;
                const int hh    = p[0].toInt(&ok1);
                const int mm    = p[1].toInt(&ok2);
                const double ss = p[2].section(QLatin1Char(' '), 0, 0).toDouble(&ok3);

                if (ok1 && ok2 && ok3)
                {
                    currentSec = hh * 3600.0 + mm * 60.0 + ss;
                }
            }
        }
    }

    if (currentSec >= 0.0)
    {
        const int pct = qBound(0, qRound((currentSec / m_settings->totalDurationSec) * 100.0), 100);

        if (pct != m_lastPct)
        {
            m_lastPct = pct;
            Q_EMIT signalEncodingProgress(pct);
        }
    }
}

} // namespace Digikam

#include "moc_ffmpeglauncher.cpp"
