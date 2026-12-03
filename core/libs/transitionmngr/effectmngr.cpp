/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-24
 * Description : video frame effects manager.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "effectmngr_p.h"

// Qt includes

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRadialGradient>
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

EffectMngr::EffectMngr()
    : d(new Private)
{
}

EffectMngr::~EffectMngr()
{
    delete d;
}

void EffectMngr::setOutputSize(const QSize& size)
{
    d->eff_outSize  = size;
    d->eff_curFrame = QImage(d->eff_outSize, QImage::Format_ARGB32);
    d->eff_curFrame.fill(Qt::black);
}

void EffectMngr::setEffect(EffectType type)
{
    if (type == Random)
    {
        d->eff_curEffect = d->getRandomEffect();
    }
    else
    {
        d->eff_curEffect = type;
    }

    d->eff_isRunning = false;
}

void EffectMngr::setExternalEffect(const QString& externalId, const QString& ffmpegPath)
{
    d->eff_externalId = externalId;
    d->eff_ffmpegPath = ffmpegPath;
    d->eff_curEffect  = External;
    d->eff_isRunning  = false;
}

void EffectMngr::setImage(const QImage& img)
{
    d->eff_image = img;
}

void EffectMngr::setFrames(int ifrms)
{
    d->eff_imgFrames = ifrms;
}

QImage EffectMngr::currentFrame(int& tmout)
{
    if (!d->eff_isRunning)
    {
        d->eff_curFrame  = d->eff_image;
        tmout            = (this->d->*d->eff_effectList[d->eff_curEffect])(true);
        d->eff_isRunning = true;
    }
    else
    {
        tmout = (this->d->*d->eff_effectList[d->eff_curEffect])(false);
    }

    if (tmout == -1)
    {
        d->eff_isRunning = false;
    }

    return d->eff_curFrame;
}

QMap<EffectMngr::EffectType, QString> EffectMngr::effectNames()
{
    QMap<EffectType, QString> eff;

    eff[None]            = i18nc("Effect: No Effect",       "None");
    eff[KenBurnsZoomIn]  = i18nc("Effect: KenBurnsZoomIn",  "Ken Burns - Camera Zoom In");
    eff[KenBurnsZoomOut] = i18nc("Effect: KenBurnsZoomOut", "Ken Burns - Camera Zoom Out");
    eff[KenBurnsPanLR]   = i18nc("Effect: KenBurnsPanLR",   "Ken Burns - Camera Pan Left to Right");
    eff[KenBurnsPanRL]   = i18nc("Effect: KenBurnsPanRL",   "Ken Burns - Camera Pan Right to Left");
    eff[KenBurnsPanTB]        = i18nc("Effect: KenBurnsPanTB",        "Ken Burns - Camera Pan Top to Bottom");
    eff[KenBurnsPanBT]        = i18nc("Effect: KenBurnsPanBT",        "Ken Burns - Camera Pan Bottom to Top");
    eff[KenBurnsZoomInDiagTL] = i18nc("Effect: KenBurnsZoomInDiagTL", "Ken Burns - Zoom In Diagonal Top-Left");
    eff[KenBurnsZoomInDiagBR] = i18nc("Effect: KenBurnsZoomInDiagBR", "Ken Burns - Zoom In Diagonal Bottom-Right");
    eff[KenBurnsSwingLR]      = i18nc("Effect: KenBurnsSwingLR",      "Ken Burns - Gentle Swing Left-Right");
    eff[KenBurnsPulse]        = i18nc("Effect: KenBurnsPulse",        "Ken Burns - Breathing Pulse");
    eff[VignetteWarm]         = i18nc("Effect: VignetteWarm",         "Warm Vignette");
    eff[SepiaTone]            = i18nc("Effect: SepiaTone",            "Classic Sepia Tone");
    eff[BlackAndWhite]        = i18nc("Effect: BlackAndWhite",        "Classic Black & White");
    eff[Random]               = i18nc("Effect: Random Effect",        "Random");

    return eff;
}

