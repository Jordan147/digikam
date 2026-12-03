/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-24
 * Description : images transition manager.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "transitionmngr_p.h"

// Qt includes

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTime>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "digikam_config.h"
#include "digikam_debug.h"

namespace Digikam
{

TransitionMngr::TransitionMngr()
    : d(new Private)
{
}

TransitionMngr::~TransitionMngr()
{
    delete d;
}

void TransitionMngr::setOutputSize(const QSize& size)
{
    d->eff_outSize  = size;
    d->eff_curFrame = QImage(d->eff_outSize, QImage::Format_ARGB32);
    d->eff_curFrame.fill(Qt::black);
}

void TransitionMngr::setTransition(TransType type)
{
    if (type == Random)
    {
        d->eff_curTransition = d->getRandomTransition();
    }
    else
    {
        d->eff_curTransition = type;
    }

    d->eff_isRunning = false;
}

void TransitionMngr::setExternalTransition(const QString& externalId, const QString& ffmpegPath)
{
    d->eff_externalId = externalId;
    d->eff_ffmpegPath = ffmpegPath;
    d->eff_curTransition = External;
    d->eff_isRunning     = false;
}

void TransitionMngr::setInImage(const QImage& iimg)
{
    d->eff_inImage = iimg;
}

void TransitionMngr::setOutImage(const QImage& oimg)
{
    d->eff_outImage = oimg;
}

QImage TransitionMngr::currentFrame(int& tmout)
{
    if (!d->eff_isRunning)
    {
        d->eff_curFrame  = d->eff_inImage;
        tmout            = (this->d->*d->eff_transList[d->eff_curTransition])(true);
        d->eff_isRunning = true;
    }
    else
    {
        tmout = (this->d->*d->eff_transList[d->eff_curTransition])(false);
    }

    if (tmout == -1)
    {
        d->eff_isRunning = false;
    }

    return d->eff_curFrame;
}

QMap<TransitionMngr::TransType, QString> TransitionMngr::transitionNames()
{
    QMap<TransType, QString> trans;

    trans[None]            = i18nc("Transition: No Transition",    "None");
    trans[ChessBoard]      = i18nc("Transition: Chess Board",      "Chess Board");
    trans[MeltDown]        = i18nc("Transition: Melt Down",        "Melt Down");
    trans[Sweep]           = i18nc("Transition: Sweep",            "Sweep");
    trans[Mosaic]          = i18nc("Transition: Mosaic",           "Mosaic");
    trans[Cubism]          = i18nc("Transition: Cubism",           "Cubism");
    trans[Growing]         = i18nc("Transition: Growing",          "Growing");
    trans[HorizontalLines] = i18nc("Transition: Horizontal Lines", "Horizontal Lines");
    trans[VerticalLines]   = i18nc("Transition: Vertical Lines",   "Vertical Lines");
    trans[CircleOut]       = i18nc("Transition: Circle Out",       "Circle Out");
    trans[MultiCircleOut]  = i18nc("Transition: Multi-Circle Out", "Multi-Circle Out");
    trans[SpiralIn]        = i18nc("Transition: Spiral In",        "Spiral In");
    trans[Blobs]           = i18nc("Transition: Blobs",            "Blobs");
    trans[Fade]            = i18nc("Transition: Fade",             "Fade");
    trans[SlideL2R]        = i18nc("Transition: SlideL2R",         "Slide Left to Right");
    trans[SlideR2L]        = i18nc("Transition: SlideR2L",         "Slide Right to Left");
    trans[SlideT2B]        = i18nc("Transition: SlideT2B",         "Slide Top to Bottom");
    trans[SlideB2T]        = i18nc("Transition: SlideB2T",         "Slide Bottom to Top");
    trans[PushL2R]         = i18nc("Transition: PushL2R",          "Push Left to Right");
    trans[PushR2L]         = i18nc("Transition: PushR2L",          "Push Right to Left");
    trans[PushT2B]         = i18nc("Transition: PushT2B",          "Push Top to Bottom");
    trans[PushB2T]         = i18nc("Transition: PushB2T",          "Push Bottom to Top");
    trans[SwapL2R]         = i18nc("Transition: SwapL2R",          "Swap Left to Right");
    trans[SwapR2L]         = i18nc("Transition: SwapR2L",          "Swap Right to Left");
    trans[SwapT2B]         = i18nc("Transition: SwapT2B",          "Swap Top to Bottom");
    trans[SwapB2T]         = i18nc("Transition: SwapB2T",          "Swap Bottom to Top");
    trans[BlurIn]          = i18nc("Transition: BlurIn",           "Blur In");
    trans[BlurOut]         = i18nc("Transition: BlurOut",          "Blur Out");
    trans[DiagonalTLBR]    = i18nc("Transition: DiagonalTLBR",     "Diagonal Top-Left to Bottom-Right");
    trans[DiagonalTRBL]    = i18nc("Transition: DiagonalTRBL",     "Diagonal Top-Right to Bottom-Left");
    trans[DiagonalBLTR]    = i18nc("Transition: DiagonalBLTR",     "Diagonal Bottom-Left to Top-Right");
    trans[DiagonalBRTL]    = i18nc("Transition: DiagonalBRTL",     "Diagonal Bottom-Right to Top-Left");
    trans[MultiPhotoGrid]  = i18nc("Transition: MultiPhotoGrid",   "Multi-Photo Collage");
    trans[StampEdge]       = i18nc("Transition: StampEdge",        "Postage Stamp Edge");
    trans[Random]          = i18nc("Transition: Random Effect",    "Random");

    return trans;
}

namespace
{

QString resolveFFmpegForTransitions(const QString& hint)
{
    if (!hint.isEmpty() && QFileInfo::exists(hint))
    {
        return hint;
    }

    const QString found = QStandardPaths::findExecutable(QLatin1String("ffmpeg"));

    if (!found.isEmpty())
    {
        return found;
    }

#ifdef Q_OS_MACOS
    const QString craftFfmpeg = QLatin1String("/Users/jordan/CraftRoot/bin/ffmpeg");

    if (QFileInfo::exists(craftFfmpeg))
    {
        return craftFfmpeg;
    }
#endif

    return QString();
}

void applyFfmpegEnv(QProcess& proc, const QString& ffmpegBin)
{
#ifdef Q_OS_MACOS
    const QString binDir = QFileInfo(ffmpegBin).absolutePath();
    const QString libDir = QDir(binDir).filePath(QLatin1String("../lib"));

    if (QFileInfo::exists(libDir))
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString prev      = env.value(QLatin1String("DYLD_LIBRARY_PATH"));
        const QString canonical = QDir(libDir).canonicalPath();
        env.insert(QLatin1String("DYLD_LIBRARY_PATH"),
                   prev.isEmpty() ? canonical : (canonical + QLatin1Char(':') + prev));
        proc.setProcessEnvironment(env);
    }
#else
    Q_UNUSED(proc);
    Q_UNUSED(ffmpegBin);
#endif
}

QString prettyXfadeName(const QString& raw)
{
    static const QHash<QString, QString> labels =
    {
        { QLatin1String("fadeblack"),   i18nc("FFmpeg xfade", "Fade Through Black") },
        { QLatin1String("fadewhite"),   i18nc("FFmpeg xfade", "Fade Through White") },
        { QLatin1String("fadegrays"),   i18nc("FFmpeg xfade", "Fade Through Grayscale") },
        { QLatin1String("fadefast"),    i18nc("FFmpeg xfade", "Fast Fade") },
        { QLatin1String("fadeslow"),    i18nc("FFmpeg xfade", "Slow Fade") },
        { QLatin1String("radial"),      i18nc("FFmpeg xfade", "Radial Wipe") },
        { QLatin1String("circlecrop"),  i18nc("FFmpeg xfade", "Circle Crop") },
        { QLatin1String("rectcrop"),    i18nc("FFmpeg xfade", "Rectangle Crop") },
        { QLatin1String("distance"),    i18nc("FFmpeg xfade", "Distance Morph") },
        { QLatin1String("circleopen"),  i18nc("FFmpeg xfade", "Circle Open") },
        { QLatin1String("circleclose"), i18nc("FFmpeg xfade", "Circle Close") },
        { QLatin1String("vertopen"),    i18nc("FFmpeg xfade", "Vertical Curtain Open") },
        { QLatin1String("vertclose"),   i18nc("FFmpeg xfade", "Vertical Curtain Close") },
        { QLatin1String("horzopen"),    i18nc("FFmpeg xfade", "Horizontal Curtain Open") },
        { QLatin1String("horzclose"),   i18nc("FFmpeg xfade", "Horizontal Curtain Close") },
        { QLatin1String("dissolve"),    i18nc("FFmpeg xfade", "Random Dissolve") },
        { QLatin1String("pixelize"),    i18nc("FFmpeg xfade", "Pixelize") },
        { QLatin1String("hblur"),       i18nc("FFmpeg xfade", "Horizontal Blur") },
        { QLatin1String("squeezeh"),    i18nc("FFmpeg xfade", "Horizontal Squeeze") },
        { QLatin1String("squeezev"),    i18nc("FFmpeg xfade", "Vertical Squeeze") },
        { QLatin1String("zoomin"),      i18nc("FFmpeg xfade", "Zoom In") },
        { QLatin1String("smoothleft"),  i18nc("FFmpeg xfade", "Smooth Left") },
        { QLatin1String("smoothright"), i18nc("FFmpeg xfade", "Smooth Right") },
        { QLatin1String("smoothup"),    i18nc("FFmpeg xfade", "Smooth Up") },
        { QLatin1String("smoothdown"),  i18nc("FFmpeg xfade", "Smooth Down") },
        { QLatin1String("hlslice"),     i18nc("FFmpeg xfade", "Horizontal Left Slice") },
        { QLatin1String("hrslice"),     i18nc("FFmpeg xfade", "Horizontal Right Slice") },
        { QLatin1String("vuslice"),     i18nc("FFmpeg xfade", "Vertical Up Slice") },
        { QLatin1String("vdslice"),     i18nc("FFmpeg xfade", "Vertical Down Slice") },
        { QLatin1String("hlwind"),      i18nc("FFmpeg xfade", "Horizontal Left Wind") },
        { QLatin1String("hrwind"),      i18nc("FFmpeg xfade", "Horizontal Right Wind") },
        { QLatin1String("vuwind"),      i18nc("FFmpeg xfade", "Vertical Up Wind") },
        { QLatin1String("vdwind"),      i18nc("FFmpeg xfade", "Vertical Down Wind") },
        { QLatin1String("coverleft"),   i18nc("FFmpeg xfade", "Cover Left") },
        { QLatin1String("coverright"),  i18nc("FFmpeg xfade", "Cover Right") },
        { QLatin1String("coverup"),     i18nc("FFmpeg xfade", "Cover Up") },
        { QLatin1String("coverdown"),   i18nc("FFmpeg xfade", "Cover Down") },
        { QLatin1String("revealleft"),  i18nc("FFmpeg xfade", "Reveal Left") },
        { QLatin1String("revealright"), i18nc("FFmpeg xfade", "Reveal Right") },
        { QLatin1String("revealup"),    i18nc("FFmpeg xfade", "Reveal Up") },
        { QLatin1String("revealdown"),  i18nc("FFmpeg xfade", "Reveal Down") },
        { QLatin1String("wipetl"),      i18nc("FFmpeg xfade", "Wipe Top-Left") },
        { QLatin1String("wipetr"),      i18nc("FFmpeg xfade", "Wipe Top-Right") },
        { QLatin1String("wipebl"),      i18nc("FFmpeg xfade", "Wipe Bottom-Left") },
        { QLatin1String("wipebr"),      i18nc("FFmpeg xfade", "Wipe Bottom-Right") }
    };

    if (labels.contains(raw))
    {
        return labels.value(raw);
    }

    QString out = raw;

    if (!out.isEmpty())
    {
        out[0] = out[0].toUpper();
    }

    return out;
}

} // anonymous namespace

