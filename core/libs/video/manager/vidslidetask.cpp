/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-25
 * Description : a tool to generate video slideshow from images.
 *
 * Copyright (C) 2017-2019 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * This program is free software; you can redistribute it
 * and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation;
 * either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * ============================================================ */

#include "vidslidetask.h"

// C++ includes

#include <cmath>

// Qt includes

#include <QDir>
#include <QImage>
#include <QSize>
#include <QPainter>
#include <QFileInfo>
#include <QVector>

// KDE includes

#include <klocalizedstring.h>

// QtAv includes

#include <QtAV/VideoFrame.h>     // krazy:exclude=includes
#include <QtAV/AudioFrame.h>     // krazy:exclude=includes
#include <QtAV/VideoEncoder.h>   // krazy:exclude=includes
#include <QtAV/VideoDecoder.h>   // krazy:exclude=includes
#include <QtAV/AudioEncoder.h>   // krazy:exclude=includes
#include <QtAV/AudioDecoder.h>   // krazy:exclude=includes
#include <QtAV/AVMuxer.h>        // krazy:exclude=includes
#include <QtAV/AVDemuxer.h>      // krazy:exclude=includes

// Local includes

#include "frameutils.h"
#include "dfileoperations.h"
#include "transitionmngr.h"
#include "effectmngr.h"
#include "vidslidematerialcache.h"
#include "digikam_debug.h"
#include "digikam_config.h"

using namespace QtAV;

namespace Digikam
{

class Q_DECL_HIDDEN VidSlideTask::Private
{
public:

    explicit Private()
    {
        settings = nullptr;
        astream  = 0;
        adec     = AudioDecoder::create("FFmpeg");
    }

    ~Private()
    {
        adec->close();
    }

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

    bool       encodeFrame(VideoFrame& vframe,
                           VideoEncoder* const venc,
                           AudioEncoder* const aenc,
                           AVMuxer& mux);

    bool       encodeTransition(const QImage& fromImg,
                                const QImage& toImg,
                                TransitionMngr& transmngr,
                                VideoEncoder* const venc,
                                AudioEncoder* const aenc,
                                AVMuxer& mux,
                                bool* const cancelled);

    QList<SlideSegment> buildSegments() const;

    QVector<QImage> extractStoryVideoFrames(const QString& videoFile,
                                            const QSize& outSize,
                                            int totalFrames,
                                            int clipCount,
                                            bool* const cancelled) const;

    bool       streamCachedVideoClip(const QString& clipFile,
                                     int expectedFrames,
                                     VideoEncoder* const venc,
                                     AudioEncoder* const aenc,
                                     AVMuxer& mux,
                                     bool* const cancelled);

    bool       writeVideoClipCache(const QString& clipFile,
                                   const QVector<QImage>& frames,
                                   const QSize& outSize,
                                   qreal fps) const;

    AudioFrame nextAudioFrame(const AudioFormat& afmt);

public:

    VidSlideSettings*           settings;

