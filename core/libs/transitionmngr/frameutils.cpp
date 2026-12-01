/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-24
 * Description : utils to generate video frames.
 *
 * Copyright (C) 2017-2019 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * This program is free software; you can redistribute it
 * and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation;
 * either version 2, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * ============================================================ */

#include "frameutils.h"

// Qt includes

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QRect>

// Local includes

#include "autoorient.h"
#include "dimg.h"
#include "drawdecoding.h"
#include "digikam_config.h"
#include "digikam_debug.h"

namespace Digikam
{

QImage FrameUtils::makeFramedImage(const QString& file, const QSize& outSize, bool autoOrient)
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
        timg = dimg.copyQImage();

        if (autoOrient && !timg.isNull())
        {
            timg = AutoOrient::autoRotateImage(timg);
        }
    }

    return makeScaledImage(timg, outSize);
}

QImage FrameUtils::makeScaledImage(QImage& timg, const QSize& outSize)
{
    QImage qimg(outSize, QImage::Format_ARGB32);
    qimg.fill(QColor(0, 0, 0, 255));

    if (!timg.isNull())
    {
        timg = timg.scaled(outSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        QPainter p(&qimg);
        p.drawImage((qimg.width()  / 2) - (timg.width()  / 2),
                    (qimg.height() / 2) - (timg.height() / 2),
                    timg);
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

    QLinearGradient bg(0, 0, 0, outSize.height());
    bg.setColorAt(0.0, QColor(22, 26, 36));
    bg.setColorAt(0.5, QColor(14, 17, 24));
    bg.setColorAt(1.0, QColor(8, 10, 14));

    QPainter p(&qimg);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.fillRect(qimg.rect(), bg);

    const int marginX    = qMax(32, outSize.width() / 10);
    const int titlePt    = qMax(22, outSize.height() / 15);
    const int subPt      = qMax(14, outSize.height() / 30);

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

    const int blockY = (outSize.height() - titleBounds.height()) / 2;
    QRect drawRect(marginX,
                   blockY,
                   outSize.width() - (2 * marginX),
                   titleBounds.height() + 8);

    // Subtle drop shadow for legibility
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(drawRect.translated(2, 3), Qt::AlignCenter | Qt::TextWordWrap, title);

    p.setPen(QColor(245, 247, 250));
    p.drawText(drawRect, Qt::AlignCenter | Qt::TextWordWrap, title);

    // Accent divider line
    const int lineWidth = qMin(outSize.width() / 4, qMax(80, titleBounds.width() / 2));
    const int lineY     = drawRect.bottom() + qMax(14, outSize.height() / 40);
    p.setPen(QPen(QColor(120, 165, 230, 180), qMax(2, outSize.height() / 360)));
    p.drawLine((outSize.width() - lineWidth) / 2, lineY,
               (outSize.width() + lineWidth) / 2, lineY);

    if (!subtitle.isEmpty())
    {
        QFont subFont;
        subFont.setPixelSize(subPt);
        p.setFont(subFont);
        p.setPen(QColor(170, 180, 198));
        QRect subRect(marginX,
                      lineY + qMax(10, outSize.height() / 45),
                      outSize.width() - (2 * marginX),
                      subPt * 3);
        p.drawText(subRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, subtitle);
    }

    return qimg;
}

} // namespace Digikam