QList<TransitionMngr::SystemTransitionInfo> TransitionMngr::discoverSystemTransitions(const QString& ffmpegPath)
{
    QList<SystemTransitionInfo> result;
    QSet<QString> seenIds;

    // 1. Discover built-in FFmpeg xfade transitions dynamically from the system binary
    const QString ffmpegBin = resolveFFmpegForTransitions(ffmpegPath);

    if (!ffmpegBin.isEmpty())
    {
        QProcess proc;
        applyFfmpegEnv(proc, ffmpegBin);
        proc.start(ffmpegBin, QStringList() << QLatin1String("-hide_banner")
                                            << QLatin1String("-h")
                                            << QLatin1String("filter=xfade"));

        if (proc.waitForFinished(4000) && proc.exitCode() == 0)
        {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput());
            static const QSet<QString> skipDup =
            {
                QLatin1String("custom"), QLatin1String("fade"),
                QLatin1String("wipeleft"), QLatin1String("wiperight"),
                QLatin1String("wipeup"), QLatin1String("wipedown"),
                QLatin1String("slideleft"), QLatin1String("slideright"),
                QLatin1String("slideup"), QLatin1String("slidedown"),
                QLatin1String("diagtl"), QLatin1String("diagtr"),
                QLatin1String("diagbl"), QLatin1String("diagbr")
            };
            static const QRegularExpression rx(QStringLiteral("^\\s{5}([a-z0-9_]+)\\s+(-?\\d+)\\s+"));
            const QStringList lines = out.split(QLatin1Char('\n'));

            for (const QString& line : lines)
            {
                const QRegularExpressionMatch m = rx.match(line);

                if (!m.hasMatch())
                {
                    continue;
                }

                const QString key = m.captured(1);

                if (skipDup.contains(key))
                {
                    continue;
                }

                const QString extId = QLatin1String("xfade:") + key;

                if (!seenIds.contains(extId))
                {
                    seenIds.insert(extId);
                    SystemTransitionInfo info;
                    info.id     = extId;
                    info.name   = i18nc("External FFmpeg Transition", "[FFmpeg] %1", prettyXfadeName(key));
                    info.source = QLatin1String("ffmpeg-xfade");
                    result.append(info);
                }
            }
        }
    }

    // 2. Auto-discover external JSON transition plugin manifests
    QStringList pluginDirs = QStandardPaths::locateAll(
        QStandardPaths::AppLocalDataLocation, QLatin1String("transition_plugins"), QStandardPaths::LocateDirectory);
    pluginDirs << QStandardPaths::locateAll(
        QStandardPaths::GenericDataLocation, QLatin1String("digikam/transition_plugins"), QStandardPaths::LocateDirectory);

    for (const QString& dirPath : std::as_const(pluginDirs))
    {
        const QDir dir(dirPath);
        const QStringList files = dir.entryList(QStringList() << QLatin1String("*.json"), QDir::Files);

        for (const QString& fn : files)
        {
            QFile f(dir.filePath(fn));

            if (!f.open(QIODevice::ReadOnly))
            {
                continue;
            }

            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            QJsonArray arr;

            if (doc.isArray())
            {
                arr = doc.array();
            }
            else if (doc.isObject())
            {
                const QJsonObject obj = doc.object();

                if (obj.contains(QLatin1String("transitions")) && obj.value(QLatin1String("transitions")).isArray())
                {
                    arr = obj.value(QLatin1String("transitions")).toArray();
                }
                else
                {
                    arr.append(obj);
                }
            }

            for (const QJsonValue& val : arr)
            {
                if (!val.isObject())
                {
                    continue;
                }

                const QJsonObject item = val.toObject();
                const QString id       = item.value(QLatin1String("id")).toString();
                const QString name     = item.value(QLatin1String("name")).toString();

                if (id.isEmpty() || name.isEmpty() || seenIds.contains(id))
                {
                    continue;
                }

                seenIds.insert(id);
                SystemTransitionInfo info;
                info.id     = id;
                info.name   = i18nc("External Plugin Transition", "[Plugin] %1", name);
                info.source = item.value(QLatin1String("source")).toString(QLatin1String("plugin"));
                result.append(info);
            }
        }
    }

    return result;
}

