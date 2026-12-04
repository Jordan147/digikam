/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-24
 * Description : utils to generate video frames.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "frameutils.h"

// Qt includes

#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QRect>
#include <QTransform>

// Local includes

#include "autoorient.h"
#include "dimg.h"
#include "drawdecoding.h"
#include "digikam_config.h"
#include "digikam_debug.h"

namespace Digikam
{

QImage FrameUtils::enhancePhotoForVideo(const QImage& src)
{
    if (src.isNull() || src.width() < 16 || src.height() < 16)
    {
        return src;
    }

    QImage base = src.convertToFormat(QImage::Format_ARGB32);
    const int w = base.width();
    const int h = base.height();

    // 1. Sample luminance histogram to compute gentle adaptive lighting & contrast stretch
    int hist[256] = {};
    int samples   = 0;
    const int stepY = qMax(1, h / 120);
    const int stepX = qMax(1, w / 160);

    for (int y = 0; y < h; y += stepY)
    {
        const QRgb* const line = reinterpret_cast<const QRgb*>(base.constScanLine(y));

        for (int x = 0; x < w; x += stepX)
        {
            const int luma = qBound(0, (77 * qRed(line[x]) + 150 * qGreen(line[x]) + 29 * qBlue(line[x])) >> 8, 255);
            ++hist[luma];
            ++samples;
        }
    }

    int lo = 0;
    int hi = 255;

    if (samples > 0)
    {
        const int loCut = qMax(1, samples / 50);       // 2nd percentile
        const int hiCut = qMax(1, samples - loCut);    // 98th percentile
        int acc = 0;

        for (int i = 0; i < 256; ++i)
        {
            acc += hist[i];

            if (acc >= loCut)
            {
                lo = i;
                break;
            }
        }

        acc = 0;

        for (int i = 0; i < 256; ++i)
        {
            acc += hist[i];

            if (acc >= hiCut)
            {
                hi = i;
                break;
            }
        }
    }

    // Clamp stretch so dark scenes aren't over-brightened and bright scenes aren't blown out
    lo = qMin(lo, 48);
    hi = qMax(hi, 205);
    const double span  = qMax(60.0, static_cast<double>(hi - lo));
    const double blend = 0.34; // Gentle 34% adaptive lighting/contrast correction

    uchar lut[256];

    for (int i = 0; i < 256; ++i)
    {
        const double norm   = qBound(0.0, (i - lo) / span, 1.0);
        // Subtle S-curve for crisp tonal separation while keeping midtones soft
        const double scurve = norm * norm * (3.0 - 2.0 * norm);
        const double target = ((0.65 * norm) + (0.35 * scurve)) * 255.0;
        const int val       = qRound(((1.0 - blend) * i) + (blend * target));
        lut[i]              = static_cast<uchar>(qBound(0, val, 255));
    }

    // 2. Soft 3x3 blurred proxy for natural thresholded unsharp-mask clarity (de-blur)
    const QImage blurred = base.scaled(qMax(4, w / 2), qMax(4, h / 2), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    QImage out(w, h, QImage::Format_ARGB32);
    const double sharpAmt = 0.38;
    const int threshold   = 6;

    for (int y = 0; y < h; ++y)
    {
        const QRgb* const srcLine  = reinterpret_cast<const QRgb*>(base.constScanLine(y));
        const QRgb* const blurLine = reinterpret_cast<const QRgb*>(blurred.constScanLine(y));
        QRgb* const dstLine        = reinterpret_cast<QRgb*>(out.scanLine(y));

        for (int x = 0; x < w; ++x)
        {
            const QRgb s = srcLine[x];
            const QRgb b = blurLine[x];

            const int rS = lut[qRed(s)];
            const int gS = lut[qGreen(s)];
            const int bS = lut[qBlue(s)];

            const int dR = qRed(s)   - qRed(b);
            const int dG = qGreen(s) - qGreen(b);
            const int dB = qBlue(s)  - qBlue(b);

            const int rF = (qAbs(dR) > threshold) ? qBound(0, qRound(rS + sharpAmt * dR), 255) : rS;
            const int gF = (qAbs(dG) > threshold) ? qBound(0, qRound(gS + sharpAmt * dG), 255) : gS;
            const int bF = (qAbs(dB) > threshold) ? qBound(0, qRound(bS + sharpAmt * dB), 255) : bS;

            dstLine[x] = qRgba(rF, gF, bF, qAlpha(s));
        }
    }

    return out;
}

QImage FrameUtils::makeFramedImage(const QString& file, const QSize& outSize, bool autoOrient, int manualAngle, bool enhance)
{
    QImage timg;

    if (!file.isEmpty())
    {
        qCDebug(DIGIKAM_GENERAL_LOG) << "Load frame from" << file;

        // The Raw decoding settings for DImg loader.

        DRawDecoderSettings settings;
        settings.halfSizeColorImage    = false;
        settings.sixteenBitsImage      = false;
        settings.RGBInterpolate4Colors = false;
        settings.RAWQuality            = DRawDecoderSettings::BILINEAR;

        DImg dimg(file, nullptr, DRawDecoding(settings));
        dimg.exifRotate(file);
        timg = dimg.copyQImage();

        if (!timg.isNull())
        {
            if (manualAngle >= 0)
            {
                const int norm = ((manualAngle % 360) + 360) % 360;

                if (norm != 0)
                {
                    QTransform tr;
                    tr.rotate(norm);
                    timg = timg.transformed(tr, Qt::SmoothTransformation);
                }
            }
            else if (autoOrient)
            {
                timg = AutoOrient::autoRotateImage(timg);
            }

            if (enhance)
            {
                timg = enhancePhotoForVideo(timg);
            }
        }
    }

    return makeScaledImage(timg, outSize);
}

QImage FrameUtils::makeScaledImage(QImage& timg, const QSize& outSize)
{
    QImage qimg(outSize, QImage::Format_ARGB32);
    qimg.fill(QColor(0, 0, 0, 255));

    if (!timg.isNull() && !outSize.isEmpty())
    {
        timg = timg.scaled(outSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        const int dx = (qimg.width()  - timg.width())  / 2;
        const int dy = (qimg.height() - timg.height()) / 2;
        const QRect destRect(dx, dy, timg.width(), timg.height());

        QPainter p(&qimg);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        // Fill side/top-bottom blank space (especially portrait photos) with a softly blurred,
        // dimmed ambient color-matched backdrop so it complements the photo without hurting contrast.
        if (timg.width() < outSize.width() || timg.height() < outSize.height())
        {
            QImage blurProxy = timg.scaled(QSize(64, 64), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                                   .scaled(QSize(28, 28), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                                   .scaled(outSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            const int bx = (blurProxy.width()  - outSize.width())  / 2;
            const int by = (blurProxy.height() - outSize.height()) / 2;
            p.drawImage(0, 0, blurProxy, bx, by, outSize.width(), outSize.height());

            // Balanced dark neutral veil + gentle vignette to keep foreground photo contrast crisp
            p.fillRect(qimg.rect(), QColor(10, 12, 18, 150));
            QRadialGradient vig(outSize.width() * 0.5, outSize.height() * 0.5,
                                qMax(outSize.width(), outSize.height()) * 0.65);
            vig.setColorAt(0.0, QColor(0, 0, 0, 0));
            vig.setColorAt(1.0, QColor(4, 6, 10, 115));
            p.fillRect(qimg.rect(), vig);

            // Soft layered drop shadow behind the foreground photo
            const qreal radius = qMax<qreal>(4.0, qMin(outSize.width(), outSize.height()) / 100.0);

            for (int s = 4; s >= 1; --s)
            {
                const int spread = s * qMax(2, outSize.height() / 260);
                QPainterPath sp;
                sp.addRoundedRect(QRectF(destRect).adjusted(-spread, -spread + 2, spread, spread + 4),
                                  radius + spread * 0.5, radius + spread * 0.5);
                p.fillPath(sp, QColor(0, 0, 0, 26));
            }
        }

        // Beautified photo edge: subtle rounded clip + delicate hairline border
        const qreal radius = qMax<qreal>(4.0, qMin(outSize.width(), outSize.height()) / 100.0);
        QPainterPath clipPath;
        clipPath.addRoundedRect(QRectF(destRect), radius, radius);

        p.save();
        p.setClipPath(clipPath);
        p.drawImage(dx, dy, timg);
        p.restore();

        p.setPen(QPen(QColor(255, 255, 255, 48), qMax<qreal>(1.0, outSize.height() / 720.0)));
        p.drawPath(clipPath);
        p.end();
    }

    return qimg;
}

QImage FrameUtils::makeTitleImage(const QString& title,
                                  const QString& subtitle,
                                  const QSize& outSize)
{
    QImage qimg(outSize, QImage::Format_ARGB32);

    if (outSize.isEmpty())
    {
        return qimg;
    }

    QLinearGradient bg(0, 0, outSize.width(), outSize.height());
    bg.setColorAt(0.0, QColor(24, 32, 48));
    bg.setColorAt(0.5, QColor(14, 19, 29));
    bg.setColorAt(1.0, QColor(8, 11, 18));

    QPainter p(&qimg);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.fillRect(qimg.rect(), bg);

    // Soft ambient warm & cool corner glows for depth without overpowering text
    QRadialGradient warmGlow(outSize.width() * 0.22, outSize.height() * 0.25, outSize.width() * 0.55);
    warmGlow.setColorAt(0.0, QColor(195, 155, 95, 34));
    warmGlow.setColorAt(1.0, QColor(195, 155, 95, 0));
    p.fillRect(qimg.rect(), warmGlow);

    QRadialGradient coolGlow(outSize.width() * 0.80, outSize.height() * 0.78, outSize.width() * 0.55);
    coolGlow.setColorAt(0.0, QColor(90, 140, 215, 36));
    coolGlow.setColorAt(1.0, QColor(90, 140, 215, 0));
    p.fillRect(qimg.rect(), coolGlow);

    // Subtle gallery double-border & corner accents
    const int pad1 = qMax(18, outSize.height() / 24);
    const int pad2 = pad1 + qMax(6, outSize.height() / 90);
    const QRect outerRect(pad1, pad1, outSize.width() - 2 * pad1, outSize.height() - 2 * pad1);
    const QRect innerRect(pad2, pad2, outSize.width() - 2 * pad2, outSize.height() - 2 * pad2);

    p.setPen(QPen(QColor(200, 214, 238, 45), qMax(1, outSize.height() / 540)));
    p.drawRoundedRect(outerRect, 8, 8);
    p.setPen(QPen(QColor(210, 185, 135, 38), qMax(1, outSize.height() / 720)));
    p.drawRoundedRect(innerRect, 5, 5);

    const int cornerLen = qMax(16, outSize.height() / 22);
    p.setPen(QPen(QColor(218, 192, 142, 135), qMax(2, outSize.height() / 360)));
    p.drawLine(outerRect.left(), outerRect.top(), outerRect.left() + cornerLen, outerRect.top());
    p.drawLine(outerRect.left(), outerRect.top(), outerRect.left(), outerRect.top() + cornerLen);
    p.drawLine(outerRect.right(), outerRect.top(), outerRect.right() - cornerLen, outerRect.top());
    p.drawLine(outerRect.right(), outerRect.top(), outerRect.right(), outerRect.top() + cornerLen);
    p.drawLine(outerRect.left(), outerRect.bottom(), outerRect.left() + cornerLen, outerRect.bottom());
    p.drawLine(outerRect.left(), outerRect.bottom(), outerRect.left(), outerRect.bottom() - cornerLen);
    p.drawLine(outerRect.right(), outerRect.bottom(), outerRect.right() - cornerLen, outerRect.bottom());
    p.drawLine(outerRect.right(), outerRect.bottom(), outerRect.right(), outerRect.bottom() - cornerLen);

    const int marginX = qMax(48, outSize.width() / 8);
    const int titlePt = qMax(24, outSize.height() / 14);
    const int subPt   = qMax(14, outSize.height() / 30);

    QFont titleFont;
    titleFont.setPixelSize(titlePt);
    titleFont.setWeight(QFont::DemiBold);

    QRect textArea(marginX,
                   outSize.height() / 6,
                   outSize.width() - (2 * marginX),
                   (outSize.height() * 2) / 3);

    p.setFont(titleFont);
    QRect titleBounds = p.boundingRect(textArea,
                                       Qt::AlignCenter | Qt::TextWordWrap,
                                       title);

    const int subBlockH = subtitle.isEmpty() ? 0 : (subPt * 2 + qMax(18, outSize.height() / 32));
    const int blockY    = (outSize.height() - titleBounds.height() - subBlockH) / 2;
    QRect drawRect(marginX,
                   blockY,
                   outSize.width() - (2 * marginX),
                   titleBounds.height() + 8);

    p.setPen(QColor(0, 0, 0, 175));
    p.drawText(drawRect.translated(2, 3), Qt::AlignCenter | Qt::TextWordWrap, title);

    p.setPen(QColor(246, 248, 252));
    p.drawText(drawRect, Qt::AlignCenter | Qt::TextWordWrap, title);

    // Decorative divider with centered diamond ornament
    const int lineWidth = qMin(outSize.width() / 3, qMax(100, titleBounds.width() / 2 + 40));
    const int lineY     = drawRect.bottom() + qMax(14, outSize.height() / 40);
    const int cx        = outSize.width() / 2;
    const int gap       = qMax(8, outSize.height() / 90);
    p.setPen(QPen(QColor(215, 190, 140, 165), qMax(2, outSize.height() / 420)));
    p.drawLine(cx - lineWidth / 2, lineY, cx - gap, lineY);
    p.drawLine(cx + gap, lineY, cx + lineWidth / 2, lineY);

    QPolygonF diamond;
    const qreal dSz = qMax<qreal>(3.5, outSize.height() / 180.0);
    diamond << QPointF(cx, lineY - dSz)
            << QPointF(cx + dSz, lineY)
            << QPointF(cx, lineY + dSz)
            << QPointF(cx - dSz, lineY);
    p.setBrush(QColor(215, 190, 140, 195));
    p.setPen(Qt::NoPen);
    p.drawPolygon(diamond);

    if (!subtitle.isEmpty())
    {
        QFont subFont;
        subFont.setPixelSize(subPt);
        subFont.setLetterSpacing(QFont::PercentageSpacing, 108);
        p.setFont(subFont);
        p.setPen(QColor(186, 198, 218));
        QRect subRect(marginX,
                      lineY + qMax(12, outSize.height() / 42),
                      outSize.width() - (2 * marginX),
                      subPt * 3);
        p.drawText(subRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, subtitle);
    }

    p.end();
    return qimg;
}

} // namespace Digikam
