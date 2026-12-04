/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-25
 * Description : a tool to generate video slideshow from images.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "vidslidesettings.h"

// C++ includes

#include <algorithm>

// Qt includes

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

// KDE includes

#include <klocalizedstring.h>
#include <kconfiggroup.h>

// Local includes

#include "digikam_globals.h"

namespace Digikam
{

void VidSlideSettings::readSettings(const KConfigGroup& group)
{
    selMode      = (Selection)group.readEntry("SelMode",
                   (int)IMAGES);
    imgFrames    = group.readEntry("ImgFrames",
                   125);
    vStandard    = (VidStd)group.readEntry("VStandard",
                   (int)PAL);
    vbitRate     = (VidBitRate)group.readEntry("VBitRate",
                   (int)VBR12);
    vCodec       = (VidCodec)group.readEntry("VCodec",
                   (int)X264);
    vType        = (VidType)group.readEntry("VType",
                   (int)BLUERAY);
    vFormat      = (VidFormat)group.readEntry("VFormat",
                   (int)MP4);
    vEffect      = (EffectMngr::EffectType)group.readEntry("VEffect",
                   (int)EffectMngr::None);
    externalEffectId     = group.readEntry("ExternalEffectId", QString());
    abitRate     = group.readEntry("ABitRate",
                   64000);
    transition   = (TransitionMngr::TransType)group.readEntry("Transition",
                   (int)TransitionMngr::None);
    externalTransitionId = group.readEntry("ExternalTransitionId", QString());
    conflictRule = (FileSaveConflictBox::ConflictRule)group.readEntry("ConflictRule",
                   (int)FileSaveConflictBox::DIFFNAME);
    outputDir    = group.readEntry("OutputDir",
                   QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    audioTrack   = group.readEntry("AudioTrack",
                   QString());
    audioMood    = (AudioMood)group.readEntry("AudioMood",
                   (int)AudioRandomMood);
    outputPlayer = (VidPlayer)group.readEntry("OutputPlayer",
                   (int)INTERNAL);
    ffmpegPath   = group.readEntry("FFmpegPath",
                   defaultFFmpegSearchPaths().constFirst());
    equalize     = group.readEntry("Equalize",
                   false);
    strength     = group.readEntry("Strength",
                   5);
    enablePrologue       = group.readEntry("EnablePrologue",       true);
    enableEpilogue       = group.readEntry("EnableEpilogue",       true);
    epilogueTitle        = group.readEntry("EpilogueTitle",        QString());
    titleFrames          = group.readEntry("TitleFrames",          75);
    enableSubdirPrefaces = group.readEntry("EnableSubdirPrefaces", true);
    enableVideoClips     = group.readEntry("EnableVideoClips",     true);
    videoClipCount       = group.readEntry("VideoClipCount",       3);
    videoClipSeconds     = group.readEntry("VideoClipSeconds",     3.0);
    enableAutoOrient     = group.readEntry("EnableAutoOrient",     true);
    autoEnhancePhoto     = group.readEntry("AutoEnhancePhoto",     true);
    enableMaterialCache  = group.readEntry("EnableMaterialCache",  true);
    loadSavedOrientations();
    loadSavedSelectionState();
}

void VidSlideSettings::writeSettings(KConfigGroup& group)
{
    group.writeEntry("SelMode",      (int)selMode);
    group.writeEntry("ImgFrames",    imgFrames);
    group.writeEntry("VStandard",    (int)vStandard);
    group.writeEntry("VBitRate",     (int)vbitRate);
    group.writeEntry("VCodec",       (int)vCodec);
    group.writeEntry("VType",        (int)vType);
    group.writeEntry("VFormat",      (int)vFormat);
    group.writeEntry("VEffect",              (int)vEffect);
    group.writeEntry("ExternalEffectId",     externalEffectId);
    group.writeEntry("Transition",           (int)transition);
    group.writeEntry("ExternalTransitionId", externalTransitionId);
    group.writeEntry("ABitRate",     abitRate);
    group.writeEntry("ConflictRule", (int)conflictRule);
    group.writeEntry("OutputDir",    outputDir);
    group.writeEntry("AudioTrack",   audioTrack);
    group.writeEntry("AudioMood",    (int)audioMood);
    group.writeEntry("OutputPlayer", (int)outputPlayer);
    group.writeEntry("FFmpegPath",   ffmpegPath);
    group.writeEntry("Equalize",     equalize);
    group.writeEntry("Strength",     strength);
    group.writeEntry("EnablePrologue",       enablePrologue);
    group.writeEntry("EnableEpilogue",       enableEpilogue);
    group.writeEntry("EpilogueTitle",        epilogueTitle);
    group.writeEntry("TitleFrames",          titleFrames);
    group.writeEntry("EnableSubdirPrefaces", enableSubdirPrefaces);
    group.writeEntry("EnableVideoClips",     enableVideoClips);
    group.writeEntry("VideoClipCount",       videoClipCount);
    group.writeEntry("VideoClipSeconds",     videoClipSeconds);
    group.writeEntry("EnableAutoOrient",     enableAutoOrient);
    group.writeEntry("AutoEnhancePhoto",     autoEnhancePhoto);
    group.writeEntry("EnableMaterialCache",  enableMaterialCache);
}

QSize VidSlideSettings::videoSize() const
{
    return videoSizeFromType(vType);
}

QSize VidSlideSettings::videoSizeFromType(VidType type)
{
    QSize s;

    switch (type)
    {
        case QVGA:
        {
            s = QSize(320, 180);
            break;
        }

        case VCD1:
        {
            s = QSize(352, 240);
            break;
        }

        case VCD2:
        {
            s = QSize(352, 288);
            break;
        }

        case CVD1:
        {
            s = QSize(352, 480);
            break;
        }

        case CVD2:
        {
            s = QSize(352, 576);
            break;
        }

        case HVGA:
        {
            s = QSize(480, 270);
            break;
        }

        case SVCD1:
        {
            s = QSize(480, 480);
            break;
        }

        case SDTV1:
        {
            s = QSize(528, 480);
            break;
        }

        case SDTV2:
        {
            s = QSize(544, 480);
            break;
        }

        case EDTV1:
        {
            s = QSize(544, 576);
            break;
        }

        case SVCD2:
        {
            s = QSize(480, 576);
            break;
        }

        case EGA:
        {
            s = QSize(640, 350);
            break;
        }

        case VGA:
        {
            s = QSize(640, 480);
            break;
        }

        case SDTV3:
        {
            s = QSize(704, 480);
            break;
        }

        case EDTV2:
        {
            s = QSize(704, 576);
            break;
        }

        case DVD1:
        {
            s = QSize(720, 480);
            break;
        }

        case DVD2:
        {
            s = QSize(720, 576);
            break;
        }

        case WVGA:
        {
            s = QSize(800, 450);
            break;
        }

        case SVGA:
        {
            s = QSize(800, 600);
            break;
        }

        case DVGA:
        {
            s = QSize(960, 640);
            break;
        }

        case XVGA:
        {
            s = QSize(1024, 576);
            break;
        }

        case HDTV:
        {
            s = QSize(1280, 720);
            break;
        }

        case WXGA1:
        {
            s = QSize(1280, 768);
            break;
        }

        case WXGA2:
        {
            s = QSize(1280, 800);
            break;
        }

        case SXGA:
        {
            s = QSize(1280, 1024);
            break;
        }

        case SXGAPLUS:
        {
            s = QSize(1400, 1050);
            break;
        }

        case WSXGA:
        {
            s = QSize(1440, 900);
            break;
        }

        case UXGA:
        {
            s = QSize(1600, 1200);
            break;
        }

        case HDPLUS:
        {
            s = QSize(1600, 900);
            break;
        }

        case WSXGAPLUS:
        {
            s = QSize(1680, 1050);
            break;
        }

        case WUXGA:
        {
            s = QSize(1920, 1200);
            break;
        }

        case TXGA:
        {
            s = QSize(1920, 1440);
            break;
        }

        case QXGA:
        {
            s = QSize(2048, 1536);
            break;
        }

        case UWFHD:
        {
            s = QSize(2560, 1080);
            break;
        }

        case WQHD:
        {
            s = QSize(2560, 1440);
            break;
        }

        case WQXGA:
        {
            s = QSize(2560, 1600);
            break;
        }

        case QSXGA:
        {
            s = QSize(2560, 2048);
            break;
        }

        case QSXGAPLUS:
        {
            s = QSize(2800, 2100);
            break;
        }

        case WQXGAPLUS:
        {
            s = QSize(3200, 1800);
            break;
        }

        case WQSXGA:
        {
            s = QSize(3200, 2048);
            break;
        }

        case QUXGA:
        {
            s = QSize(3200, 2400);
            break;
        }

        case UHD4K:
        {
            s = QSize(3840, 2160);
            break;
        }

        case WQUXGA:
        {
            s = QSize(3840, 2400);
            break;
        }

        case HXGA:
        {
            s = QSize(4096, 3072);
            break;
        }

        case UHD5K:
        {
            s = QSize(5120, 2880);
            break;
        }

        case WHXGA:
        {
            s = QSize(5120, 3200);
            break;
        }

        case HSXGA:
        {
            s = QSize(5120, 4096);
            break;
        }

        case UHD6K:
        {
            s = QSize(6016, 3384);
            break;
        }

        case WHSXGA:
        {
            s = QSize(6400, 4096);
            break;
        }

        case HUXGA:
        {
            s = QSize(6400, 4800);
            break;
        }

        case UHD8K:
        {
            s = QSize(7680, 4320);
            break;
        }

        case WHUXGA:
        {
            s = QSize(7680, 4800);
            break;
        }

        case UW10K:
        {
            s = QSize(10240, 4320);
            break;
        }

        case UW16K:
        {
            s = QSize(15360, 8640);
            break;
        }

        default: // BLUERAY
        {
            s = QSize(1920, 1080);
            break;
        }
    }

    return s;
}

bool VidSlideSettings::isVideoTVFormat(VidType type)
{
    switch (type)
    {
        case VCD1:
        case VCD2:
        case CVD1:
        case CVD2:
        case SVCD1:
        case SDTV1:
        case SDTV2:
        case EDTV1:
        case SVCD2:
        case SDTV3:
        case EDTV2:
        case DVD1:
        case DVD2:
        case HDTV:
        case BLUERAY:
        case UHD4K:
        case UHD8K:
        {
            return true;
        }

        default:
        {
            return false;
        }
    }
}

QMap<VidSlideSettings::VidType, QString> VidSlideSettings::videoTypeNames()
{
    QMap<VidType, QString> types;

    types[QVGA]      = i18nc("Video Type: QVGA",      "QVGA - 320x180 - 16:9");
    types[VCD1]      = i18nc("Video Type: VCD1",      "VCD - 352x240 - 7:5");
    types[VCD2]      = i18nc("Video Type: VCD2",      "VCD - 352x288 - 6:5");
    types[CVD1]      = i18nc("Video Type: CVD1",      "CVD - 352x480 - 4:3");
    types[CVD2]      = i18nc("Video Type: CVD2",      "CVD - 352x576 - 16:9");
    types[HVGA]      = i18nc("Video Type: HVGA",      "HVGA - 480x270 - 16:9");
    types[SVCD1]     = i18nc("Video Type: SVCD1",     "SVCD - 480x480 - 1:1");
    types[SDTV1]     = i18nc("Video Type: SDTV1",     "SDTV - 528x480 - 11:10");
    types[SDTV2]     = i18nc("Video Type: SDTV2",     "SDTV - 544x480 - 17:15");
    types[EDTV1]     = i18nc("Video Type: EDTV1",     "EDTV - 544x576 - 17:18");
    types[SVCD2]     = i18nc("Video Type: SVCD2",     "SVCD - 480x576 - 5:6");
    types[EGA]       = i18nc("Video Type: EGA",       "EGA - 640x350 - 16:9");
    types[VGA]       = i18nc("Video Type: VGA",       "VGA - 640x480 - 4:3");
    types[SDTV3]     = i18nc("Video Type: SDTV3",     "SDTV - 704x480 - 22:15");
    types[EDTV2]     = i18nc("Video Type: EDTV2",     "EDTV - 704x576 - 11:9");
    types[DVD1]      = i18nc("Video Type: DVD",       "DVD - 720x480 - 3:2");
    types[DVD2]      = i18nc("Video Type: DVD",       "DVD - 720x576 - 5:4");
    types[WVGA]      = i18nc("Video Type: WVGA",      "WVGA - 800x450 - 16:9");
    types[SVGA]      = i18nc("Video Type: SVGA",      "SVGA - 800x600 - 4:3");
    types[DVGA]      = i18nc("Video Type: DVGA",      "DVGA - 960x640 - 3:2");
    types[XVGA]      = i18nc("Video Type: XVGA",      "XVGA - 1024x576 - 16:9");
    types[HDTV]      = i18nc("Video Type: HDTV",      "HDTV - 1280x720 - 16:9");
    types[WXGA1]     = i18nc("Video Type: WXGA1",     "WXGA - 1280x768 - 5:3");
    types[WXGA2]     = i18nc("Video Type: WXGA2",     "WXGA - 1280x800 - 8:5");
    types[SXGA]      = i18nc("Video Type: SXGA",      "SXGA - 1280x1024 - 5:4");
    types[SXGAPLUS]  = i18nc("Video Type: SXGAPLUS",  "SXGAPLUS - 1400x1050 - 4:3");
    types[WSXGA]     = i18nc("Video Type: WSXGA",     "WSXGA - 1440x900 - 8:5");
    types[HDPLUS]    = i18nc("Video Type: HDPLUS",    "HDPLUS - 1600x900 - 16:9");
    types[WSXGAPLUS] = i18nc("Video Type: WSXGAPLUS", "WSXGAPLUS - 1680x1050 - 8:5");
    types[UXGA]      = i18nc("Video Type: UXGA",      "UXGA - 1600x1200 - 4:3");
    types[BLUERAY]   = i18nc("Video Type: BLUERAY",   "BLUERAY - 1920x1080 - 16:9");
    types[WUXGA]     = i18nc("Video Type: WUXGA",     "WUXGA - 1920x1200 - 8:5");
    types[TXGA]      = i18nc("Video Type: TXGA",      "TXGA - 1920x1440 - 7:5");
    types[QXGA]      = i18nc("Video Type: QXGA",      "QXGA - 2048x1536 - 4:3");
    types[UWFHD]     = i18nc("Video Type: UWFHD",     "UWFHD - 2560x1080 - 21:9");
    types[WQHD]      = i18nc("Video Type: WQHD",      "WQHD - 2560x1440 - 16:9");
    types[WQXGA]     = i18nc("Video Type: WQXGA",     "WQXGA - 2560x1600 - 8:5");
    types[QSXGA]     = i18nc("Video Type: QSXGA",     "QSXGA - 2560x2048 - 5:4");
    types[QSXGAPLUS] = i18nc("Video Type: QSXGAPLUS", "QSXGAPLUS - 2800x2100 - 4:3");
    types[WQXGAPLUS] = i18nc("Video Type: WQXGAPLUS", "WQXGAPLUS - 3200x1800 - 16:9");
    types[WQSXGA]    = i18nc("Video Type: WQSXGA",    "WQSXGA - 3200x2048 - 25:16");
    types[QUXGA]     = i18nc("Video Type: QUXGA",     "QUXGA - 3200x2400 - 4:3");
    types[UHD4K]     = i18nc("Video Type: UHD4K",     "UHD4K - 3840x2160 - 16:9");
    types[WQUXGA]    = i18nc("Video Type: WQUXGA",    "WQUXGA - 3840x2400 - 8:5");
    types[HXGA]      = i18nc("Video Type: HXGA",      "HXGA - 4096x3072 - 4:3");
    types[UHD5K]     = i18nc("Video Type: UHD5K",     "UHD5K - 5120x2880 - 16:9");
    types[WHXGA]     = i18nc("Video Type: WHXGA",     "WHXGA - 5120x3200 - 8:5");
    types[HSXGA]     = i18nc("Video Type: HSXGA",     "HSXGA - 5120x4096 - 5:4");
    types[UHD6K]     = i18nc("Video Type: UHD6K",     "UHD6K - 6016x3384 - 16:9");
    types[WHSXGA]    = i18nc("Video Type: WHSXGA",    "WHSXGA - 6400x4096 - 25:16");
    types[HUXGA]     = i18nc("Video Type: HUXGA",     "HUXGA - 6400x4800 - 4:3");
    types[UHD8K]     = i18nc("Video Type: UHD8K",     "UHD8K - 7680x4320 - 16:9");
    types[WHUXGA]    = i18nc("Video Type: WHUXGA",    "WHUXGA - 7680x4800 - 8:5");
    types[UW10K]     = i18nc("Video Type: UW10K",     "UW10K - 10240x4320 - 21:9");
    types[UW16K]     = i18nc("Video Type: UW16K",     "UW16K - 15360x8640 - 16:9");

    return types;
}

int VidSlideSettings::videoBitRate() const
{
    int b;

    switch (vbitRate)
    {
        case VBR04:
        {
            b = 400000;
            break;
        }

        case VBR05:
        {
            b = 500000;
            break;
        }

        case VBR10:
        {
            b = 1000000;
            break;
        }

        case VBR15:
        {
            b = 1500000;
            break;
        }

        case VBR20:
        {
            b = 2000000;
            break;
        }

        case VBR25:
        {
            b = 2500000;
            break;
        }

        case VBR30:
        {
            b = 3000000;
            break;
        }

        case VBR40:
        {
            b = 4000000;
            break;
        }

        case VBR45:
        {
            b = 4500000;
            break;
        }

        case VBR50:
        {
            b = 5000000;
            break;
        }

        case VBR60:
        {
            b = 6000000;
            break;
        }

        case VBR80:
        {
            b = 8000000;
            break;
        }

        default: // VBR12
        {
            b = 1200000;
            break;
        }
    }

    return b;
}

qreal VidSlideSettings::videoFrameRate() const
{
    qreal fr;

    switch (vStandard)
    {
        case NTSC:
        {
            fr = 29.97;
            break;
        }

        default: // PAL
        {
            fr = 25.0;
            break;
        }
    }

    return fr;
}

QString VidSlideSettings::videoCodec() const
{
    QString cod;

    switch (vCodec)
    {
        case MJPEG:
        {
            cod = QLatin1String("mjpeg");
            break;
        }

        case MPEG2:
        {
            cod = QLatin1String("mpeg2video");
            break;
        }

        case MPEG4:
        {
            cod = QLatin1String("mpeg4");
            break;
        }

        case WEBMVP8:
        {
            cod = QLatin1String("libvpx");
            break;
        }

        case FLASH:
        {
            cod = QLatin1String("flv");
            break;
        }

        case THEORA:
        {
            cod = QLatin1String("libtheora");
            break;
        }

        case WMV7:
        {
            cod = QLatin1String("wm1");
            break;
        }

        case WMV8:
        {
            cod = QLatin1String("wm2");
            break;
        }

        case WMV9:
        {
            cod = QLatin1String("wm3");
            break;
        }

        default: // X264
        {
            cod = QLatin1String("libx264");
            break;
        }
    }

    return cod;
}

QString VidSlideSettings::videoFormat() const
{
    QString frm;

    switch (vFormat)
    {
        case AVI:
        {
            frm = QLatin1String("avi");
            break;
        }

        case MKV:
        {
            frm = QLatin1String("mkv");
            break;
        }

        case MPG:
        {
            frm = QLatin1String("mpg");
            break;
        }

        default: // MP4
        {
            frm = QLatin1String("mp4");
            break;
        }
    }

    return frm;
}

QMap<VidSlideSettings::VidBitRate, QString> VidSlideSettings::videoBitRateNames()
{
    QMap<VidBitRate, QString> br;

    br[VBR04]  = i18nc("Video Bit Rate 400000",  "400k");
    br[VBR05]  = i18nc("Video Bit Rate 500000",  "500k");
    br[VBR10]  = i18nc("Video Bit Rate 1000000", "1000k");
    br[VBR12]  = i18nc("Video Bit Rate 1200000", "1200k");
    br[VBR15]  = i18nc("Video Bit Rate 1500000", "1500k");
    br[VBR20]  = i18nc("Video Bit Rate 2000000", "2000k");
    br[VBR25]  = i18nc("Video Bit Rate 2500000", "2500k");
    br[VBR30]  = i18nc("Video Bit Rate 3000000", "3000k");
    br[VBR40]  = i18nc("Video Bit Rate 4000000", "4000k");
    br[VBR45]  = i18nc("Video Bit Rate 4500000", "4500k");
    br[VBR50]  = i18nc("Video Bit Rate 5000000", "5000k");
    br[VBR60]  = i18nc("Video Bit Rate 6000000", "6000k");
    br[VBR80]  = i18nc("Video Bit Rate 8000000", "8000k");

    return br;
}

QMap<VidSlideSettings::VidStd, QString> VidSlideSettings::videoStdNames()
{
    QMap<VidStd, QString> std;

    std[PAL]  = i18nc("Video Standard PAL",  "PAL - 25 FPS");
    std[NTSC] = i18nc("Video Standard NTSC", "NTSC - 29.97 FPS");

    return std;
}

QMap<VidSlideSettings::VidCodec, QString> VidSlideSettings::videoCodecNames()
{
    QMap<VidCodec, QString> codecs;

    // NOTE: Some video codecs are currently disabled due to incompatibility
    //       with bits rate, frames rate, or video sizes. This need some investiguations.

    codecs[X264]    = i18nc("Video Codec X264",    "High Quality H.264 AVC/MPEG-4 AVC");
    codecs[MPEG4]   = i18nc("Video Codec MPEG4",   "DivX/XVid/MPEG-4");
    codecs[MPEG2]   = i18nc("Video Codec MPEG2",   "MPEG-2 Video");
/*
    codecs[MJPEG]   = i18nc("Video Codec MJPEG",   "Motion JPEG");
    codecs[WEBMVP8] = i18nc("Video Codec WEBMVP8", "WebM-VP8");
    codecs[THEORA]  = i18nc("Video Codec THEORA",  "Theora-VP3");
    codecs[FLASH]   = i18nc("Video Codec FLASH",   "Flash Video/Sorenson H.263");
    codecs[WMV7]    = i18nc("Video Codec WMV7",    "Window Media Video 7");
    codecs[WMV8]    = i18nc("Video Codec WMV8",    "Window Media Video 8");
    codecs[WMV9]    = i18nc("Video Codec WMV9",    "Window Media Video 9");
*/
    return codecs;
}

QMap<VidSlideSettings::VidFormat, QString> VidSlideSettings::videoFormatNames()
{
    QMap<VidFormat, QString> frm;

    frm[AVI] = i18nc("Video Standard AVI", "AVI - Audio Video Interleave");
    frm[MKV] = i18nc("Video Standard MKV", "MKV - Matroska");
    frm[MP4] = i18nc("Video Standard MP4", "MP4 - MPEG-4");
    frm[MPG] = i18nc("Video Standard MPG", "MPG - MPEG-2");

    return frm;
}

QMap<VidSlideSettings::VidPlayer, QString> VidSlideSettings::videoPlayerNames()
{
    QMap<VidPlayer, QString> pla;

    pla[NOPLAYER] = i18nc("Video Effect NOPLAYER",   "None");
    pla[INTERNAL] = i18nc("Video Standard INTERNAL", "Internal");
    pla[DESKTOP]  = i18nc("Video Standard DESKTOP",  "Default from Desktop");

    return pla;
}

QStringList VidSlideSettings::defaultFFmpegSearchPaths() const
{
    QStringList defPaths;

#ifdef Q_OS_MACOS

    defPaths << QLatin1String("/usr/local/bin");

    // digiKam Bundle PKG install path

    defPaths << macOSBundlePrefix() + QLatin1String("bin");

    // Std Macports & Homebrew install paths

    defPaths << QLatin1String("/opt/local/bin");
    defPaths << QLatin1String("/opt/homebrew/bin");

#endif

#ifdef Q_OS_WIN

    defPaths << QLatin1String("C:/Program Files/digiKam");

#endif

#ifdef Q_OS_UNIX

    defPaths << QLatin1String("/usr/bin");
    defPaths << QLatin1String("/usr/local/bin");
    defPaths << QLatin1String("/bin");

#endif

    return defPaths;
}

QString VidSlideSettings::detectRootDirectory() const
{
    if (inputImages.isEmpty())
    {
        return QString();
    }

    QStringList commonParts;
    bool first = true;

    for (const QUrl& url : inputImages)
    {
        const QString localFile = url.toLocalFile();

        if (localFile.isEmpty())
        {
            continue;
        }

        const QString dirPath   = QDir::cleanPath(QFileInfo(localFile).absolutePath());
        const QStringList parts = dirPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);

        if (first)
        {
            commonParts = parts;
            first       = false;
        }
        else
        {
            int matchLen     = 0;
            const int maxLen = qMin(commonParts.size(), parts.size());

            while (matchLen < maxLen && commonParts.at(matchLen) == parts.at(matchLen))
            {
                ++matchLen;
            }

            commonParts = commonParts.mid(0, matchLen);
        }
    }

    if (commonParts.isEmpty())
    {
        return QFileInfo(inputImages.first().toLocalFile()).absolutePath();
    }

    return QLatin1Char('/') + commonParts.join(QLatin1Char('/'));
}

QString VidSlideSettings::detectTopLevelName() const
{
    const QString rootDir = detectRootDirectory();

    if (rootDir.isEmpty())
    {
        return QString();
    }

    const QFileInfo fi(QDir::cleanPath(rootDir));
    return fi.fileName().isEmpty() ? fi.absoluteFilePath() : fi.fileName();
}

QString VidSlideSettings::subdirectoryForUrl(const QUrl& url, const QString& rootDir) const
{
    const QString localFile = url.toLocalFile();

    if (localFile.isEmpty() || rootDir.isEmpty())
    {
        return QString();
    }

    const int lastSlash = localFile.lastIndexOf(QLatin1Char('/'));

    if (lastSlash <= 0)
    {
        return QString();
    }

    const QString fileDir = localFile.left(lastSlash);

    if (fileDir == rootDir || !fileDir.startsWith(rootDir))
    {
        return QString();
    }

    if (fileDir.size() > rootDir.size() && fileDir.at(rootDir.size()) == QLatin1Char('/'))
    {
        return fileDir.mid(rootDir.size() + 1);
    }

    return QString();
}

namespace
{

bool extractDateKey(const QString& name, int& dateKey)
{
    static const QRegularExpression fullDateRe(
        QLatin1String("(19\\d{2}|20\\d{2})[-_.]?(0[1-9]|1[0-2])[-_.]?(0[1-9]|[12]\\d|3[01])"));
    const QRegularExpressionMatch fullMatch = fullDateRe.match(name);

    if (fullMatch.hasMatch())
    {
        const int y = fullMatch.captured(1).toInt();
        const int m = fullMatch.captured(2).toInt();
        const int d = fullMatch.captured(3).toInt();
        dateKey = (y * 10000) + (m * 100) + d;
        return true;
    }

    static const QRegularExpression ymRe(
        QLatin1String("(19\\d{2}|20\\d{2})[-_.]?(0[1-9]|1[0-2])(?!\\d)"));
    const QRegularExpressionMatch ymMatch = ymRe.match(name);

    if (ymMatch.hasMatch())
    {
        const int y = ymMatch.captured(1).toInt();
        const int m = ymMatch.captured(2).toInt();
        dateKey = (y * 10000) + (m * 100);
        return true;
    }

    dateKey = 0;
    return false;
}

} // anonymous namespace

bool VidSlideSettings::compareSubdirNames(const QString& a, const QString& b)
{
    const QString nameA = QFileInfo(a).fileName().isEmpty() ? a : QFileInfo(a).fileName();
    const QString nameB = QFileInfo(b).fileName().isEmpty() ? b : QFileInfo(b).fileName();

    int dateA = 0;
    int dateB = 0;
    const bool hasDateA = extractDateKey(nameA, dateA) || extractDateKey(a, dateA);
    const bool hasDateB = extractDateKey(nameB, dateB) || extractDateKey(b, dateB);

    if (hasDateA != hasDateB)
    {
        return hasDateA;
    }

    if (hasDateA && dateA != dateB)
    {
        return dateA < dateB;
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    const int cmp = collator.compare(nameA, nameB);

    if (cmp != 0)
    {
        return (cmp < 0);
    }

    return collator.compare(a, b) < 0;
}

QStringList VidSlideSettings::detectSubdirectories() const
{
    const QString rootDir = detectRootDirectory();

    if (rootDir.isEmpty())
    {
        return QStringList();
    }

    QStringList subdirs;
    QSet<QString> seen;

    for (const QUrl& url : inputImages)
    {
        const QString sub = subdirectoryForUrl(url, rootDir);

        if (!sub.isEmpty() && !seen.contains(sub))
        {
            seen.insert(sub);
            subdirs.append(sub);
        }
    }

    std::sort(subdirs.begin(), subdirs.end(), VidSlideSettings::compareSubdirNames);

    return subdirs;
}

QStringList VidSlideSettings::orderedSubdirectories() const
{
    const QStringList detected = detectSubdirectories();

    if (subdirOrder.isEmpty())
    {
        return detected;
    }

    QStringList ordered;
    QSet<QString> valid(detected.cbegin(), detected.cend());
    QSet<QString> added;

    for (const QString& sub : std::as_const(subdirOrder))
    {
        if (valid.contains(sub) && !added.contains(sub))
        {
            added.insert(sub);
            ordered.append(sub);
        }
    }

    for (const QString& sub : detected)
    {
        if (!added.contains(sub))
        {
            ordered.append(sub);
        }
    }

    return ordered;
}

void VidSlideSettings::syncDirectoryMetadata()
{
    const QString topName = detectTopLevelName();

    if (prologueTitle.isEmpty() && !topName.isEmpty())
    {
        prologueTitle = topName;
    }

    const QStringList subdirs = detectSubdirectories();
    QMap<QString, SubdirPreface> updated;

    for (const QString& sub : subdirs)
    {
        if (subdirPrefaces.contains(sub))
        {
            updated[sub] = subdirPrefaces.value(sub);
        }
        else
        {
            SubdirPreface pref;
            pref.enabled = true;
            pref.title   = QFileInfo(sub).fileName();
            updated[sub] = pref;
        }
    }

    subdirPrefaces = updated;
}

QString VidSlideSettings::materialCacheDir() const
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

    if (baseDir.isEmpty())
    {
        baseDir = QDir::homePath() + QLatin1String("/.local/share/digikam");
    }

    return QDir(baseDir).filePath(QLatin1String("videoslideshow_cache"));
}

bool VidSlideSettings::isVideoFile(const QString& filePath)
{
    if (filePath.isEmpty())
    {
        return false;
    }

    const QMimeType mime = QMimeDatabase().mimeTypeForFile(filePath, QMimeDatabase::MatchExtension);

    return mime.name().startsWith(QLatin1String("video/"));
}

QString VidSlideSettings::resolveWorkingFFmpegPath(const QString& configuredPath)
{
    auto isExecutableWorking = [](const QString& binPath) -> bool
    {
        if (binPath.isEmpty())
        {
            return false;
        }

        QProcess proc;
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, QStringList() << QLatin1String("-version"));

        if (!proc.waitForFinished(3000))
        {
            proc.kill();
            proc.waitForFinished(500);
            return false;
        }

        return (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0);
    };