int TransitionMngr::Private::transitionExternal(bool aInit)
{
    if (aInit)
    {
        eff_externalFrames.clear();
        eff_externalIndex = 0;

        QString xfadeName;

        if (eff_externalId.startsWith(QLatin1String("xfade:")))
        {
            xfadeName = eff_externalId.mid(6);
        }

        const QString ffmpegBin = resolveFFmpegForTransitions(eff_ffmpegPath);

        if (!xfadeName.isEmpty() && !ffmpegBin.isEmpty() && !eff_inImage.isNull() && !eff_outImage.isNull())
        {
            QTemporaryDir tmpDir;

            if (tmpDir.isValid())
            {
                const QString inPath  = tmpDir.filePath(QLatin1String("in.png"));
                const QString outPath = tmpDir.filePath(QLatin1String("out.png"));
                eff_inImage.save(inPath, "PNG");
                eff_outImage.save(outPath, "PNG");

                const QString filter = QString::fromLatin1(
                    "[0:v][1:v]xfade=transition=%1:duration=1:offset=0,format=rgba").arg(xfadeName);

                QProcess proc;
                applyFfmpegEnv(proc, ffmpegBin);
                proc.start(ffmpegBin, QStringList()
                    << QLatin1String("-y")
                    << QLatin1String("-loop") << QLatin1String("1") << QLatin1String("-t") << QLatin1String("1")
                    << QLatin1String("-i") << inPath
                    << QLatin1String("-loop") << QLatin1String("1") << QLatin1String("-t") << QLatin1String("1")
                    << QLatin1String("-i") << outPath
                    << QLatin1String("-filter_complex") << filter
                    << QLatin1String("-r") << QLatin1String("25")
                    << QLatin1String("-f") << QLatin1String("image2pipe")
                    << QLatin1String("-vcodec") << QLatin1String("png")
                    << QLatin1String("pipe:1"));

                if (proc.waitForFinished(15000) && proc.exitCode() == 0)
                {
                    const QByteArray raw       = proc.readAllStandardOutput();
                    const QByteArray pngMagic  = QByteArray::fromHex("89504e470d0a1a0a");
                    qsizetype pos              = raw.indexOf(pngMagic);

                    while (pos >= 0)
                    {
                        const qsizetype next = raw.indexOf(pngMagic, pos + pngMagic.size());
                        const QByteArray chunk = (next > pos)
                                                     ? raw.mid(pos, next - pos)
                                                     : raw.mid(pos);
                        QImage frame;

                        if (frame.loadFromData(chunk, "PNG") && !frame.isNull())
                        {
                            eff_externalFrames.append(frame.convertToFormat(QImage::Format_ARGB32));
                        }

                        pos = next;
                    }
                }
            }
        }

        // Graceful cross-fade fallback if external renderer produced no frames
        if (eff_externalFrames.isEmpty())
        {
            const int steps = 20;

            for (int s = 1; s <= steps; ++s)
            {
                QImage blended = eff_inImage.convertToFormat(QImage::Format_ARGB32);
                QPainter p(&blended);
                p.setOpacity(static_cast<qreal>(s) / static_cast<qreal>(steps));
                p.drawImage(0, 0, eff_outImage);
                p.end();
                eff_externalFrames.append(blended);
            }
        }
    }

    if (eff_externalIndex >= eff_externalFrames.size())
    {
        eff_curFrame = eff_outImage;
        eff_externalFrames.clear();
        return -1;
    }

    eff_curFrame = eff_externalFrames.at(eff_externalIndex++);
    return (eff_externalIndex >= eff_externalFrames.size()) ? -1 : 40;
}

} // namespace Digikam
