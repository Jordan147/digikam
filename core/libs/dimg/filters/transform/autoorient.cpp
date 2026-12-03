/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2026-12-01
 * Description : Automatic upright orientation detector for photos
 *               (people/heads, sky/ground, buildings, cars, trees, animals).
 *
 * Copyright (C) 2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * This program is free software; you can redistribute it
 * and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation;
 * either version 2, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * ============================================================ */

#include "autoorient.h"

// C++ includes

#include <cmath>

// Qt includes

#include <QColor>
#include <QTransform>

namespace Digikam
{

namespace
{

inline bool isSkinPixel(int r, int g, int b)
{
    // YCbCr-inspired fast skin-tone check
    const double cb = 128.0 - 0.168736 * r - 0.331264 * g + 0.5 * b;
    const double cr = 128.0 + 0.5 * r - 0.418688 * g - 0.081312 * b;
    return (r > 60 && g > 40 && b > 20 &&
            cb >= 77.0 && cb <= 127.0 &&
            cr >= 133.0 && cr <= 173.0);
}

inline bool isSkyPixel(int r, int g, int b, int lum)
{
    // Blue/cyan sky or bright overcast sky
    const bool blueSky     = (b >= g && b > r + 8 && lum > 95);
    const bool brightCloud = (lum > 185 && std::abs(r - g) < 18 && b >= r - 8);
    return blueSky || brightCloud;
}

inline bool isFoliagePixel(int r, int g, int b)
{
    // Green tree canopy or warm autumn foliage
    const bool greenLeaf  = (g > r + 6 && g > b + 8 && g > 45);
    const bool autumnLeaf = (r > g + 10 && g > b + 15 && r > 90);
    return greenLeaf || autumnLeaf;
}

/**
 * Evaluate how likely `img` (already rotated to a candidate orientation)
 * is upright, combining:
 *  - Sky/ceiling-up (bright, smooth, blue/overcast) vs ground/floor-down (higher texture, darker)
 *  - Head-up / feet-down portrait cues (skin in upper-center + darker hair/crown above + wider lower body)
 *  - Grounded object stability (cars, buildings, trees, animals: heavier visual mass & dark base/undercarriage in bottom 30%, open background in top 25%)
 *  - Structural edge distribution (avoiding false 90-deg preference on vertical buildings/trees)
 */
double scoreUprightCandidate(const QImage& smallImg)
{
    const int w = smallImg.width();
    const int h = smallImg.height();

    if (w < 8 || h < 8)
    {
        return 0.0;
    }

    const QImage rgb = smallImg.convertToFormat(QImage::Format_RGB32);

    double topSky = 0.0, botSky = 0.0;
    double topFoliage = 0.0, botFoliage = 0.0;
    double topSkin = 0.0, botSkin = 0.0;
    double crownDark = 0.0;
    double topDark = 0.0, botDark = 0.0;
    double topLum = 0.0, botLum = 0.0;
    int topCount = 0, botCount = 0;

    // 1. Color & region distribution (top 28% vs bottom 28%, plus upper-center head band)
    for (int y = 0; y < h; ++y)
    {
        const QRgb* line      = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const bool inTopBand  = (y < (h * 28) / 100);
        const bool inBotBand  = (y >= (h * 72) / 100);
        const bool inCrown    = (y < (h * 18) / 100);
        const bool inUpper    = (y < h / 2);

        for (int x = 0; x < w; ++x)
        {
            const QRgb px = line[x];
            const int r   = qRed(px);
            const int g   = qGreen(px);
            const int b   = qBlue(px);
            const int lum = (r * 299 + g * 587 + b * 114) / 1000;

            if (inTopBand)
            {
                ++topCount;
                topLum += lum;
                if (isSkyPixel(r, g, b, lum))     topSky += 1.0;
                if (isFoliagePixel(r, g, b))      topFoliage += 1.0;
                if (lum < 55)                     topDark += 1.0;
            }
            else if (inBotBand)
            {
                ++botCount;
                botLum += lum;
                if (isSkyPixel(r, g, b, lum))     botSky += 1.0;
                if (isFoliagePixel(r, g, b))      botFoliage += 1.0;
                if (lum < 55)                     botDark += 1.0;
            }

            // Head/face usually sits in upper-center (12%..50% height, 20%..80% width)
            if (x > w / 5 && x < (w * 4) / 5)
            {
                if (isSkinPixel(r, g, b))
                {
                    if (inUpper)
                        topSkin += 1.0;
                    else
                        botSkin += 1.0;
                }

                if (inCrown && lum < 75)
                {
                    crownDark += 1.0;
                }
            }
        }
    }

    const double invTop = (topCount > 0) ? (1.0 / topCount) : 0.0;
    const double invBot = (botCount > 0) ? (1.0 / botCount) : 0.0;

    const double skyScore      = ((topSky * invTop) - (botSky * invBot)) * 3.5;
    const double lumGradScore  = (((topLum * invTop) - (botLum * invBot)) / 255.0) * 1.4;
    const double foliageScore  = ((topFoliage * invTop) - (botFoliage * invBot)) * 1.2;
    const double baseDarkScore = ((botDark * invBot) - (topDark * invTop)) * 1.5; // wheels/tires/shadows/ground

    const double totalSkin = topSkin + botSkin;
    double portraitScore   = 0.0;

    if (totalSkin > (w * h) * 0.012)
    {
        portraitScore = ((topSkin - botSkin) / totalSkin) * 2.6;

        if (topSkin > botSkin && crownDark > (w * h) * 0.005)
        {
            portraitScore += 0.35;
        }
    }

    // 2. Sobel gradient texture: sky/ceiling (top 25%) is smoother than ground/road/grass (bottom 25%),
    //    and grounded objects (buildings, cars, animals) have visual weight in the lower half.
    double topEdge    = 0.0;
    double botEdge    = 0.0;
    double midHoriz   = 0.0;
    double weightedY  = 0.0;
    double totalEdge  = 0.0;
    int topEdgePx     = 0;
    int botEdgePx     = 0;

    for (int y = 1; y < h - 1; ++y)
    {
        const QRgb* prev = reinterpret_cast<const QRgb*>(rgb.constScanLine(y - 1));
        const QRgb* curr = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const QRgb* next = reinterpret_cast<const QRgb*>(rgb.constScanLine(y + 1));

        const bool inTop = (y < (h * 28) / 100);
        const bool inBot = (y >= (h * 72) / 100);
        const bool inMid = (y >= (h * 35) / 100 && y <= (h * 85) / 100);

        for (int x = 1; x < w - 1; ++x)
        {
            const int tl = qGray(prev[x - 1]);
            const int tc = qGray(prev[x]);
            const int tr = qGray(prev[x + 1]);
            const int ml = qGray(curr[x - 1]);
            const int mr = qGray(curr[x + 1]);
            const int bl = qGray(next[x - 1]);
            const int bc = qGray(next[x]);
            const int br = qGray(next[x + 1]);

            const double gx  = std::abs((-tl + tr) + 2 * (-ml + mr) + (-bl + br));
            const double gy  = std::abs((-tl - 2 * tc - tr) + (bl + 2 * bc + br));
            const double mag = gx + gy;

            if (inTop)
            {
                topEdge += mag;
                ++topEdgePx;
            }
            else if (inBot)
            {
                botEdge += mag;
                ++botEdgePx;
            }

            if (inMid && gy > gx * 1.4)
            {
                midHoriz += gy;
            }

            weightedY += (static_cast<double>(y) / h) * mag;
            totalEdge += mag;
        }
    }

    double textureGradScore = 0.0;

    if (topEdgePx > 0 && botEdgePx > 0)
    {
        const double avgTop = topEdge / topEdgePx;
        const double avgBot = botEdge / botEdgePx;
        const double denom  = avgTop + avgBot + 1.0;
        // Ground/road/grass/floors/paws/wheels have more high-frequency texture than sky/ceiling
        textureGradScore = ((avgBot - avgTop) / denom) * 1.6;
    }

    double horizonScore = 0.0;

    if (totalEdge > 1.0)
    {
        // Horizontal ground/horizon/roof/road continuity in mid-to-lower region
        horizonScore = (midHoriz / totalEdge) * 0.9;
    }

    double groundedScore = 0.0;

    if (totalEdge > 1.0)
    {
        const double centerY = weightedY / totalEdge;
        // Real-world scenes (houses, cars, trees, animals, people) have slightly more visual weight
        // in the lower half (0.50..0.68)
        groundedScore = (centerY - 0.5) * 2.4;
    }

    return skyScore + lumGradScore + foliageScore + baseDarkScore +
           portraitScore + textureGradScore + horizonScore + groundedScore;
}

} // anonymous namespace

int AutoOrient::detectUprightRotation(const QImage& image)
{
    if (image.isNull() || image.width() < 16 || image.height() < 16)
    {
        return 0;
    }

    // Downscale once for fast evaluation
    const QImage base = image.scaled(192, 192, Qt::KeepAspectRatio, Qt::FastTransformation);

    const int angles[4] = { 0, 90, 180, 270 };
    double scores[4]    = { 0.0, 0.0, 0.0, 0.0 };

    for (int i = 0; i < 4; ++i)
    {
        QImage cand = base;

        if (angles[i] != 0)
        {
            QTransform tr;
            tr.rotate(angles[i]);
            cand = base.transformed(tr, Qt::FastTransformation);
        }

        scores[i] = scoreUprightCandidate(cand);
    }

    int bestIdx = 0;

    for (int i = 1; i < 4; ++i)
    {
        if (scores[i] > scores[bestIdx])
        {
            bestIdx = i;
        }
    }

    // Require a clear confidence margin before rotating away from 0 deg
    constexpr double kConfidenceMargin = 0.25;

    if (bestIdx != 0 && (scores[bestIdx] - scores[0]) > kConfidenceMargin)
    {
        return angles[bestIdx];
    }

    return 0;
}

int AutoOrient::detectUprightRotation(const DImg& image)
{
    if (image.isNull())
    {
        return 0;
    }

    return detectUprightRotation(image.copyQImage());
}

QImage AutoOrient::autoRotateImage(const QImage& image)
{
    const int angle = detectUprightRotation(image);

    if (angle == 0)
    {
        return image;
    }

    QTransform tr;
    tr.rotate(angle);
    return image.transformed(tr, Qt::SmoothTransformation);
}

void AutoOrient::autoRotateDImg(DImg& image)
{
    const int angle = detectUprightRotation(image);

    if (angle == 90)
    {
        image.rotate(DImg::ROT90);
    }
    else if (angle == 180)
    {
        image.rotate(DImg::ROT180);
    }
    else if (angle == 270)
    {
        image.rotate(DImg::ROT270);
    }
}

} // namespace Digikam