    if (isExecutableWorking(configuredPath))
    {
        return configuredPath;
    }

    QStringList candidates;
    const QString inPath = QStandardPaths::findExecutable(QLatin1String("ffmpeg"));

    if (!inPath.isEmpty())
    {
        candidates << inPath;
    }

#ifdef Q_OS_MACOS
    candidates << QLatin1String("/opt/homebrew/bin/ffmpeg")
               << QLatin1String("/usr/local/bin/ffmpeg");
#elif defined(Q_OS_LINUX)
    candidates << QLatin1String("/usr/bin/ffmpeg")
               << QLatin1String("/usr/local/bin/ffmpeg");
#endif

    const QStringList defaults = VidSlideSettings().defaultFFmpegSearchPaths();

    for (const QString& dir : defaults)
    {
#ifdef Q_OS_WIN
        candidates << QDir(dir).filePath(QLatin1String("ffmpeg.exe"));
#else
        candidates << QDir(dir).filePath(QLatin1String("ffmpeg"));
#endif
    }

    for (const QString& cand : std::as_const(candidates))
    {
        if (cand != configuredPath && isExecutableWorking(cand))
        {
            return cand;
        }
    }

    return configuredPath;
}

namespace
{

QString orientationsStorePath()
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

    if (baseDir.isEmpty())
    {
        baseDir = QDir::homePath() + QLatin1String("/.local/share/digikam");
    }

