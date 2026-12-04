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
        Video,
        Epilogue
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
    const QStringList sortedSubs = settings->orderedSubdirectories();
    QList<QUrl> orderedUrls;

    if (settings->preserveCustomItemOrder || sortedSubs.isEmpty())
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

    if (settings->enableEpilogue)
    {
        QString epiTitle = settings->epilogueTitle.trimmed();

        if (epiTitle.isEmpty())
        {
            epiTitle = i18n("Thank You for Watching");
        }

        SlideSegment epi;
        epi.kind   = SlideSegment::Epilogue;
        epi.title  = epiTitle;
        epi.frames = qMax(1, settings->titleFrames);
        segments.append(epi);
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

    return
#ifdef Q_OS_WIN
        QLatin1String("ffprobe.exe");
#else
        QLatin1String("ffprobe");
#endif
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

void applyFfmpegLibraryEnv(QProcess& proc, const QString& binPath)
{
#ifdef Q_OS_MACOS
    if (binPath.isEmpty())
    {
        return;
    }

    const QString libDir = QDir(QFileInfo(binPath).absolutePath()).filePath(QLatin1String("../lib"));

    if (QFileInfo::exists(libDir))
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString canonical = QDir(libDir).canonicalPath();
        const QString prev      = env.value(QLatin1String("DYLD_LIBRARY_PATH"));
        env.insert(QLatin1String("DYLD_LIBRARY_PATH"),
                   prev.isEmpty() ? canonical : (canonical + QLatin1Char(':') + prev));
        proc.setProcessEnvironment(env);
    }
#else
    Q_UNUSED(proc);
    Q_UNUSED(binPath);
#endif
}