namespace
{

QString resolveFFmpegForEffects(const QString& hint)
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

void applyFfmpegEnvForEffects(QProcess& proc, const QString& ffmpegBin)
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

QSet<QString> probeFfmpegFilters(const QString& ffmpegBin)
{
    QSet<QString> available;

    if (ffmpegBin.isEmpty())
    {
        return available;
    }

    QProcess proc;
    applyFfmpegEnvForEffects(proc, ffmpegBin);
    proc.start(ffmpegBin, QStringList() << QLatin1String("-hide_banner")
                                        << QLatin1String("-filters"));

    if (proc.waitForFinished(4000) && proc.exitCode() == 0)
    {
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        static const QRegularExpression rx(QStringLiteral("^\\s*[T\\.][S\\.][C\\.]?\\s+([a-z0-9_]+)\\s+V->V\\s+"));
        const QStringList lines = out.split(QLatin1Char('\n'));

        for (const QString& line : lines)
        {
            const QRegularExpressionMatch m = rx.match(line);

            if (m.hasMatch())
            {
                available.insert(m.captured(1));
            }
        }
    }

    return available;
}

} // anonymous namespace

QList<EffectMngr::SystemEffectInfo> EffectMngr::discoverSystemEffects(const QString& ffmpegPath)
{
    QList<SystemEffectInfo> result;
    QSet<QString> seenIds;

    // 1. Discover available FFmpeg video filters dynamically from the system binary
    const QString ffmpegBin        = resolveFFmpegForEffects(ffmpegPath);
    const QSet<QString> avFilters  = probeFfmpegFilters(ffmpegBin);

    struct PresetDef
    {
        const char* requiredFilter;
        const char* id;
        const char* label;
        const char* vfFilter;
    };

    static const PresetDef presets[] =
    {
        { "vignette",          "ffeff:vignette",    "[FFmpeg] Soft Dark Vignette",   "vignette=PI/4" },
        { "gblur",             "ffeff:dreamy",      "[FFmpeg] Soft Dreamy Glow",     "gblur=sigma=2.5" },
        { "unsharp",           "ffeff:crisp",       "[FFmpeg] Crisp Sharpen",        "unsharp=5:5:1.0:5:5:0.0" },
        { "eq",                "ffeff:vivid",       "[FFmpeg] Vivid Contrast",       "eq=contrast=1.15:saturation=1.25" },
        { "colorchannelmixer", "ffeff:vintage",     "[FFmpeg] Vintage Warm Film",    "colorchannelmixer=.393:.769:.189:0:.349:.686:.168:0:.272:.534:.131" },
        { "hue",               "ffeff:coolblue",    "[FFmpeg] Cool Cinematic Tint",  "hue=h=15:s=1.1" },
        { "monochrome",        "ffeff:mono",        "[FFmpeg] High-Contrast Mono",   "monochrome" },
        { "edgedetect",        "ffeff:sketch",      "[FFmpeg] Artistic Sketch Edge", "edgedetect=low=0.1:high=0.3" },
        { "negate",            "ffeff:negative",    "[FFmpeg] Film Negative",        "negate" },
        { "convolution",       "ffeff:emboss",      "[FFmpeg] Relief Emboss",        "convolution=-2 -1 0 -1 1 1 0 1 2:-2 -1 0 -1 1 1 0 1 2:-2 -1 0 -1 1 1 0 1 2:-2 -1 0 -1 1 1 0 1 2" }
    };

    for (const auto& p : presets)
    {
        if (avFilters.contains(QLatin1String(p.requiredFilter)))
        {
            const QString id = QLatin1String(p.id);
            seenIds.insert(id);
            SystemEffectInfo info;
            info.id       = id;
            info.name     = i18nc("External FFmpeg Effect", p.label);
            info.vfFilter = QLatin1String(p.vfFilter);
            info.source   = QLatin1String("ffmpeg-filter");
            result.append(info);
        }
    }

    // 2. Auto-discover external JSON effect plugin manifests
    QStringList pluginDirs = QStandardPaths::locateAll(
        QStandardPaths::AppLocalDataLocation, QLatin1String("effect_plugins"), QStandardPaths::LocateDirectory);
    pluginDirs << QStandardPaths::locateAll(
        QStandardPaths::GenericDataLocation, QLatin1String("digikam/effect_plugins"), QStandardPaths::LocateDirectory);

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

                if (obj.contains(QLatin1String("effects")) && obj.value(QLatin1String("effects")).isArray())
                {
                    arr = obj.value(QLatin1String("effects")).toArray();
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
                const QString vf       = item.value(QLatin1String("ffmpeg_vf")).toString();

                if (id.isEmpty() || name.isEmpty() || vf.isEmpty() || seenIds.contains(id))
                {
                    continue;
                }

                seenIds.insert(id);
                SystemEffectInfo info;
                info.id       = id;
                info.name     = i18nc("External Plugin Effect", "[Plugin] %1", name);
                info.vfFilter = vf;
                info.source   = item.value(QLatin1String("source")).toString(QLatin1String("plugin"));
                result.append(info);
            }
        }
    }

    return result;
}