    return QDir(baseDir).filePath(QLatin1String("videoslideshow_orientations.json"));
}

QString selectionStorePath()
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

    if (baseDir.isEmpty())
    {
        baseDir = QDir::homePath() + QLatin1String("/.local/share/digikam");
    }

    return QDir(baseDir).filePath(QLatin1String("videoslideshow_selection.json"));
}

QString orientationRelKey(const QString& filePath, const QString& rootDir)
{
    if (!rootDir.isEmpty() && filePath.startsWith(rootDir))
    {
        QString rel = filePath.mid(rootDir.size());

        while (rel.startsWith(QLatin1Char('/')) || rel.startsWith(QLatin1Char('\\')))
        {
            rel.remove(0, 1);
        }

        if (!rel.isEmpty())
        {
            return QDir::fromNativeSeparators(rel);
        }
    }

    return QString();
}

void writeOrientationsJson(const QHash<QString, int>& manual, const QHash<QString, int>& autoMap)
{
    const QString path = orientationsStorePath();
    QDir dir(QFileInfo(path).absolutePath());

    if (!dir.exists())
    {
        dir.mkpath(QLatin1String("."));
    }

    QJsonObject manObj;

    for (auto it = manual.constBegin(); it != manual.constEnd(); ++it)
    {
        manObj.insert(it.key(), it.value());
    }

    QJsonObject autoObj;

    for (auto it = autoMap.constBegin(); it != autoMap.constEnd(); ++it)
    {
        autoObj.insert(it.key(), it.value());
    }

    QJsonObject root;
    root.insert(QLatin1String("manual"), manObj);
    root.insert(QLatin1String("auto"),   autoObj);

    QFile f(path);

    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    }
}

} // anonymous namespace