    AVDemuxer                   demuxer;
    Packet                      apkt;
    int                         astream;
    AudioDecoder*               adec;
    QList<QUrl>::const_iterator curAudioFile;
};

bool VidSlideTask::Private::encodeFrame(VideoFrame& vframe,
                                        VideoEncoder* const venc,
                                        AudioEncoder* const aenc,
                                        AVMuxer& mux)
{
    Packet apkt;
    Packet vpkt;

    if (curAudioFile != settings->inputAudio.constEnd())
    {
        AudioFrame aframe = nextAudioFrame(aenc->audioFormat());

        if (!apkt.isValid())
        {
            qCWarning(DIGIKAM_GENERAL_LOG) << "Invalid audio frame";
        }
        else
        {
            if (aenc->encode(aframe))
            {
                apkt = aenc->encoded();
            }
            else
            {
                qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to encode audio frame";
            }
        }
    }

    if (vframe.pixelFormat() != venc->pixelFormat())
    {
        vframe = vframe.to(venc->pixelFormat());
    }

    if (venc->encode(vframe))
    {
        vpkt = venc->encoded();

        if (vpkt.isValid())
            mux.writeVideo(vpkt);

        if (apkt.isValid())
            mux.writeAudio(apkt);

        return true;
    }

    return false;
}

AudioFrame VidSlideTask::Private::nextAudioFrame(const AudioFormat& afmt)
{
    if (curAudioFile == settings->inputAudio.constEnd())
        return AudioFrame();

    if (demuxer.atEnd() || demuxer.fileName().isEmpty())
    {
        if (demuxer.fileName().isEmpty())
        {
            curAudioFile = settings->inputAudio.constBegin();
        }
        else
        {
            ++curAudioFile;
        }

        if (curAudioFile != settings->inputAudio.constEnd())
        {
            demuxer.setMedia((*curAudioFile).toLocalFile());

            if (!demuxer.load())
            {
                qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open audio file" << demuxer.fileName();
                return AudioFrame();
            }

            adec->setCodecContext(demuxer.audioCodecContext());

            if (!adec->open())
            {
                qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open audio stream in decode"
                                               << demuxer.fileName();
                return AudioFrame();
            }
        }
        else
        {
            return AudioFrame();
        }
    }

    while (!demuxer.atEnd())
    {
        if (!apkt.isValid())
        {
            if (!demuxer.readFrame() || demuxer.stream() != astream)
                continue;

            apkt = demuxer.packet();
        }

        if (!adec->decode(apkt))
        {
            apkt = Packet();
            continue;
        }

        apkt.data = QByteArray::fromRawData(apkt.data.constData() + apkt.data.size() -
                                            adec->undecodedSize(), adec->undecodedSize());

        AudioFrame aframe = adec->frame();

        if (aframe.format() != afmt)
        {
            qDebug() << "Audio transcoding:";
            qDebug() << "current format =" << aframe.format();
            qDebug() << "target format  =" << afmt;
/*
            adec->resampler()->setOutAudioFormat(afmt);
            adec->resampler()->prepare();
            aframe.setAudioResampler(adec->resampler());
*/
            aframe = aframe.to(afmt);
        }

        return aframe;
    }

    return AudioFrame();
}

bool VidSlideTask::Private::encodeTransition(const QImage& fromImg,
                                             const QImage& toImg,
                                             TransitionMngr& transmngr,
                                             VideoEncoder* const venc,
                                             AudioEncoder* const aenc,
                                             AVMuxer& mux,
                                             bool* const cancelled)
{
    transmngr.setInImage(fromImg);
    transmngr.setOutImage(toImg);
    transmngr.setTransition(settings->transition);

    int tmout = 0;

    do
    {
        VideoFrame frame(transmngr.currentFrame(tmout));

        if (!encodeFrame(frame, venc, aenc, mux))
        {
            qCWarning(DIGIKAM_GENERAL_LOG) << "Cannot encode transition frame";
        }
    }
    while (tmout != -1 && !(*cancelled));

    return !(*cancelled);
}

QList<VidSlideTask::Private::SlideSegment> VidSlideTask::Private::buildSegments() const
{
    QList<SlideSegment> segments;

    // 1. Opening title segment from top-level folder name (editable)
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

    // 2. Items list with subdirectory preface insertion on directory change
    //    When subdirectories exist, order items by subdirectory name (date-labeled first)
    const QString rootDir         = settings->detectRootDirectory();
    const QStringList sortedSubs  = settings->detectSubdirectories();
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

        // Append any items residing directly in the root directory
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
        item.kind     = (settings->enableVideoClips && VidSlideSettings::isVideoFile(filePath))
                        ? SlideSegment::Video
                        : SlideSegment::Photo;
        item.title    = QFileInfo(filePath).fileName();
        item.filePath = filePath;
        item.frames   = qMax(1, settings->imgFrames);
        segments.append(item);
    }

    return segments;
}

namespace
{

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

    // Prefer non-black, high-contrast, dynamic story moments
    return stddev + (motionDelta * 1.5);
}

QImage decodeNextVideoImage(AVDemuxer& vdemux, VideoDecoder* const vdec, int vstream)
{
    while (!vdemux.atEnd())
    {
        if (!vdemux.readFrame() || vdemux.stream() != vstream)
        {
            continue;
        }

        Packet pkt = vdemux.packet();

        if (!pkt.isValid())
        {
            continue;
        }

        if (vdec->decode(pkt))
        {
            const VideoFrame vf = vdec->frame();

            if (vf.isValid())
            {
                return vf.toImage();
            }
        }
    }

    return QImage();
}

} // anonymous namespace