QString EffectMngr::ffmpegFilterForExternalEffect(const QString& externalId, const QString& ffmpegPath)
{
    if (externalId.isEmpty())
    {
        return QString();
    }

    const QList<SystemEffectInfo> list = discoverSystemEffects(ffmpegPath);

    for (const auto& info : list)
    {
        if (info.id == externalId)
        {
            return info.vfFilter;
        }
    }

    return QString();
}

int EffectMngr::Private::effectKenBurnsZoomInDiagTL(bool aInit)
{
    if (aInit)
    {
        eff_step = 0;
    }

    const qreal t     = static_cast<qreal>(eff_step) / qMax(1, eff_imgFrames);
    const qreal scale = 1.0 + 0.14 * t;
    const qreal w     = eff_image.width()  / scale;
    const qreal h     = eff_image.height() / scale;
    const qreal x     = (eff_image.width()  - w) * 0.25 * t;
    const qreal y     = (eff_image.height() - h) * 0.25 * t;
    updateCurrentFrame(QRectF(x, y, w, h));

    return (++eff_step >= eff_imgFrames) ? -1 : 40;
}

int EffectMngr::Private::effectKenBurnsZoomInDiagBR(bool aInit)
{
    if (aInit)
    {
        eff_step = 0;
    }

    const qreal t     = static_cast<qreal>(eff_step) / qMax(1, eff_imgFrames);
    const qreal scale = 1.0 + 0.14 * t;
    const qreal w     = eff_image.width()  / scale;
    const qreal h     = eff_image.height() / scale;
    const qreal x     = (eff_image.width()  - w) * (1.0 - 0.25 * t);
    const qreal y     = (eff_image.height() - h) * (1.0 - 0.25 * t);
    updateCurrentFrame(QRectF(x, y, w, h));

    return (++eff_step >= eff_imgFrames) ? -1 : 40;
}

int EffectMngr::Private::effectKenBurnsSwingLR(bool aInit)
{
    if (aInit)
    {
        eff_step = 0;
    }

    const qreal t     = static_cast<qreal>(eff_step) / qMax(1, eff_imgFrames);
    const qreal scale = 1.12;
    const qreal w     = eff_image.width()  / scale;
    const qreal h     = eff_image.height() / scale;
    const qreal sway  = 0.5 + 0.45 * std::sin(t * 3.14159265 * 2.0);
    const qreal x     = (eff_image.width()  - w) * sway;
    const qreal y     = (eff_image.height() - h) * 0.5;
    updateCurrentFrame(QRectF(x, y, w, h));

    return (++eff_step >= eff_imgFrames) ? -1 : 40;
}

int EffectMngr::Private::effectKenBurnsPulse(bool aInit)
{
    if (aInit)
    {
        eff_step = 0;
    }

    const qreal t     = static_cast<qreal>(eff_step) / qMax(1, eff_imgFrames);
    const qreal scale = 1.0 + 0.12 * std::sin(t * 3.14159265);
    const qreal w     = eff_image.width()  / scale;
    const qreal h     = eff_image.height() / scale;
    const qreal x     = (eff_image.width()  - w) * 0.5;
    const qreal y     = (eff_image.height() - h) * 0.5;
    updateCurrentFrame(QRectF(x, y, w, h));

    return (++eff_step >= eff_imgFrames) ? -1 : 40;
}