void VidSlideSettings::loadSavedOrientations()
{
    manualRotations.clear();
    autoOrientations.clear();

    QFile f(orientationsStorePath());

    if (!f.open(QIODevice::ReadOnly))
    {
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());

    if (!doc.isObject())
    {
        return;
    }

    const QJsonObject root    = doc.object();
    const QJsonObject manObj  = root.value(QLatin1String("manual")).toObject();
    const QJsonObject autoObj = root.value(QLatin1String("auto")).toObject();

    for (auto it = manObj.constBegin(); it != manObj.constEnd(); ++it)
    {
        manualRotations.insert(it.key(), ((it.value().toInt() % 360) + 360) % 360);
    }

    for (auto it = autoObj.constBegin(); it != autoObj.constEnd(); ++it)
    {
        autoOrientations.insert(it.key(), ((it.value().toInt() % 360) + 360) % 360);
    }
}

void VidSlideSettings::saveOrientation(const QString& filePath, int angle, bool isManual)
{
    if (filePath.isEmpty())
    {
        return;
    }

    const int norm        = ((angle % 360) + 360) % 360;
    const QString relKey  = orientationRelKey(filePath, detectRootDirectory());

    if (isManual)
    {
        manualRotations.insert(filePath, norm);

        if (!relKey.isEmpty())
        {
            manualRotations.insert(relKey, norm);
        }
    }
    else
    {
        autoOrientations.insert(filePath, norm);

        if (!relKey.isEmpty())
        {
            autoOrientations.insert(relKey, norm);
        }
    }

    writeOrientationsJson(manualRotations, autoOrientations);
}

