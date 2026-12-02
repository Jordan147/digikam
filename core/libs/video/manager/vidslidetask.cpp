/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-25
 * Description : a tool to generate video slideshow frames from images.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "vidslidetask.h"

// C++ includes

#include <cmath>

// Qt includes

#include <QDir>
#include <QString>
#include <QStringList>
#include <QImage>
#include <QSize>
#include <QPainter>
#include <QFileInfo>
#include <QFile>
#include <QIODevice>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVector>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "digikam_debug.h"
#include "digikam_config.h"
#include "frameutils.h"
#include "frameosd.h"
#include "dfileoperations.h"
#include "transitionmngr.h"
#include "effectmngr.h"
#include "vidslidematerialcache.h"

namespace Digikam
{

namespace
{

struct SlideSegment
{
    enum Kind
    {
        Prologue = 0,
        Preface,
        Photo,
        Video
    };

    Kind    kind   = Photo;
    QString title;
    QString filePath;
    int     frames = 0;
};

QList<SlideSegment> buildSegments(const VidSlideSettings* const settings)
{
    QList<SlideSegment> segments;

    if (settings->enablePrologue)
    {
        QString proTitle = settings->prologueTitle.trimmed();

        if (proTitle.isEmpty())
        {
            proTitle = settings->detectTopLevelName();
        }

        if (!proTitle.isEmpty())
        {
            SlideSegment pro;
            pro.kind   = SlideSegment::Prologue;
            pro.title  = proTitle;
            pro.frames = qMax(1, settings->titleFrames);
            segments.append(pro);
        }
    }

    const QString rootDir        = settings->detectRootDirectory();
    const QStringList sortedSubs = settings->detectSubdirectories();
    QList<QUrl> orderedUrls;

    if (sortedSubs.isEmpty())
    {
        orderedUrls = settings->inputImages;
    }
    else
    {
        QHash<QString, QList<QUrl>> grouped;
        grouped.reserve(sortedSubs.size() + 1);

        for (const QUrl& url : settings->inputImages)
        {
            grouped[settings->subdirectoryForUrl(url, rootDir)].append(url);
        }

        for (const QString& sub : sortedSubs)
        {
            orderedUrls.append(grouped.value(sub));
        }

        orderedUrls.append(grouped.value(QString()));
    }

    QString lastSubdir = QStringLiteral("\x01__UNSET__");

    for (const QUrl& url : orderedUrls)
    {
        const QString filePath = url.toLocalFile();

        if (filePath.isEmpty())
        {
            continue;
        }

        const QString sub = settings->subdirectoryForUrl(url, rootDir);

        if (sub != lastSubdir)
        {
            lastSubdir = sub;

            if (settings->enableSubdirPrefaces && !sub.isEmpty())
            {
                VidSlideSettings::SubdirPreface pref = settings->subdirPrefaces.value(sub);

                if (!settings->subdirPrefaces.contains(sub))
                {
                    pref.enabled = true;
                    pref.title   = QFileInfo(sub).fileName();
                }

                if (pref.enabled && !pref.title.trimmed().isEmpty())
                {
                    SlideSegment pre;
                    pre.kind     = SlideSegment::Preface;
                    pre.title    = pref.title.trimmed();
                    pre.filePath = sub;
                    pre.frames   = qMax(1, settings->titleFrames);
                    segments.append(pre);
                }
            }
        }

        SlideSegment item;
        const bool isVid = (settings->enableVideoClips && VidSlideSettings::isVideoFile(filePath));
        item.kind        = isVid ? SlideSegment::Video : SlideSegment::Photo;
        item.title       = QFileInfo(filePath).fileName();
        item.filePath    = filePath;

        if (isVid)
        {
            const int framesPerClip = qMax(1, qRound(settings->videoClipSeconds * settings->videoFrameRate()));
            item.frames             = framesPerClip * qMax(1, settings->videoClipCount);
        }
        else
        {
            item.frames = qMax(1, settings->imgFrames);
        }

        segments.append(item);
    }

    return segments;
}

double scoreFrameVisualInterest(const QImage& cur, const QImage& prev)
{
    if (cur.isNull())
    {
        return -1.0;
    }

    const QImage thumb = cur.scaled(32, 18, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                            .convertToFormat(QImage::Format_Grayscale8);
    const int n = thumb.width() * thumb.height();

    if (n <= 0)
    {
        return 0.0;
    }

    const uchar* bits = thumb.constBits();
    double sum = 0.0;

    for (int i = 0; i < n; ++i)
    {
        sum += bits[i];
    }

    const double mean = sum / n;
    double var = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const double diff = bits[i] - mean;
        var += diff * diff;
    }

    const double stddev = std::sqrt(var / n);
    double motionDelta  = 0.0;

    if (!prev.isNull() && prev.size() == thumb.size())
    {
        const uchar* prevBits = prev.constBits();
        double diffSum = 0.0;

        for (int i = 0; i < n; ++i)
        {
            diffSum += std::abs(static_cast<int>(bits[i]) - static_cast<int>(prevBits[i]));
        }

        motionDelta = diffSum / n;
    }

    return stddev + (motionDelta * 1.5);
}

QString resolveFFprobeBinary(const QString& ffmpegPath)
{
    if (!ffmpegPath.isEmpty())
    {
        const QFileInfo fi(ffmpegPath);
        const QString sibling = fi.dir().filePath(
#ifdef Q_OS_WIN
            QLatin1String("ffprobe.exe")
#else
            QLatin1String("ffprobe")
#endif
        );

        if (QFileInfo::exists(sibling))
        {
            return sibling;
        }
    }

    return QLatin1String("ffprobe");
}

bool waitProcessWithCancel(QProcess& proc, int maxWaitMs, const bool& cancelled)
{
    QElapsedTimer timer;
    timer.start();

    while (proc.state() != QProcess::NotRunning)
    {
        if (cancelled)
        {
            proc.kill();
            proc.waitForFinished(1000);
            return false;
        }

        if (proc.waitForFinished(50))
        {
            return true;
        }

        if (timer.elapsed() >= maxWaitMs)
        {
            proc.kill();
            proc.waitForFinished(1000);
            return false;
        }
    }

    return true;
}

double probeVideoDurationSec(const QString& ffprobeBin, const QString& videoFile, const bool& cancelled)
{
    QProcess proc;
    proc.start(ffprobeBin, QStringList()
               << QLatin1String("-v") << QLatin1String("error")
               << QLatin1String("-show_entries") << QLatin1String("format=duration")
               << QLatin1String("-of") << QLatin1String("default=noprint_wrappers=1:nokey=1")
               << videoFile);

    if (!waitProcessWithCancel(proc, 10000, cancelled))
    {
        return 0.0;
    }

    bool ok = false;
    const double dur = QString::fromUtf8(proc.readAllStandardOutput()).trimmed().toDouble(&ok);
    return ok ? dur : 0.0;
}

QImage extractSingleFrameViaFFmpeg(const QString& ffmpegBin, const QString& videoFile, double sec, const bool& cancelled)
{
    QProcess proc;
    proc.start(ffmpegBin, QStringList()
               << QLatin1String("-ss") << QString::number(sec, 'f', 2)
               << QLatin1String("-i") << videoFile
               << QLatin1String("-vframes") << QLatin1String("1")
               << QLatin1String("-vf") << QLatin1String("scale=64:36")
               << QLatin1String("-f") << QLatin1String("image2pipe")
               << QLatin1String("-vcodec") << QLatin1String("png")
               << QLatin1String("pipe:1"));

    if (!waitProcessWithCancel(proc, 10000, cancelled))
    {
        return QImage();
    }

    QImage img;
    img.loadFromData(proc.readAllStandardOutput(), "PNG");
    return img;
}

QVector<QImage> extractStoryVideoFramesFFmpeg(const VidSlideSettings* const settings,
                                              const QString& videoFile,
                                              const QSize& outSize,
                                              int totalFrames,
                                              int clipCount,
                                              const bool& cancelled)
{
    QVector<QImage> result;

    if (totalFrames <= 0 || videoFile.isEmpty() || cancelled)
    {
        return result;
    }

    const QString ffmpegBin  = settings->ffmpegPath.isEmpty() ? QLatin1String("ffmpeg") : settings->ffmpegPath;
    const QString ffprobeBin = resolveFFprobeBinary(ffmpegBin);
    const int numClips       = qMax(1, clipCount);
    const double durationSec = probeVideoDurationSec(ffprobeBin, videoFile, cancelled);

    if (cancelled)
    {
        return result;
    }

    QVector<double> clipStarts(numClips, 0.0);

    if (durationSec > 1.5)
    {
        const double actLen = durationSec / numClips;
        QImage prevThumb;

        for (int act = 0; act < numClips && !cancelled; ++act)
        {
            const double actStart = act * actLen;
            double bestTs         = actStart + (actLen / 3.0);
            double bestScore      = -1.0;
            const int samples     = 4;

            for (int s = 0; s < samples && !cancelled; ++s)
            {
                const double candTs = actStart + ((actLen * (s + 1)) / (samples + 1));
                const QImage raw    = extractSingleFrameViaFFmpeg(ffmpegBin, videoFile, candTs, cancelled);

                if (raw.isNull())
                {
                    continue;
                }

                const QImage curThumb = raw.scaled(32, 18, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                           .convertToFormat(QImage::Format_Grayscale8);
                const double score = scoreFrameVisualInterest(raw, prevThumb);
                prevThumb = curThumb;

                if (score > bestScore)
                {
                    bestScore = score;
                    bestTs    = candTs;
                }
            }

            clipStarts[act] = bestTs;
        }
    }

    const int baseSegFrames = totalFrames / numClips;
    const int remFrames     = totalFrames % numClips;
    const qreal fps         = settings->videoFrameRate();
    QImage lastValid        = FrameUtils::makeFramedImage(QString(), outSize);

    for (int act = 0; act < numClips && !cancelled; ++act)
    {
        const int targetSegFrames = baseSegFrames + (act == numClips - 1 ? remFrames : 0);
        QTemporaryDir actTmp;

        if (actTmp.isValid())
        {
            QProcess proc;
            proc.start(ffmpegBin, QStringList()
                       << QLatin1String("-ss") << QString::number(clipStarts.at(act), 'f', 2)
                       << QLatin1String("-i") << videoFile
                       << QLatin1String("-vframes") << QString::number(targetSegFrames)
                       << QLatin1String("-r") << QString::number(fps, 'f', 2)
                       << QLatin1String("-f") << QLatin1String("image2")
                       << actTmp.filePath(QLatin1String("f_%05d.jpg")));

            if (!waitProcessWithCancel(proc, 60000, cancelled))
            {
                return result;
            }

            const QStringList extracted = QDir(actTmp.path()).entryList(
                QStringList() << QLatin1String("f_*.jpg"), QDir::Files, QDir::Name);

            for (int f = 0; f < targetSegFrames && !cancelled; ++f)
            {
                if (f < extracted.size())
                {
                    QImage raw(actTmp.filePath(extracted.at(f)));

                    if (!raw.isNull())
                    {
                        lastValid = FrameUtils::makeScaledImage(raw, outSize);
                    }
                }

                result.append(lastValid);
            }
        }
    }

    return result;
}

bool writeSlideFrame(const QImage& img,
                     const QString& tempDir,
                     int& frameId,
                     QTextStream& out)
{
    const QString framePath = tempDir +
        QString::fromLatin1("frame_%1").arg(frameId, 9, 10, QLatin1Char('0')) +
        QLatin1String(".jpg");

    const bool ok = img.save(framePath, "JPEG");

    if (!ok)
    {
        qCWarning(DIGIKAM_GENERAL_LOG) << "Cannot generate frame:" << framePath;
    }

    out << QString::fromUtf8("file '%1'").arg(QFileInfo(framePath).fileName()) << Qt::endl;
    ++frameId;
    return ok;
}

} // anonymous namespace

VidSlideTask::VidSlideTask(VidSlideSettings* const settings)
    : ActionJob()
{
    m_settings = settings;
}

VidSlideTask::~VidSlideTask()
{
    cancel();
}

void VidSlideTask::run()
{
    ActionJob::run();       // To customize thread name

    FrameOsd osd;

    int frameId           = 1;
    m_settings->filesList = m_settings->tempDir + QLatin1String("fileslist.txt");
    QFile fList(m_settings->filesList);

    if (!fList.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        qCWarning(DIGIKAM_GENERAL_LOG) << "Cannot create files list:" << m_settings->filesList;
    }

    QTextStream out(&fList);

    // ---------------------------------------------
    // Setup output video file

    QUrl dest       = QUrl::fromLocalFile(m_settings->outputDir);
    dest            = dest.adjusted(QUrl::StripTrailingSlash);
    dest.setPath(dest.path() + QLatin1Char('/') + QLatin1String("videoslideshow.") + m_settings->videoFormat());
    QString outFile = dest.toLocalFile();
    QFileInfo fi(outFile);

    if (fi.exists() && (m_settings->conflictRule != FileSaveConflictBox::OVERWRITE))
    {
        outFile = DFileOperations::getUniqueFileUrl(dest).toLocalFile();
    }

    QSize osize = m_settings->videoSize();

    // --------------------------------------------------------------
    // Setup Material Cache & Planned Segments

    const bool useCache = m_settings->enableMaterialCache && !m_settings->materialCacheDir().isEmpty();
    VidSlideMaterialCache cache(m_settings->materialCacheDir());

    if (useCache)
    {
        cache.loadManifest();

        if (!m_settings->discardedMaterials.isEmpty())
        {
            cache.pruneDiscarded(m_settings->discardedMaterials);
            m_settings->discardedMaterials.clear();
            Q_EMIT signalMessage(i18n("Pruned discarded cached materials."), false);
        }
    }

    const QList<SlideSegment> segments = buildSegments(m_settings);
    const int totalItems               = qMax(1, m_settings->inputImages.count());
    const qreal fps                    = qMax<qreal>(1.0, m_settings->videoFrameRate());
    int processedMedia                 = 0;

    QImage qiimg = FrameUtils::makeFramedImage(QString(), osize);
    QString prevCacheKey = QLatin1String("BLACK_START");
    int unsavedCacheOps  = 0;

    // --------------------------------------------------------------
    // Loop to encode frames with planned segments as temporary JPEG files

    TransitionMngr transmngr;
    transmngr.setOutputSize(osize);

    EffectMngr effmngr;
    effmngr.setOutputSize(osize);

    auto appendConcatFile = [&](const QString& absPath, double durationSec)
    {
        QString escaped = absPath;
        escaped.replace(QLatin1Char('\''), QLatin1String("'\\''"));
        out << QString::fromUtf8("file '%1'").arg(escaped) << Qt::endl;

        if (durationSec > 0.0)
        {
            out << QString::fromUtf8("duration %1").arg(durationSec, 0, 'f', 4) << Qt::endl;
        }
    };

    auto encodeTransition = [&](const QString& fromKey,
                                const QString& toKey,
                                const QImage& fromImg,
                                const QImage& toImg)
    {
        if (m_settings->transition == TransitionMngr::None)
        {
            return;
        }

        const QString transKey = VidSlideMaterialCache::computeKey(
            QLatin1String("trans"),
            fromKey + QLatin1Char('>') + toKey + QLatin1Char('|') + QString::number((int)m_settings->transition),
            osize, 0);

        if (useCache && cache.hasValidTransition(transKey))
        {
            const QStringList tpaths = cache.transitionFramePaths(transKey);

            for (const QString& tp : tpaths)
            {
                if (m_cancel)
                {
                    break;
                }

                appendConcatFile(tp, 0.0);
            }

            return;
        }

        transmngr.setInImage(fromImg);
        transmngr.setOutImage(toImg);
        transmngr.setTransition(m_settings->transition);

        int ttmout = 0;
        QVector<QImage> tframes;

        do
        {
            const QImage tframe(transmngr.currentFrame(ttmout));
            tframes.append(tframe);
        }
        while ((ttmout != -1) && !m_cancel);

        if (!tframes.isEmpty() && !m_cancel)
        {
            if (useCache && cache.saveTransitionFrames(transKey, tframes))
            {
                const QStringList tpaths = cache.transitionFramePaths(transKey);

                for (const QString& tp : tpaths)
                {
                    appendConcatFile(tp, 0.0);
                }
            }
            else
            {
                for (const QImage& tf : tframes)
                {
                    writeSlideFrame(tf, m_settings->tempDir, frameId, out);
                }
            }
        }
    };

    for (int i = 0 ; ((i < segments.count()) && !m_cancel) ; ++i)
    {
        const SlideSegment& seg = segments.at(i);

        if (seg.kind == SlideSegment::Video)
        {
            const int clipCount    = qMax(1, m_settings->videoClipCount);
            const QString cacheId  = seg.filePath +
                                     QString::fromLatin1("|clips=%1|sec=%2")
                                         .arg(clipCount)
                                         .arg(m_settings->videoClipSeconds, 0, 'f', 1);
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("video"), cacheId, osize, seg.frames);

            const bool hitCache = useCache &&
                                  cache.hasValidVideoClip(cacheKey, seg.filePath, osize, seg.frames);

            if (hitCache)
            {
                const QStringList paths = cache.videoFramePaths(cacheKey, seg.frames);

                if (!paths.isEmpty())
                {
                    QImage firstImg;
                    QImage lastImg;

                    if (m_settings->transition != TransitionMngr::None)
                    {
                        firstImg = cache.videoFirstFrame(cacheKey);
                        lastImg  = cache.videoLastFrame(cacheKey);
                        encodeTransition(prevCacheKey, cacheKey, qiimg, firstImg);
                        qiimg = lastImg.isNull() ? firstImg : lastImg;
                    }

                    for (const QString& srcFramePath : paths)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        appendConcatFile(srcFramePath, 0.0);
                    }

                    prevCacheKey = cacheKey;
                }
            }
            else
            {
                Q_EMIT signalMessage(i18n("Extracting %1 story segments from video %2...", clipCount, seg.title), false);
                const QVector<QImage> clipFrames = extractStoryVideoFramesFFmpeg(
                    m_settings, seg.filePath, osize, seg.frames, clipCount, m_cancel);

                if (!clipFrames.isEmpty() && !m_cancel)
                {
                    encodeTransition(prevCacheKey, cacheKey, qiimg, clipFrames.first());

                    if (useCache && cache.saveVideoFrames(cacheKey, seg.title, seg.filePath, osize, clipFrames))
                    {
                        ++unsavedCacheOps;
                        const QStringList paths = cache.videoFramePaths(cacheKey, clipFrames.size());

                        for (const QString& p : paths)
                        {
                            appendConcatFile(p, 0.0);
                        }
                    }
                    else
                    {
                        for (const QImage& cf : clipFrames)
                        {
                            if (m_cancel)
                            {
                                break;
                            }

                            writeSlideFrame(cf, m_settings->tempDir, frameId, out);
                        }
                    }

                    qiimg        = clipFrames.last();
                    prevCacheKey = cacheKey;
                    Q_EMIT signalMessage(i18n("Generating frames from video %1 Done", seg.title), false);
                }
            }

            if (useCache && unsavedCacheOps >= 20)
            {
                cache.saveManifest();
                unsavedCacheOps = 0;
            }

            ++processedMedia;
            Q_EMIT signalProgress(qMin(totalItems, processedMedia));
            continue;
        }