int EffectMngr::Private::effectVignetteWarm(bool aInit)
{
    Q_UNUSED(aInit);
    QImage out = eff_image.scaled(eff_outSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_ARGB32);
    QPainter p(&out);
    QRadialGradient grad(out.width() * 0.5, out.height() * 0.5, qMax(out.width(), out.height()) * 0.65);
    grad.setColorAt(0.0, QColor(255, 220, 175, 22));
    grad.setColorAt(0.65, QColor(0, 0, 0, 0));
    grad.setColorAt(1.0, QColor(10, 5, 0, 145));
    p.fillRect(out.rect(), grad);
    p.end();
    eff_curFrame = out;
    return -1;
}

int EffectMngr::Private::effectSepiaTone(bool aInit)
{
    Q_UNUSED(aInit);
    QImage out = eff_image.scaled(eff_outSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_ARGB32);

    for (int y = 0; y < out.height(); ++y)
    {
        QRgb* const line = reinterpret_cast<QRgb*>(out.scanLine(y));

        for (int x = 0; x < out.width(); ++x)
        {
            const int r = qRed(line[x]);
            const int g = qGreen(line[x]);
            const int b = qBlue(line[x]);
            const int nr = qMin(255, qRound(0.393 * r + 0.769 * g + 0.189 * b));
            const int ng = qMin(255, qRound(0.349 * r + 0.686 * g + 0.168 * b));
            const int nb = qMin(255, qRound(0.272 * r + 0.534 * g + 0.131 * b));
            line[x] = qRgba(nr, ng, nb, qAlpha(line[x]));
        }
    }

    eff_curFrame = out;
    return -1;
}

int EffectMngr::Private::effectBlackAndWhite(bool aInit)
{
    Q_UNUSED(aInit);
    eff_curFrame = eff_image.scaled(eff_outSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_Grayscale8)
                            .convertToFormat(QImage::Format_ARGB32);
    return -1;
}

int EffectMngr::Private::effectExternal(bool aInit)
{
    if (aInit)
    {
        eff_externalFrames.clear();
        eff_externalIndex = 0;

        const QString vf        = EffectMngr::ffmpegFilterForExternalEffect(eff_externalId, eff_ffmpegPath);
        const QString ffmpegBin = resolveFFmpegForEffects(eff_ffmpegPath);

        if (!vf.isEmpty() && !ffmpegBin.isEmpty() && !eff_image.isNull())
        {
            QTemporaryDir tmpDir;

            if (tmpDir.isValid())
            {
                const QString inPath = tmpDir.filePath(QLatin1String("in.png"));
                eff_image.scaled(eff_outSize, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(inPath, "PNG");

                QProcess proc;
                applyFfmpegEnvForEffects(proc, ffmpegBin);
                proc.start(ffmpegBin, QStringList()
                    << QLatin1String("-y")
                    << QLatin1String("-i") << inPath
                    << QLatin1String("-vf") << (vf + QLatin1String(",format=rgba"))
                    << QLatin1String("-frames:v") << QLatin1String("1")
                    << QLatin1String("-f") << QLatin1String("image2pipe")
                    << QLatin1String("-vcodec") << QLatin1String("png")
                    << QLatin1String("pipe:1"));

                if (proc.waitForFinished(8000) && proc.exitCode() == 0)
                {
                    QImage rendered;

                    if (rendered.loadFromData(proc.readAllStandardOutput(), "PNG") && !rendered.isNull())
                    {
                        eff_externalFrames.append(rendered.convertToFormat(QImage::Format_ARGB32));
                    }
                }
            }
        }

        if (eff_externalFrames.isEmpty())
        {
            eff_externalFrames.append(eff_image.scaled(eff_outSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                               .convertToFormat(QImage::Format_ARGB32));
        }
    }

    eff_curFrame = eff_externalFrames.constFirst();
    return -1;
}

} // namespace Digikam