void VidSlideSettings::clearManualOrientation(const QString& filePath)
{
    if (filePath.isEmpty())
    {
        return;
    }

    const QString relKey = orientationRelKey(filePath, detectRootDirectory());
    manualRotations.remove(filePath);

    if (!relKey.isEmpty())
    {
        manualRotations.remove(relKey);
    }

    writeOrientationsJson(manualRotations, autoOrientations);
}

int VidSlideSettings::savedOrientationFor(const QString& filePath, bool* outIsManual) const
{
    if (filePath.isEmpty())
    {
        if (outIsManual) *outIsManual = false;
        return -1;
    }

    const QString relKey = orientationRelKey(filePath, detectRootDirectory());

    if (manualRotations.contains(filePath))
    {
        if (outIsManual) *outIsManual = true;
        return manualRotations.value(filePath);
    }

    if (!relKey.isEmpty() && manualRotations.contains(relKey))
    {
        if (outIsManual) *outIsManual = true;
        return manualRotations.value(relKey);
    }

    if (outIsManual) *outIsManual = false;

    if (autoOrientations.contains(filePath))
    {
        return autoOrientations.value(filePath);
    }

    if (!relKey.isEmpty() && autoOrientations.contains(relKey))
    {
        return autoOrientations.value(relKey);
    }

    return -1;
}