double probeVideoDurationSec(const QString& ffprobeBin, const QString& videoFile, const bool& cancelled)
{
    QProcess proc;
    applyFfmpegLibraryEnv(proc, ffprobeBin);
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
    applyFfmpegLibraryEnv(proc, ffmpegBin);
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

    const QString ffmpegBin  = VidSlideSettings::resolveWorkingFFmpegPath(settings->ffmpegPath);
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
    QImage lastValid;

    for (int act = 0; act < numClips && !cancelled; ++act)
    {
        const int targetSegFrames = baseSegFrames + (act == numClips - 1 ? remFrames : 0);
        QTemporaryDir actTmp;

        if (actTmp.isValid())
        {
            QProcess proc;
            applyFfmpegLibraryEnv(proc, ffmpegBin);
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

            const QStringList extracted = (proc.exitCode() == 0)
                                              ? QDir(actTmp.path()).entryList(
                                                    QStringList() << QLatin1String("f_*.jpg"), QDir::Files, QDir::Name)
                                              : QStringList();

            if (extracted.isEmpty())
            {
                continue;
            }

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

                if (!lastValid.isNull())
                {
                    result.append(lastValid);
                }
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
    // Setup output video file with sequential numbering (avoid overwriting)

    const QDir outDir(m_settings->outputDir);
    const QString ext = m_settings->videoFormat();
    QString outFile;

    if (m_settings->conflictRule == FileSaveConflictBox::OVERWRITE)
    {
        outFile = outDir.filePath(QString::fromLatin1("videoslideshow_001.%1").arg(ext));
    }
    else
    {
        int seq = 1;

        do
        {
            outFile = outDir.filePath(
                QString::fromLatin1("videoslideshow_%1.%2").arg(seq, 3, 10, QLatin1Char('0')).arg(ext));
            ++seq;
        }
        while (QFileInfo::exists(outFile) && seq < 10000);
    }

    // ---------------------------------------------
    // Resolve soundtrack (custom file or synthesized multi-mood BGM)

    if (m_settings->audioMood == VidSlideSettings::AudioNone)
    {
        m_settings->effectiveAudioTrack.clear();
    }
    else if (m_settings->audioMood == VidSlideSettings::AudioCustomFile)
    {
        m_settings->effectiveAudioTrack = m_settings->audioTrack;
    }
    else
    {
        const QString ffmpegBin = VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath);
        m_settings->effectiveAudioTrack = VidSlideSettings::generateMoodAudioTrack(
            m_settings->audioMood, ffmpegBin, m_settings->tempDir, 24.0);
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
    const QString rootDir              = m_settings->detectRootDirectory();
    const int totalItems               = qMax(1, m_settings->inputImages.count());
    const qreal fps                    = qMax<qreal>(1.0, m_settings->videoFrameRate());

    {
        qint64 totalFrames = 0;

        for (const SlideSegment& seg : segments)
        {
            totalFrames += qMax(1, seg.frames);
        }

        m_settings->totalDurationSec = static_cast<double>(totalFrames) / fps;
    }

    auto relativeCachePath = [&](const QString& absPath) -> QString
    {
        if (!rootDir.isEmpty() && absPath.startsWith(rootDir))
        {
            QString rel = absPath.mid(rootDir.size());

            while (rel.startsWith(QLatin1Char('/')) || rel.startsWith(QLatin1Char('\\')))
            {
                rel.remove(0, 1);
            }

            if (!rel.isEmpty())
            {
                return QDir::fromNativeSeparators(rel);
            }
        }

        return QDir::fromNativeSeparators(absPath);
    };
    const qreal fps2                   = fps;
    Q_UNUSED(fps2);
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
        QString escaped = QDir::fromNativeSeparators(absPath);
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
        if (m_settings->transition == TransitionMngr::None || toImg.isNull())
        {
            return;
        }

        const QImage safeFrom = fromImg.isNull()
                                    ? FrameUtils::makeFramedImage(QString(), osize)
                                    : ((fromImg.size() == osize) ? fromImg : fromImg.scaled(osize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        const QImage safeTo   = (toImg.size() == osize)
                                    ? toImg
                                    : toImg.scaled(osize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        const QString transTag = (m_settings->transition == TransitionMngr::External &&
                                  !m_settings->externalTransitionId.isEmpty())
                                     ? (QString::number((int)m_settings->transition) + QLatin1Char(':') + m_settings->externalTransitionId)
                                     : QString::number((int)m_settings->transition);
        const QString transKey = VidSlideMaterialCache::computeKey(
            QLatin1String("trans"),
            fromKey + QLatin1Char('>') + toKey + QLatin1Char('|') + transTag,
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

                appendConcatFile(tp, 1.0 / fps);
            }

            return;
        }

        transmngr.setInImage(safeFrom);
        transmngr.setOutImage(safeTo);

        if (m_settings->transition == TransitionMngr::External && !m_settings->externalTransitionId.isEmpty())
        {
            transmngr.setExternalTransition(m_settings->externalTransitionId,
                                            VidSlideSettings::resolveWorkingFFmpegPath(m_settings->ffmpegPath));
        }
        else
        {
            transmngr.setTransition(m_settings->transition);
        }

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
                    appendConcatFile(tp, 1.0 / fps);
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
            const int clipCount       = qMax(1, m_settings->videoClipCount);
            const QString relPath     = relativeCachePath(seg.filePath);
            const QString suffix      = QString::fromLatin1("|clips=%1|sec=%2|v2")
                                            .arg(clipCount)
                                            .arg(m_settings->videoClipSeconds, 0, 'f', 1);
            QString cacheKey          = VidSlideMaterialCache::computeKey(
                                            QLatin1String("video"), relPath + suffix, osize, seg.frames);
            const QString legacyKey   = VidSlideMaterialCache::computeKey(
                                            QLatin1String("video"), seg.filePath + suffix, osize, seg.frames);

            bool hitCache = useCache &&
                            cache.hasValidVideoClip(cacheKey, seg.filePath, osize, seg.frames);

            if (!hitCache && useCache && (legacyKey != cacheKey) &&
                cache.hasValidVideoClip(legacyKey, seg.filePath, osize, seg.frames))
            {
                cacheKey = legacyKey;
                hitCache = true;
            }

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
                        const QImage nextQi = !lastImg.isNull() ? lastImg : firstImg;

                        if (!nextQi.isNull())
                        {
                            qiimg = nextQi;
                        }
                    }

                    for (const QString& srcFramePath : paths)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        appendConcatFile(srcFramePath, 1.0 / fps);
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
                            appendConcatFile(p, 1.0 / fps);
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

        // Still segments: Prologue, Preface, or Photo (effects are synthesized later in FFmpegLauncher).
        // Use FFmpeg concat `duration` directive with a single cached JPEG!
        const bool isTitleCard = (seg.kind == SlideSegment::Prologue ||
                                  seg.kind == SlideSegment::Preface  ||
                                  seg.kind == SlideSegment::Epilogue);
        QImage qoimg;
        QString jpgPath;
        QString cacheKey;
        bool hitCache = false;
        const bool needTransitionImg = (m_settings->transition != TransitionMngr::None);

        if (seg.kind == SlideSegment::Prologue)
        {
            cacheKey                = VidSlideMaterialCache::computeKey(
                                          QLatin1String("prologue"), seg.title + QLatin1String("|bg2"), osize, 0);
            const QString legacyKey = QString();

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = (!jpgPath.isEmpty() && QFileInfo(jpgPath).size() > 0 &&
                            (!needTransitionImg || !qoimg.isNull()));
            }

            if (!hitCache)
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, i18n("Prologue"), osize);

                if (useCache && cache.savePhoto(cacheKey, QLatin1String("prologue"), seg.title,
                                                QString(), osize, seg.frames, qoimg))
                {
                    ++unsavedCacheOps;
                    jpgPath = cache.photoJpegPath(cacheKey);
                }
            }

            Q_UNUSED(legacyKey);
        }
        else if (seg.kind == SlideSegment::Epilogue)
        {
            cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("epilogue"), seg.title + QLatin1String("|bg2"), osize, 0);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = (!jpgPath.isEmpty() && QFileInfo(jpgPath).size() > 0 &&
                            (!needTransitionImg || !qoimg.isNull()));
            }

            if (!hitCache)
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, i18n("Epilogue"), osize);

                if (useCache && cache.savePhoto(cacheKey, QLatin1String("epilogue"), seg.title,
                                                QString(), osize, seg.frames, qoimg))
                {
                    ++unsavedCacheOps;
                    jpgPath = cache.photoJpegPath(cacheKey);
                }
            }
        }
        else if (seg.kind == SlideSegment::Preface)
        {
            const QString relSub    = relativeCachePath(seg.filePath);
            cacheKey                = VidSlideMaterialCache::computeKey(
                                          QLatin1String("preface"), relSub + QLatin1Char('|') + seg.title + QLatin1String("|bg2"), osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath  = cache.photoJpegPath(cacheKey);
                hitCache = (!jpgPath.isEmpty() && QFileInfo(jpgPath).size() > 0 &&
                            (!needTransitionImg || !qoimg.isNull()));
            }

            if (!hitCache)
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
            const QString relPath     = relativeCachePath(seg.filePath);
            const QFileInfo sfi(seg.filePath);
            const QString subRelPath  = sfi.dir().dirName() + QLatin1Char('/') + sfi.fileName();
            bool isManual            = false;
            const int savedAngle     = m_settings->savedOrientationFor(seg.filePath, &isManual);
            const int effectiveAngle = isManual
                                           ? savedAngle
                                           : (m_settings->enableAutoOrient ? savedAngle : 0);
            const QString suffix     = ((effectiveAngle >= 0)
                                            ? QString::fromLatin1("|rot=%1").arg(effectiveAngle)
                                            : (m_settings->enableAutoOrient ? QLatin1String("|autoOrient3") : QString()))
                                       + (m_settings->autoEnhancePhoto ? QLatin1String("|enh1") : QString())
                                       + QLatin1String("|bg2");
            cacheKey                 = VidSlideMaterialCache::computeKey(
                                           QLatin1String("photo"), relPath + suffix, osize, 0);
            QStringList fallbacks;

            if (effectiveAngle < 0)
            {
                fallbacks =
                {
                    VidSlideMaterialCache::computeKey(QLatin1String("photo"), relPath + suffix, osize, seg.frames),
                    VidSlideMaterialCache::computeKey(QLatin1String("photo"), subRelPath + suffix, osize, 0),
                    VidSlideMaterialCache::computeKey(QLatin1String("photo"), subRelPath + suffix, osize, seg.frames),
                    VidSlideMaterialCache::computeKey(QLatin1String("photo"), seg.filePath + suffix, osize, 0),
                    VidSlideMaterialCache::computeKey(QLatin1String("photo"), seg.filePath + suffix, osize, seg.frames)
                };
            }

            if (useCache)
            {
                if (cache.hasValidPhoto(cacheKey, seg.filePath, osize))
                {
                    hitCache = true;
                }
                else
                {
                    for (const QString& fbKey : std::as_const(fallbacks))
                    {
                        if (fbKey != cacheKey && cache.hasValidPhoto(fbKey, seg.filePath, osize))
                        {
                            cacheKey = fbKey;
                            hitCache = true;
                            break;
                        }
                    }
                }
            }

            if (hitCache)
            {
                if (needTransitionImg)
                {
                    qoimg = cache.loadPhoto(cacheKey);
                }

                jpgPath = cache.photoJpegPath(cacheKey);
            }
            else
            {
                qoimg = FrameUtils::makeFramedImage(seg.filePath, osize, m_settings->enableAutoOrient, effectiveAngle, m_settings->autoEnhancePhoto);

                if (qoimg.isNull())
                {
                    Q_EMIT signalMessage(i18n("Warning: Cannot decode photo %1, substituting fallback frame.", seg.filePath), true);
                    qoimg = FrameUtils::makeFramedImage(QString(), osize);
                }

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
                if (qoimg.isNull())
                {
                    qoimg = FrameUtils::makeFramedImage(QString(), osize);
                }

                jpgPath = m_settings->tempDir +
                          QString::fromLatin1("frame_%1").arg(frameId, 9, 10, QLatin1Char('0')) +
                          QLatin1String(".jpg");
                qoimg.save(jpgPath, "JPEG");
                ++frameId;
            }

            appendConcatFile(jpgPath, static_cast<double>(seg.frames) / fps);

            if (needTransitionImg && !qoimg.isNull())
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
