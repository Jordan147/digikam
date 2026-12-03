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

#include <QPainterPath>

namespace Digikam
{

int TransitionMngr::Private::transitionSlideL2R(bool aInit)
{
    if (aInit)
    {
        eff_fx = eff_outSize.width() / 25.0;
        eff_i  = 0;
    }

    QPainter bufferPainter(&eff_curFrame);
    bufferPainter.drawImage(0,     0, eff_outImage);
    bufferPainter.drawImage(eff_i, 0, eff_inImage);
    bufferPainter.end();

    eff_i = eff_i + lround(eff_fx);

    if (eff_i <= eff_outSize.width())
    {
        return 15;
    }

    eff_curFrame = eff_outImage;

    return -1;
}

int TransitionMngr::Private::transitionSlideR2L(bool aInit)
{
    if (aInit)
    {
        eff_fx = eff_outSize.width() / 25.0;
        eff_i  = 0;
    }

    QPainter bufferPainter(&eff_curFrame);
    bufferPainter.drawImage(0,     0, eff_outImage);
    bufferPainter.drawImage(eff_i, 0, eff_inImage);
    bufferPainter.end();

    eff_i = eff_i - lround(eff_fx);

    if (eff_i >= -eff_outSize.width())
    {
        return 15;
    }

    eff_curFrame = eff_outImage;

    return -1;
}

int TransitionMngr::Private::transitionSlideT2B(bool aInit)
{
    if (aInit)
    {
        eff_fy = eff_outSize.height() / 25.0;
        eff_i  = 0;
    }

    QPainter bufferPainter(&eff_curFrame);
    bufferPainter.drawImage(0, 0,     eff_outImage);
    bufferPainter.drawImage(0, eff_i, eff_inImage);
    bufferPainter.end();

    eff_i = eff_i + lround(eff_fy);

    if (eff_i <= eff_outSize.height())
    {
        return 15;
    }

    eff_curFrame = eff_outImage;

    return -1;
}

int TransitionMngr::Private::transitionSlideB2T(bool aInit)
{
    if (aInit)
    {
        eff_fy = eff_outSize.height() / 25.0;
        eff_i  = 0;
    }

    QPainter bufferPainter(&eff_curFrame);
    bufferPainter.drawImage(0, 0,     eff_outImage);
    bufferPainter.drawImage(0, eff_i, eff_inImage);
    bufferPainter.end();

    eff_i = eff_i - lround(eff_fy);

    if (eff_i >= -eff_outSize.height())
    {
        return 15;
    }

    eff_curFrame = eff_outImage;

    return -1;
}

int TransitionMngr::Private::transitionDiagonal(bool aInit, int dirX, int dirY)
{
    constexpr int kSteps = 24;

    if (aInit)
    {
        eff_i = 0;
    }

    const qreal t   = qBound<qreal>(0.0, static_cast<qreal>(eff_i) / kSteps, 1.0);
    const int w     = eff_outSize.width();
    const int h     = eff_outSize.height();
    const int outX  = qRound(dirX * (1.0 - t) * w);
    const int outY  = qRound(dirY * (1.0 - t) * h);
    const int inX   = qRound(-dirX * t * w);
    const int inY   = qRound(-dirY * t * h);

    QPainter p(&eff_curFrame);
    p.fillRect(0, 0, w, h, Qt::black);
    p.drawImage(inX,  inY,  eff_inImage);
    p.drawImage(outX, outY, eff_outImage);
    p.end();

    ++eff_i;

    if (eff_i <= kSteps)
    {
        return 15;
    }

    eff_curFrame = eff_outImage;
    return -1;
}

int TransitionMngr::Private::transitionDiagonalTLBR(bool aInit)
{
    return transitionDiagonal(aInit, -1, -1);
}

int TransitionMngr::Private::transitionDiagonalTRBL(bool aInit)
{
    return transitionDiagonal(aInit, 1, -1);
}

int TransitionMngr::Private::transitionDiagonalBLTR(bool aInit)
{
    return transitionDiagonal(aInit, -1, 1);
}

int TransitionMngr::Private::transitionDiagonalBRTL(bool aInit)
{
    return transitionDiagonal(aInit, 1, 1);
}

int TransitionMngr::Private::transitionMultiPhotoGrid(bool aInit)
{
    constexpr int kSteps = 26;

    if (aInit)
    {
        eff_i = 0;
    }

    const int w  = eff_outSize.width();
    const int h  = eff_outSize.height();
    const int hw = w / 2;
    const int hh = h / 2;
    const qreal t = qBound<qreal>(0.0, static_cast<qreal>(eff_i) / kSteps, 1.0);

    QPainter p(&eff_curFrame);
    p.drawImage(0, 0, eff_inImage);

    // Reveal 4 quadrants progressively with subtle white collage borders
    const int cells[4][4] =
    {
        { 0,  0,  hw,     hh },
        { hw, 0,  w - hw, hh },
        { 0,  hh, hw,     h - hh },
        { hw, hh, w - hw, h - hh }
    };

    for (int idx = 0; idx < 4; ++idx)
    {
        const qreal localT = qBound<qreal>(0.0, (t - idx * 0.16) / 0.52, 1.0);

        if (localT <= 0.0)
        {
            continue;
        }

        const QRect dst(cells[idx][0], cells[idx][1], cells[idx][2], cells[idx][3]);
        const int cw = qMax(2, qRound(dst.width() * localT));
        const int ch = qMax(2, qRound(dst.height() * localT));
        const QRect reveal(dst.x() + (dst.width() - cw) / 2,
                           dst.y() + (dst.height() - ch) / 2,
                           cw, ch);

        p.save();
        p.setOpacity(localT);
        p.drawImage(reveal, eff_outImage, reveal);
        p.setPen(QPen(QColor(245, 245, 245, 210), qMax(2, w / 480)));
        p.drawRect(reveal.adjusted(1, 1, -1, -1));
        p.restore();
    }

    p.end();
    ++eff_i;

    if (eff_i <= kSteps)
    {
        return 15;
    }

    eff_curFrame = eff_outImage;
    return -1;
}

int TransitionMngr::Private::transitionStampEdge(bool aInit)
{
    constexpr int kSteps = 26;

    if (aInit)
    {
        eff_i = 0;
    }

    const int w   = eff_outSize.width();
    const int h   = eff_outSize.height();
    const qreal t = qBound<qreal>(0.0, static_cast<qreal>(eff_i) / kSteps, 1.0);

    QPainter p(&eff_curFrame);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.drawImage(0, 0, eff_inImage);

    // Stamp frame grows from 55% to 100% with serrated perforated postage-stamp border
    const qreal scale = 0.55 + 0.45 * t;
    const int sw      = qMax(32, qRound(w * scale));
    const int sh      = qMax(32, qRound(h * scale));
    const int sx      = (w - sw) / 2;
    const int sy      = (h - sh) / 2;
    const QRect outer(sx, sy, sw, sh);
    const int margin  = qMax(8, qMin(sw, sh) / 36);
    const QRect inner = outer.adjusted(margin, margin, -margin, -margin);

    QPainterPath stampPath;
    stampPath.addRect(outer);
    const int toothStep = qMax(14, qMin(sw, sh) / 24);
    const qreal toothR  = toothStep * 0.34;

    QPainterPath holes;

    for (int x = outer.left() + toothStep / 2; x < outer.right(); x += toothStep)
    {
        holes.addEllipse(QPointF(x, outer.top()),    toothR, toothR);
        holes.addEllipse(QPointF(x, outer.bottom()), toothR, toothR);
    }

    for (int y = outer.top() + toothStep / 2; y < outer.bottom(); y += toothStep)
    {
        holes.addEllipse(QPointF(outer.left(),  y), toothR, toothR);
        holes.addEllipse(QPointF(outer.right(), y), toothR, toothR);
    }

    const QPainterPath serrated = stampPath.subtracted(holes);

    p.save();
    p.setOpacity(qBound<qreal>(0.25, t * 1.15, 1.0));
    p.fillPath(serrated, QColor(248, 245, 236));
    p.setClipRect(inner);
    p.drawImage(inner, eff_outImage, QRect(0, 0, w, h));
    p.restore();
    p.end();

    ++eff_i;

    if (eff_i <= kSteps)
    {
        return 15;
    }

    eff_curFrame = eff_outImage;
    return -1;
}

} // namespace Digikam