void VidSlideSettings::loadSavedSelectionState()
{
    excludedFiles.clear();
    subdirOrder.clear();

    QFile f(selectionStorePath());

    if (!f.open(QIODevice::ReadOnly))
    {
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());

    if (!doc.isObject())
    {
        return;
    }

    const QJsonObject root  = doc.object();
    const QJsonArray excl   = root.value(QLatin1String("excluded")).toArray();
    const QJsonArray order  = root.value(QLatin1String("subdirOrder")).toArray();

    for (const QJsonValue& v : excl)
    {
        const QString s = v.toString();

        if (!s.isEmpty())
        {
            excludedFiles.insert(s);
        }
    }

    for (const QJsonValue& v : order)
    {
        const QString s = v.toString();

        if (!s.isEmpty() && !subdirOrder.contains(s))
        {
            subdirOrder.append(s);
        }
    }
}

void VidSlideSettings::saveSelectionState() const
{
    const QString path = selectionStorePath();
    QDir dir(QFileInfo(path).absolutePath());

    if (!dir.exists())
    {
        dir.mkpath(QLatin1String("."));
    }

    QJsonObject root;
    QJsonArray excl;

    for (const QString& s : std::as_const(excludedFiles))
    {
        excl.append(s);
    }

    QJsonArray order;

    for (const QString& s : std::as_const(subdirOrder))
    {
        order.append(s);
    }

    root.insert(QLatin1String("excluded"),    excl);
    root.insert(QLatin1String("subdirOrder"), order);

    QFile f(path);

    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    }
}

