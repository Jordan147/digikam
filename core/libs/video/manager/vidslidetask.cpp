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
        for (const QString& sub : sortedSubs)
        {
            for (const QUrl& url : settings->inputImages)
            {
                if (settings->subdirectoryForUrl(url, rootDir) == sub)
                {
                    orderedUrls.append(url);
                }
            }
        }

        for (const QUrl& url : settings->inputImages)
        {
            if (settings->subdirectoryForUrl(url, rootDir).isEmpty())
            {
                orderedUrls.append(url);
            }
        }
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

double probeVideoDurationSec(const QString& ffprobeBin, const QString& videoFile)
{
    QProcess proc;
    proc.start(ffprobeBin, QStringList()
               << QLatin1String("-v") << QLatin1String("error")
               << QLatin1String("-show_entries") << QLatin1String("format=duration")
               << QLatin1String("-of") << QLatin1String("default=noprint_wrappers=1:nokey=1")
               << videoFile);

    if (!proc.waitForFinished(10000))
    {
        proc.kill();
        return 0.0;
    }

    bool ok = false;
    const double dur = QString::fromUtf8(proc.readAllStandardOutput()).trimmed().toDouble(&ok);
    return ok ? dur : 0.0;
}

QImage extractSingleFrameViaFFmpeg(const QString& ffmpegBin, const QString& videoFile, double sec)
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

    if (!proc.waitForFinished(10000))
    {
        proc.kill();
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

    if (totalFrames <= 0 || videoFile.isEmpty())
    {
        return result;
    }

    const QString ffmpegBin  = settings->ffmpegPath.isEmpty() ? QLatin1String("ffmpeg") : settings->ffmpegPath;
    const QString ffprobeBin = resolveFFprobeBinary(ffmpegBin);
    const int numClips       = qMax(1, clipCount);
    const double durationSec = probeVideoDurationSec(ffprobeBin, videoFile);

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
                const QImage raw    = extractSingleFrameViaFFmpeg(ffmpegBin, videoFile, candTs);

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

            if (!proc.waitForFinished(60000))
            {
                proc.kill();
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
    int processedMedia                 = 0;

    QImage qiimg = FrameUtils::makeFramedImage(QString(), osize);

    // --------------------------------------------------------------
    // Loop to encode frames with planned segments as temporary JPEG files

    TransitionMngr transmngr;
    transmngr.setOutputSize(osize);

    EffectMngr effmngr;
    effmngr.setOutputSize(osize);

    auto encodeTransition = [&](const QImage& fromImg, const QImage& toImg)
    {
        transmngr.setInImage(fromImg);
        transmngr.setOutImage(toImg);
        transmngr.setTransition(m_settings->transition);

        int ttmout = 0;

        do
        {
            const QImage tframe(transmngr.currentFrame(ttmout));
            writeSlideFrame(tframe, m_settings->tempDir, frameId, out);
        }
        while ((ttmout != -1) && !m_cancel);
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
                Q_EMIT signalMessage(i18n("Reusing cached video clips for %1", seg.title), false);
                const QImage firstImg   = cache.videoFirstFrame(cacheKey);
                const QImage lastImg    = cache.videoLastFrame(cacheKey);
                const QStringList paths = cache.videoFramePaths(cacheKey, seg.frames);

                if (!firstImg.isNull() && !paths.isEmpty())
                {
                    encodeTransition(qiimg, firstImg);

                    for (const QString& srcFramePath : paths)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        const QString dstFramePath = m_settings->tempDir +
                            QString::fromLatin1("frame_%1").arg(frameId, 9, 10, QLatin1Char('0')) +
                            QLatin1String(".jpg");

                        if (!QFile::copy(srcFramePath, dstFramePath))
                        {
                            const QImage img(srcFramePath);
                            writeSlideFrame(img, m_settings->tempDir, frameId, out);
                        }
                        else
                        {
                            out << QString::fromUtf8("file '%1'").arg(QFileInfo(dstFramePath).fileName()) << Qt::endl;
                            ++frameId;
                        }
                    }

                    qiimg = lastImg.isNull() ? firstImg : lastImg;
                }
            }
            else
            {
                Q_EMIT signalMessage(i18n("Extracting %1 story segments from video %2...", clipCount, seg.title), false);
                const QVector<QImage> clipFrames = extractStoryVideoFramesFFmpeg(
                    m_settings, seg.filePath, osize, seg.frames, clipCount, m_cancel);

                if (!clipFrames.isEmpty() && !m_cancel)
                {
                    encodeTransition(qiimg, clipFrames.first());

                    for (const QImage& cf : clipFrames)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        writeSlideFrame(cf, m_settings->tempDir, frameId, out);
                    }

                    qiimg = clipFrames.last();

                    if (useCache && !m_cancel)
                    {
                        cache.saveVideoFrames(cacheKey, seg.title, seg.filePath, osize, clipFrames);
                    }
                }
            }

            ++processedMedia;
            Q_EMIT signalMessage(i18n("Generating frames from video %1 Done", seg.title), false);
            Q_EMIT signalProgress(qMin(totalItems, processedMedia));
            continue;
        }

        // Still segments: Prologue, Preface, or Photo
        QImage qoimg;
        const bool isTitleCard = (seg.kind == SlideSegment::Prologue ||
                                  seg.kind == SlideSegment::Preface);

        if (seg.kind == SlideSegment::Prologue)
        {
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("prologue"), seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                Q_EMIT signalMessage(i18n("Reusing cached prologue title: %1", seg.title), false);
            }
            else
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, i18n("Prologue"), osize);

                if (useCache)
                {
                    cache.savePhoto(cacheKey, QLatin1String("prologue"), seg.title,
                                    QString(), osize, seg.frames, qoimg);
                }
            }
        }
        else if (seg.kind == SlideSegment::Preface)
        {
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("preface"), seg.filePath + QLatin1Char('|') + seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                Q_EMIT signalMessage(i18n("Reusing cached chapter preface: %1", seg.title), false);
            }
            else
            {
                qoimg = FrameUtils::makeTitleImage(seg.title, QString(), osize);

                if (useCache)
                {
                    cache.savePhoto(cacheKey, QLatin1String("preface"), seg.title,
                                    QString(), osize, seg.frames, qoimg);
                }
            }
        }
        else
        {
            const QString cacheId = seg.filePath +
                                    (m_settings->enableAutoOrient ? QLatin1String("|autoOrient") : QString());
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("photo"), cacheId, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, seg.filePath, osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                Q_EMIT signalMessage(i18n("Reusing cached photo material: %1", seg.title), false);
            }
            else
            {
                qoimg = FrameUtils::makeFramedImage(seg.filePath, osize, m_settings->enableAutoOrient);

                if (useCache)
                {
                    cache.savePhoto(cacheKey, QLatin1String("photo"), seg.title,
                                    seg.filePath, osize, seg.frames, qoimg);
                }
            }
        }

        // -- Transition encoding ----------

        encodeTransition(qiimg, qoimg);

        // -- Still frames encoding ----------

        if (!m_cancel)
        {
            int count  = 0;
            int itmout = 0;
            effmngr.setFrames(seg.frames);
            effmngr.setImage(qoimg);
            effmngr.setEffect(isTitleCard ? EffectMngr::None : m_settings->vEffect);

            do
            {
                qiimg = effmngr.currentFrame(itmout);

                if (!isTitleCard && (osize.width() >= 1024) && (osize.height() >= 576))
                {
                    osd.insertOsdToFrame(qiimg,
                                         QUrl::fromLocalFile(seg.filePath),
                                         m_settings->osdSettings,
                                         m_settings->iface);
                }

                writeSlideFrame(qiimg, m_settings->tempDir, frameId, out);
                ++count;
            }
            while ((count < seg.frames) && !m_cancel);
        }

        if (seg.kind == SlideSegment::Photo)
        {
            ++processedMedia;
            Q_EMIT signalMessage(i18n("Generating frames from %1 Done", seg.filePath), false);
            Q_EMIT signalProgress(qMin(totalItems, processedMedia));
        }
        else
        {
            Q_EMIT signalMessage(i18n("Generated title segment: %1", seg.title), false);
        }
    }

    // Final transition out to black frame
    if (!m_cancel)
    {
        const QImage endBlack = FrameUtils::makeFramedImage(QString(), osize);
        encodeTransition(qiimg, endBlack);
    }

    if (useCache && !m_cancel)
    {
        cache.saveManifest();
    }

    fList.close();

    m_settings->outputFile = outFile;

    Q_EMIT signalComplete(!m_cancel);
}

} // namespace Digikam