QVector<QImage> VidSlideTask::Private::extractStoryVideoFrames(const QString& videoFile,
                                                                const QSize& outSize,
                                                                int totalFrames,
                                                                int clipCount,
                                                                bool* const cancelled) const
{
    QVector<QImage> result;

    if (totalFrames <= 0 || videoFile.isEmpty())
    {
        return result;
    }

    const int numClips = qMax(1, clipCount);
    AVDemuxer vdemux;
    vdemux.setMedia(videoFile);

    if (!vdemux.load())
    {
        qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open video file:" << videoFile;
        return result;
    }

    const int vstream = vdemux.videoStream();

    if (vstream < 0)
    {
        qCWarning(DIGIKAM_GENERAL_LOG) << "No video stream found in:" << videoFile;
        return result;
    }

    VideoDecoder* const vdec = VideoDecoder::create("FFmpeg");

    if (!vdec)
    {
        return result;
    }

    vdec->setCodecContext(vdemux.videoCodecContext(vstream));

    if (!vdec->open())
    {
        delete vdec;
        return result;
    }

    const qint64 durationMs = vdemux.duration();
    QVector<qint64> clipStarts(numClips, 0);

    if (durationMs > 1500)
    {
        const qint64 actLen = durationMs / numClips;
        QImage prevThumb;

        for (int act = 0; act < numClips && !(*cancelled); ++act)
        {
            const qint64 actStart = act * actLen;
            qint64 bestTs         = actStart + (actLen / 3);
            double bestScore      = -1.0;

            const int samples = 4;

            for (int s = 0; s < samples && !(*cancelled); ++s)
            {
                const qint64 candTs = actStart + ((actLen * (s + 1)) / (samples + 1));
                vdemux.seek(candTs);
                vdec->flush();

                const QImage raw = decodeNextVideoImage(vdemux, vdec, vstream);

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
    QImage lastValid        = FrameUtils::makeFramedImage(QString(), outSize);

    for (int act = 0; act < numClips && !(*cancelled); ++act)
    {
        const int targetSegFrames = baseSegFrames + (act == numClips - 1 ? remFrames : 0);

        if (durationMs > 0)
        {
            vdemux.seek(clipStarts.at(act));
            vdec->flush();
        }

        for (int f = 0; f < targetSegFrames && !(*cancelled); ++f)
        {
            QImage raw = decodeNextVideoImage(vdemux, vdec, vstream);

            if (!raw.isNull())
            {
                lastValid = FrameUtils::makeScaledImage(raw, outSize);
            }

            result.append(lastValid);
        }
    }

    vdec->close();
    delete vdec;
    return result;
}

bool VidSlideTask::Private::writeVideoClipCache(const QString& clipFile,
                                                const QVector<QImage>& frames,
                                                const QSize& outSize,
                                                qreal fps) const
{
    if (frames.isEmpty() || clipFile.isEmpty())
    {
        return false;
    }

    VideoEncoder* const cvenc = VideoEncoder::create("FFmpeg");

    if (!cvenc)
    {
        return false;
    }

    cvenc->setCodecName(settings->videoCodec());
    cvenc->setBitRate(settings->videoBitRate());
    cvenc->setFrameRate(fps);
    cvenc->setWidth(outSize.width());
    cvenc->setHeight(outSize.height());

    if (!cvenc->open())
    {
        delete cvenc;
        return false;
    }

    AVMuxer cmux;
    cmux.setMedia(clipFile);
    cmux.copyProperties(cvenc);

    if (!cmux.open())
    {
        cvenc->close();
        delete cvenc;
        return false;
    }

    for (const QImage& img : frames)
    {
        VideoFrame vf(img);

        if (vf.pixelFormat() != cvenc->pixelFormat())
        {
            vf = vf.to(cvenc->pixelFormat());
        }

        if (cvenc->encode(vf))
        {
            const Packet pkt = cvenc->encoded();

            if (pkt.isValid())
            {
                cmux.writeVideo(pkt);
            }
        }
    }

    while (cvenc->encode())
    {
        const Packet pkt = cvenc->encoded();

        if (pkt.isValid())
        {
            cmux.writeVideo(pkt);
        }
    }

    cvenc->close();
    cmux.close();
    delete cvenc;
    return true;
}

bool VidSlideTask::Private::streamCachedVideoClip(const QString& clipFile,
                                                  int expectedFrames,
                                                  VideoEncoder* const venc,
                                                  AudioEncoder* const aenc,
                                                  AVMuxer& mux,
                                                  bool* const cancelled)
{
    AVDemuxer cdmx;
    cdmx.setMedia(clipFile);

    if (!cdmx.load())
    {
        return false;
    }

    const int vstream = cdmx.videoStream();

    if (vstream < 0)
    {
        return false;
    }

    VideoDecoder* const vdec = VideoDecoder::create("FFmpeg");

    if (!vdec)
    {
        return false;
    }

    vdec->setCodecContext(cdmx.videoCodecContext(vstream));

    if (!vdec->open())
    {
        delete vdec;
        return false;
    }

    int count = 0;
    QImage lastImg;

    while (count < expectedFrames && !(*cancelled))
    {
        QImage img = decodeNextVideoImage(cdmx, vdec, vstream);

        if (img.isNull())
        {
            break;
        }

        lastImg = img;
        VideoFrame vf(img);
        encodeFrame(vf, venc, aenc, mux);
        ++count;
    }

    while (count < expectedFrames && !lastImg.isNull() && !(*cancelled))
    {
        VideoFrame vf(lastImg);
        encodeFrame(vf, venc, aenc, mux);
        ++count;
    }

    vdec->close();
    delete vdec;
    return (count > 0);
}

// -------------------------------------------------------

VidSlideTask::VidSlideTask(VidSlideSettings* const settings)
    : ActionJob(),
      d(new Private)
{
    d->settings = settings;

    if (d->settings->inputAudio.isEmpty())
    {
        d->curAudioFile = d->settings->inputAudio.constEnd();
    }
}

VidSlideTask::~VidSlideTask()
{
    cancel();
    delete d;
}

void VidSlideTask::run()
{
    // ---------------------------------------------
    // Setup output video file

    QUrl dest       = d->settings->outputDir;
    dest            = dest.adjusted(QUrl::StripTrailingSlash);
    dest.setPath(dest.path() + QLatin1String("/videoslideshow.") + d->settings->videoFormat());
    QString outFile = dest.toLocalFile();
    QFileInfo fi(outFile);

    if (fi.exists() && d->settings->conflictRule != FileSaveConflictBox::OVERWRITE)
    {
        outFile = DFileOperations::getUniqueFileUrl(dest).toLocalFile();
    }

    // ---------------------------------------------
    // Setup Video Encoder

    VideoEncoder* const venc = VideoEncoder::create("FFmpeg");
    venc->setCodecName(d->settings->videoCodec());
    venc->setBitRate(d->settings->videoBitRate());
    venc->setFrameRate(d->settings->videoFrameRate());

    QSize osize = d->settings->videoSize();
    venc->setWidth(osize.width());
    venc->setHeight(osize.height());

    if (!venc->open())
    {
        emit signalMessage(i18n("Failed to open video encoder"), true);
        qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open video encoder";
        emit signalDone(false);
        return;
    }

    // ---------------------------------------------
    // Setup Audio Encoder

    AudioEncoder* const aenc = AudioEncoder::create("FFmpeg");
    aenc->setCodecName(QLatin1String("mp2"));
    aenc->setBitRate(d->settings->abitRate);

    if (!aenc->open())
    {
        emit signalMessage(i18n("Failed to open audio encoder"), true);
        qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open audio encoder";
        emit signalDone(false);
        return;
    }

    // ---------------------------------------------
    // Setup Muxer

    AVMuxer mux;
    mux.setMedia(outFile);
    mux.copyProperties(venc);  // Setup video encoder
    mux.copyProperties(aenc);  // Setup audio encoder
/*
    // Segments muxer ffmpeg options. See : https://www.ffmpeg.org/ffmpeg-formats.html#Options-11
    QVariantHash avfopt;
    avfopt[QLatin1String("segment_time")]      = 4;
    avfopt[QLatin1String("segment_list_size")] = 0;
    avfopt[QLatin1String("segment_format")]    = QLatin1String("mpegts");
    avfopt[QLatin1String("segment_list")]      = outFile.left(outFile.lastIndexOf(QLatin1Char('/'))+1)
                                                              .append(QLatin1String("index.m3u8"));
    QVariantHash muxopt;
    muxopt[QLatin1String("avformat")]          = avfopt;

    mux.setOptions(muxopt);
*/
    if (!mux.open())
    {
        emit signalMessage(i18n("Failed to open muxer"), true);
        qCWarning(DIGIKAM_GENERAL_LOG) << "Failed to open muxer";
        emit signalDone(false);
        return;
    }

    // ---------------------------------------------
    // Setup Material Cache & Segments Plan

    const bool useCache = d->settings->enableMaterialCache && !d->settings->materialCacheDir().isEmpty();
    VidSlideMaterialCache cache(d->settings->materialCacheDir());

    if (useCache)
    {
        cache.loadManifest();

        if (!d->settings->discardedMaterials.isEmpty())
        {
            cache.pruneDiscarded(d->settings->discardedMaterials);
            d->settings->discardedMaterials.clear();
            emit signalMessage(i18n("Pruned discarded cached materials."), false);
        }
    }

    const QList<Private::SlideSegment> segments = d->buildSegments();
    const int totalItems = qMax(1, d->settings->inputImages.count());
    int processedMedia   = 0;

    QImage qiimg = FrameUtils::makeFramedImage(QString(), osize);

    // ---------------------------------------------
    // Loop to encode frames with planned segments

    TransitionMngr transmngr;
    transmngr.setOutputSize(osize);

    EffectMngr effmngr;
    effmngr.setOutputSize(osize);

    for (int i = 0 ; i < segments.count() && !m_cancel ; ++i)
    {
        const Private::SlideSegment& seg = segments.at(i);

        if (seg.kind == Private::SlideSegment::Video)
        {
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("video"), seg.filePath, osize, seg.frames);

            const bool hitCache = useCache &&
                                  cache.hasValidVideoClip(cacheKey, seg.filePath, osize, seg.frames);

            if (hitCache)
            {
                emit signalMessage(i18n("Reusing cached video clips for %1", seg.title), false);
                QImage firstImg = cache.videoFirstFrame(cacheKey);
                QImage lastImg  = cache.videoLastFrame(cacheKey);

                if (!firstImg.isNull())
                {
                    d->encodeTransition(qiimg, firstImg, transmngr, venc, aenc, mux, &m_cancel);
                }

                if (!m_cancel &&
                    d->streamCachedVideoClip(cache.videoClipFile(cacheKey),
                                             seg.frames, venc, aenc, mux, &m_cancel))
                {
                    qiimg = lastImg.isNull() ? firstImg : lastImg;
                }
            }
            else
            {
                emit signalMessage(i18n("Extracting 3 story segments from video %1...", seg.title), false);
                const QVector<QImage> clipFrames = d->extractStoryVideoFrames(
                    seg.filePath, osize, seg.frames, d->settings->videoClipCount, &m_cancel);

                if (!clipFrames.isEmpty() && !m_cancel)
                {
                    const QImage& firstImg = clipFrames.first();
                    const QImage& lastImg  = clipFrames.last();

                    d->encodeTransition(qiimg, firstImg, transmngr, venc, aenc, mux, &m_cancel);

                    for (const QImage& cf : clipFrames)
                    {
                        if (m_cancel)
                        {
                            break;
                        }

                        VideoFrame frame(cf);
                        d->encodeFrame(frame, venc, aenc, mux);
                    }

                    qiimg = lastImg;

                    if (useCache && !m_cancel)
                    {
                        const QString clipFile = cache.videoClipFile(cacheKey);
                        QDir().mkpath(QFileInfo(clipFile).absolutePath());

                        if (d->writeVideoClipCache(clipFile, clipFrames, osize, d->settings->videoFrameRate()))
                        {
                            cache.saveVideoClipMeta(cacheKey, seg.title, seg.filePath,
                                                    osize, seg.frames, firstImg, lastImg);
                        }
                    }
                }
            }

            ++processedMedia;
            emit signalMessage(i18n("Encoding video %1 Done", seg.title), false);
            emit signalProgress(qMin(totalItems, processedMedia));
            continue;
        }

        // Still frame segments: Prologue, Preface, or Photo
        QImage qoimg;
        const bool isTitleCard = (seg.kind == Private::SlideSegment::Prologue ||
                                  seg.kind == Private::SlideSegment::Preface);

        if (seg.kind == Private::SlideSegment::Prologue)
        {
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("prologue"), seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                emit signalMessage(i18n("Reusing cached prologue title: %1", seg.title), false);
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
        else if (seg.kind == Private::SlideSegment::Preface)
        {
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("preface"), seg.filePath + QLatin1Char('|') + seg.title, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, QString(), osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                emit signalMessage(i18n("Reusing cached chapter preface: %1", seg.title), false);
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
                                    (d->settings->enableAutoOrient ? QLatin1String("|autoOrient") : QString());
            const QString cacheKey = VidSlideMaterialCache::computeKey(
                QLatin1String("photo"), cacheId, osize, seg.frames);

            if (useCache && cache.hasValidPhoto(cacheKey, seg.filePath, osize))
            {
                qoimg = cache.loadPhoto(cacheKey);
                emit signalMessage(i18n("Reusing cached photo material: %1", seg.title), false);
            }
            else
            {
                qoimg = FrameUtils::makeFramedImage(seg.filePath, osize, d->settings->enableAutoOrient);

                if (useCache)
                {
                    cache.savePhoto(cacheKey, QLatin1String("photo"), seg.title,
                                    seg.filePath, osize, seg.frames, qoimg);
                }
            }
        }

        // -- Transition encoding ----------

        d->encodeTransition(qiimg, qoimg, transmngr, venc, aenc, mux, &m_cancel);

        // -- Still frames encoding ----------

        if (!m_cancel)
        {
            VideoFrame frame;
            int count = 0;
            int tmout = 0;
            effmngr.setFrames(seg.frames);
            effmngr.setImage(qoimg);
            effmngr.setEffect(isTitleCard ? EffectMngr::None : d->settings->vEffect);

            do
            {
                qiimg = effmngr.currentFrame(tmout);
                frame = VideoFrame(qiimg);

                if (d->encodeFrame(frame, venc, aenc, mux))
                {
                    ++count;
                }
            }
            while (count < seg.frames && !m_cancel);
        }

        if (seg.kind == Private::SlideSegment::Photo)
        {
            ++processedMedia;
            emit signalMessage(i18n("Encoding %1 Done", seg.filePath), false);
            emit signalProgress(qMin(totalItems, processedMedia));
        }
        else
        {
            emit signalMessage(i18n("Encoded title segment: %1", seg.title), false);
        }
    }

    // Final transition out to black frame
    if (!m_cancel)
    {
        const QImage endBlack = FrameUtils::makeFramedImage(QString(), osize);
        d->encodeTransition(qiimg, endBlack, transmngr, venc, aenc, mux, &m_cancel);
    }

    if (useCache && !m_cancel)
    {
        cache.saveManifest();
    }

    // ---------------------------------------------
    // Get delayed frames

    qCDebug(DIGIKAM_GENERAL_LOG) << "Encode delayed frames...";

    while (venc->encode() && !m_cancel)
    {
        Packet vpkt(venc->encoded());

        if (vpkt.isValid())
            mux.writeVideo(vpkt);

        Packet apkt(aenc->encoded());

        if (apkt.isValid())
            mux.writeAudio(apkt);
    }

    // ---------------------------------------------
    // Cleanup

    venc->close();
    aenc->close();
    mux.close();

    if (!m_cancel)
    {
        emit signalMessage(i18n("Output video is %1", outFile), false);
        d->settings->outputVideo = outFile;
    }

    emit signalDone(!m_cancel);
}

} // namespace Digikam