bool VidSlideSettings::isFileExcluded(const QString& filePath) const
{
    if (filePath.isEmpty())
    {
        return false;
    }

    if (excludedFiles.contains(filePath))
    {
        return true;
    }

    const QString relKey = orientationRelKey(filePath, detectRootDirectory());
    return (!relKey.isEmpty() && excludedFiles.contains(relKey));
}

void VidSlideSettings::setFileExcluded(const QString& filePath, bool excluded)
{
    if (filePath.isEmpty())
    {
        return;
    }

    const QString relKey = orientationRelKey(filePath, detectRootDirectory());

    if (excluded)
    {
        excludedFiles.insert(filePath);

        if (!relKey.isEmpty())
        {
            excludedFiles.insert(relKey);
        }
    }
    else
    {
        excludedFiles.remove(filePath);

        if (!relKey.isEmpty())
        {
            excludedFiles.remove(relKey);
        }
    }

    saveSelectionState();
}

void VidSlideSettings::resetExcludedFiles()
{
    excludedFiles.clear();
    saveSelectionState();
}

QMap<VidSlideSettings::AudioMood, QString> VidSlideSettings::audioMoodNames()
{
    QMap<AudioMood, QString> map;
    map[AudioNone]          = i18nc("Audio Mood: None",          "None (Silent)");
    map[AudioCustomFile]    = i18nc("Audio Mood: Custom File",   "Custom Audio File...");
    map[AudioWarmAcoustic]  = i18nc("Audio Mood: Warm Acoustic", "Warm Acoustic Strings");
    map[AudioCalmAmbient]   = i18nc("Audio Mood: Calm Ambient",  "Calm Healing Ambient");
    map[AudioUpbeatTravel]  = i18nc("Audio Mood: Upbeat Travel", "Upbeat Travel Rhythm");
    map[AudioRomanticPiano] = i18nc("Audio Mood: Romantic",      "Romantic Soft Piano");
    map[AudioCinematicEpic] = i18nc("Audio Mood: Cinematic",     "Cinematic Warm Swell");
    map[AudioRandomMood]    = i18nc("Audio Mood: Random",        "Random Mood (Auto-Switch)");
    return map;
}