        // Still segments: Prologue, Preface, or Photo
        const bool isTitleCard = (seg.kind == SlideSegment::Prologue ||
                                  seg.kind == SlideSegment::Preface);
        const bool useEffect   = (!isTitleCard && m_settings->vEffect != EffectMngr::None);

        // Animated photo (with EffectMngr): cache/reuse full frame sequence
        if (useEffect)
        {
            const QString cacheId  = seg.filePath +
                                     (m_settings->enableAutoOrient ? QLatin1String("|autoOrient") : QString()) +
                                     QString::fromLatin1("|eff=%1").arg((int)m_settings->vEffect);
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("photo_fx"), cacheId, osize, seg.frames);

            const bool hitCache = useCache &&
                                  cache.hasValidVideoClip(cacheKey, seg.filePath, osize, seg.frames);

            if (hitCache)
            {
                const QStringList paths = cache.videoFramePaths(cacheKey, seg.frames);

                if (!paths.isEmpty())
                {
                    if (m_settings->transition != TransitionMngr::None)
                    {
                        const QImage firstImg = cache.videoFirstFrame(cacheKey);
                        const QImage lastImg  = cache.videoLastFrame(cacheKey);
                        encodeTransition(prevCacheKey, cacheKey, qiimg, firstImg);
                        qiimg = lastImg.isNull() ? firstImg : lastImg;
                    }

                    for (const QString& p : paths)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        appendConcatFile(p, 0.0);
                    }

                    prevCacheKey = cacheKey;
                }
            }
            else
            {
                QImage qoimg = FrameUtils::makeFramedImage(seg.filePath, osize, m_settings->enableAutoOrient);
                encodeTransition(prevCacheKey, cacheKey, qiimg, qoimg);

                QVector<QImage> effFrames;
                effFrames.reserve(seg.frames);

                int count  = 0;
                int itmout = 0;
                effmngr.setFrames(seg.frames);
                effmngr.setImage(qoimg);
                effmngr.setEffect(m_settings->vEffect);

                do
                {
                    qiimg = effmngr.currentFrame(itmout);

                    if ((osize.width() >= 1024) && (osize.height() >= 576))
                    {
                        osd.insertOsdToFrame(qiimg,
                                             QUrl::fromLocalFile(seg.filePath),
                                             m_settings->osdSettings,
                                             m_settings->iface);
                    }

                    effFrames.append(qiimg);
                    ++count;
                }
                while ((count < seg.frames) && !m_cancel);

                if (!effFrames.isEmpty() && !m_cancel)
                {
                    if (useCache && cache.saveVideoFrames(cacheKey, seg.title, seg.filePath, osize, effFrames))
                    {
                        ++unsavedCacheOps;
                        const QStringList paths = cache.videoFramePaths(cacheKey, effFrames.size());

                        for (const QString& p : paths)
                        {
                            appendConcatFile(p, 0.0);
                        }
                    }
                    else
                    {
                        for (const QImage& ef : effFrames)
                        {
                            writeSlideFrame(ef, m_settings->tempDir, frameId, out);
                        }
                    }

                    prevCacheKey = cacheKey;
                }

                Q_EMIT signalMessage(i18n("Generating frames from %1 Done", seg.filePath), false);
            }