QString VidSlideSettings::generateMoodAudioTrack(AudioMood mood,
                                                 const QString& ffmpegBin,
                                                 const QString& destDir,
                                                 double durationSec)
{
    if (mood == AudioNone || mood == AudioCustomFile || ffmpegBin.isEmpty() || destDir.isEmpty())
    {
        return QString();
    }

    AudioMood resolved = mood;

    if (resolved == AudioRandomMood)
    {
        static const AudioMood choices[] =
        {
            AudioWarmAcoustic,
            AudioCalmAmbient,
            AudioUpbeatTravel,
            AudioRomanticPiano,
            AudioCinematicEpic
        };
        resolved = choices[QRandomGenerator::global()->bounded(5)];
    }

    QDir dir(destDir);

    if (!dir.exists())
    {
        dir.mkpath(QLatin1String("."));
    }

    const QString outWav = dir.filePath(QString::fromLatin1("mood_bgm_%1.wav").arg((int)resolved));
    QString expr;
    QString postFilter = QLatin1String("lowpass=f=2400,afade=t=in:st=0:d=1.2,afade=t=out:st=22.5:d=1.5");

    switch (resolved)
    {
        case AudioWarmAcoustic:
            // C-G-Am-F gentle plucked harmonic progression (6s per chord = 24s loop)
            expr = QLatin1String(
                "0.16*exp(-3.5*mod(t,0.75))*(sin(2*PI*(if(lt(mod(t,24),6),261.63,if(lt(mod(t,24),12),196.00,if(lt(mod(t,24),18),220.00,174.61))))*t)"
                "+0.55*sin(2*PI*(if(lt(mod(t,24),6),329.63,if(lt(mod(t,24),12),246.94,if(lt(mod(t,24),18),261.63,220.00))))*t)"
                "+0.40*sin(2*PI*(if(lt(mod(t,24),6),392.00,if(lt(mod(t,24),12),293.66,if(lt(mod(t,24),18),329.63,261.63))))*t))"
                "|0.16*exp(-3.5*mod(t+0.375,0.75))*(sin(2*PI*(if(lt(mod(t,24),6),261.63,if(lt(mod(t,24),12),196.00,if(lt(mod(t,24),18),220.00,174.61))))*t)"
                "+0.55*sin(2*PI*(if(lt(mod(t,24),6),392.00,if(lt(mod(t,24),12),293.66,if(lt(mod(t,24),18),329.63,261.63))))*t))");
            break;

        case AudioCalmAmbient:
            // Lush pentatonic ambient pad with slow breathing swell
            expr = QLatin1String(
                "0.14*(0.7+0.3*sin(2*PI*0.125*t))*(sin(2*PI*220*t)+0.65*sin(2*PI*277.18*t)+0.5*sin(2*PI*329.63*t)+0.35*sin(2*PI*440*t))"
                "|0.14*(0.7+0.3*cos(2*PI*0.125*t))*(sin(2*PI*220.5*t)+0.65*sin(2*PI*277.8*t)+0.5*sin(2*PI*330.2*t)+0.35*sin(2*PI*441*t))");
            break;

        case AudioUpbeatTravel:
            // Bright 120 BPM travel arpeggio pulse
            expr = QLatin1String(
                "0.17*exp(-5.0*mod(t,0.5))*(sin(2*PI*(293.66+146.83*floor(mod(t*2,4)))*t)+0.45*sin(2*PI*(440+110*floor(mod(t*4,2)))*t))"
                "|0.17*exp(-5.0*mod(t+0.25,0.5))*(sin(2*PI*(293.66+146.83*floor(mod(t*2+1,4)))*t)+0.45*sin(2*PI*587.33*t))");
            postFilter = QLatin1String("lowpass=f=3200,afade=t=in:st=0:d=0.8,afade=t=out:st=23.0:d=1.0");
            break;

        case AudioRomanticPiano:
            // F-C-Dm-Bb soft lyrical piano-like arpeggio
            expr = QLatin1String(
                "0.16*exp(-2.2*mod(t,1.0))*(sin(2*PI*(if(lt(mod(t,24),6),174.61,if(lt(mod(t,24),12),130.81,if(lt(mod(t,24),18),146.83,116.54))))*t)"
                "+0.60*sin(2*PI*(if(lt(mod(t,24),6),349.23,if(lt(mod(t,24),12),261.63,if(lt(mod(t,24),18),293.66,233.08))))*t)"
                "+0.35*sin(2*PI*(if(lt(mod(t,24),6),440.00,if(lt(mod(t,24),12),329.63,if(lt(mod(t,24),18),349.23,293.66))))*t))"
                "|0.16*exp(-2.2*mod(t+0.5,1.0))*(sin(2*PI*(if(lt(mod(t,24),6),261.63,if(lt(mod(t,24),12),196.00,if(lt(mod(t,24),18),220.00,174.61))))*t)"
                "+0.50*sin(2*PI*(if(lt(mod(t,24),6),440.00,if(lt(mod(t,24),12),329.63,if(lt(mod(t,24),18),349.23,293.66))))*t))");
            break;

        case AudioCinematicEpic:
        default:
            // Deep rich fifths & warm octave swell
            expr = QLatin1String(
                "0.16*(0.65+0.35*sin(2*PI*0.083*t))*(sin(2*PI*110*t)+0.75*sin(2*PI*164.81*t)+0.55*sin(2*PI*220*t)+0.35*sin(2*PI*329.63*t))"
                "|0.16*(0.65+0.35*sin(2*PI*0.083*t+0.5))*(sin(2*PI*110.3*t)+0.75*sin(2*PI*165.2*t)+0.55*sin(2*PI*220.6*t)+0.35*sin(2*PI*330.2*t))");
            break;
    }

    QProcess proc;
#ifdef Q_OS_MACOS
    const QString libDir = QDir(QFileInfo(ffmpegBin).absolutePath()).filePath(QLatin1String("../lib"));

    if (QFileInfo::exists(libDir))
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString canonical = QDir(libDir).canonicalPath();
        const QString prev      = env.value(QLatin1String("DYLD_LIBRARY_PATH"));
        env.insert(QLatin1String("DYLD_LIBRARY_PATH"),
                   prev.isEmpty() ? canonical : (canonical + QLatin1Char(':') + prev));
        proc.setProcessEnvironment(env);
    }
#endif

    proc.start(ffmpegBin, QStringList()
               << QLatin1String("-y")
               << QLatin1String("-f") << QLatin1String("lavfi")
               << QLatin1String("-i") << QString::fromLatin1("aevalsrc=%1:s=44100:d=%2")
                                             .arg(expr)
                                             .arg(durationSec, 0, 'f', 1)
               << QLatin1String("-af") << postFilter
               << QLatin1String("-c:a") << QLatin1String("pcm_s16le")
               << outWav);

    if (proc.waitForFinished(15000) && proc.exitCode() == 0 && QFileInfo(outWav).size() > 1024)
    {
        return outWav;
    }

    return QString();
}

} // namespace Digikam