            if (useCache && unsavedCacheOps >= 20)
            {
                cache.saveManifest();
                unsavedCacheOps = 0;
            }

            ++processedMedia;
            Q_EMIT signalProgress(qMin(totalItems, processedMedia));
            continue;
        }

        // Static still frame (Prologue, Preface, or Photo without pan/zoom effect):
        // Use FFmpeg concat `duration` directive with a single cached JPEG!
        QImage qoimg;
        QString jpgPath;
        QString cacheKey;
        bool hitCache = false;
        const bool needTransitionImg = (m_settings->transition != TransitionMngr::None);

        if (seg.kind == SlideSegment::Prologue)
        {
            cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("prologue"), seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = true;
            }
            else
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, i18n("Prologue"), osize);

                if (useCache && cache.savePhoto(cacheKey, QLatin1String("prologue"), seg.title,
                                                QString(), osize, seg.frames, qoimg))
                {
                    ++unsavedCacheOps;
                    jpgPath = cache.photoJpegPath(cacheKey);
                }
            }
        }
        else if (seg.kind == SlideSegment::Preface)
        {
            cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("preface"), seg.filePath + QLatin1Char('|') + seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = true;
            }
            else
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, QString(), osize);

                if (useCache && cache.savePhoto(cacheKey, QLatin1String("preface"), seg.title,
                                                QString(), osize, seg.frames, qoimg))
                {
                    ++unsavedCacheOps;
                    jpgPath = cache.photoJpegPath(cacheKey);
                }
            }
        }
        else
        {
            const QString cacheId = seg.filePath +
                                    (m_settings->enableAutoOrient ? QLatin1String("|autoOrient") : QString());
            cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("photo"), cacheId, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, seg.filePath, osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = true;
            }
            else
            {
                qoimg = FrameUtils::makeFramedImage(seg.filePath, osize, m_settings->enableAutoOrient);

                if (!isTitleCard && (osize.width() >= 1024) && (osize.height() >= 576))
                {
                    osd.insertOsdToFrame(qoimg,
                                         QUrl::fromLocalFile(seg.filePath),
                                         m_settings->osdSettings,
                                         m_settings->iface);
                }

                if (useCache && cache.savePhoto(cacheKey, QLatin1String("photo"), seg.title,
                                                seg.filePath, osize, seg.frames, qoimg))
                {
                    ++unsavedCacheOps;
                    jpgPath = cache.photoJpegPath(cacheKey);
                }
            }
        }

        // -- Transition encoding ----------

        encodeTransition(prevCacheKey, cacheKey, qiimg, qoimg);

        // -- Static frame entry (1 file + duration) ----------

        if (!m_cancel)
        {
            if (jpgPath.isEmpty())
            {
                jpgPath = m_settings->tempDir +
                          QString::fromLatin1("frame_%1").arg(frameId, 9, 10, QLatin1Char('0')) +
                          QLatin1String(".jpg");
                qoimg.save(jpgPath, "JPEG");
                ++frameId;
            }

            appendConcatFile(jpgPath, static_cast<double>(seg.frames) / fps);

            if (needTransitionImg)
            {
                qiimg = qoimg;
            }

            prevCacheKey = cacheKey;
        }

        if (useCache && unsavedCacheOps >= 20)
        {
            cache.saveManifest();
            unsavedCacheOps = 0;
        }

        if (seg.kind == SlideSegment::Photo)
        {
            ++processedMedia;

            if (!hitCache)
            {
                Q_EMIT signalMessage(i18n("Generating frames from %1 Done", seg.filePath), false);
            }

            Q_EMIT signalProgress(qMin(totalItems, processedMedia));
        }
        else if (!hitCache)
        {
            Q_EMIT signalMessage(i18n("Generated title segment: %1", seg.title), false);
        }
    }

    // Final transition out to black frame (also ensures FFmpeg concat honors last duration)
    if (!m_cancel)
    {
        const QImage endBlack = FrameUtils::makeFramedImage(QString(), osize);

        if (m_settings->transition != TransitionMngr::None)
        {
            encodeTransition(prevCacheKey, QLatin1String("BLACK_END"), qiimg, endBlack);
        }
        else
        {
            writeSlideFrame(endBlack, m_settings->tempDir, frameId, out);
        }
    }

    if (useCache && unsavedCacheOps > 0)
    {
        cache.saveManifest();
    }

    fList.close();

    m_settings->outputFile = outFile;

    Q_EMIT signalComplete(!m_cancel);
}

} // namespace Digikam
