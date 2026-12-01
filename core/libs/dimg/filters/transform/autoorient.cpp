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
 *  - Sky-up / ground-down distribution
 *  - Horizontal horizon & vertical structural edges (buildings, trees, cars)
 *  - Head-up / feet-down portrait skin & upper-focus cues
 *  - Grounded center of visual mass & undercarriage/shadow stability (cars, animals)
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
    double topDark = 0.0, botDark = 0.0;
    double topLum = 0.0, botLum = 0.0;
    int topCount = 0, botCount = 0;

    // 1. Color & region distribution (top 30% vs bottom 30%, plus upper vs lower half)
    for (int y = 0; y < h; ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const bool inTopBand = (y < (h * 3) / 10);
        const bool inBotBand = (y >= (h * 7) / 10);
        const bool inUpper   = (y < h / 2);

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

            // Head/face usually sits in upper-center (15%..55% height, 20%..80% width)
            if (isSkinPixel(r, g, b) && x > w / 5 && x < (w * 4) / 5)
            {
                if (inUpper)
                    topSkin += 1.0;
                else
                    botSkin += 1.0;
            }
        }
    }

    const double invTop = (topCount > 0) ? (1.0 / topCount) : 0.0;
    const double invBot = (botCount > 0) ? (1.0 / botCount) : 0.0;

    const double skyScore     = ((topSky * invTop) - (botSky * invBot)) * 3.2;
    const double lumGradScore = (((topLum * invTop) - (botLum * invBot)) / 255.0) * 1.1;
    const double foliageScore = ((topFoliage * invTop) - (botFoliage * invBot)) * 1.3;
    const double baseDarkScore = ((botDark * invBot) - (topDark * invTop)) * 1.4; // wheels/shadows/ground

    const double totalSkin = topSkin + botSkin;
    double portraitScore   = 0.0;

    if (totalSkin > (w * h) * 0.015)
    {
        portraitScore = ((topSkin - botSkin) / totalSkin) * 2.2;
    }

    // 2. Sobel gradient orientation & vertical mass distribution
    //    (Buildings: vertical walls & horizontal floors; Cars/Horizons: horizontal edges)
    double horizEnergy = 0.0;
    double vertEnergy  = 0.0;
    double upperEdge   = 0.0;
    double lowerEdge   = 0.0;
    double weightedY   = 0.0;
    double totalEdge   = 0.0;

    for (int y = 1; y < h - 1; ++y)
    {
        const QRgb* prev = reinterpret_cast<const QRgb*>(rgb.constScanLine(y - 1));
        const QRgb* curr = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const QRgb* next = reinterpret_cast<const QRgb*>(rgb.constScanLine(y + 1));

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

            const double gx = std::abs((-tl + tr) + 2 * (-ml + mr) + (-bl + br));
            const double gy = std::abs((-tl - 2 * tc - tr) + (bl + 2 * bc + br));
            const double mag = gx + gy;

            if (gy > gx * 1.35)
                horizEnergy += gy;
            else if (gx > gy * 1.35)
                vertEnergy += gx;

            if (y < h / 2)
                upperEdge += mag;
            else
                lowerEdge += mag;

            weightedY += (static_cast<double>(y) / h) * mag;
            totalEdge += mag;
        }
    }

    double structureScore = 0.0;

    if (horizEnergy + vertEnergy > 1.0)
    {
        // Upright horizons, roads, and roofs tend to have strong horizontal continuity
        // while buildings/trees have balanced vertical+horizontal vs pure sideways tilt
        const double hRatio = horizEnergy / (horizEnergy + vertEnergy);
        structureScore += (hRatio - 0.5) * 1.2;
    }

    double groundedScore = 0.0;

    if (totalEdge > 1.0)
    {
        const double centerY = weightedY / totalEdge;
        // Real-world scenes (houses, cars, trees, animals) have slightly more visual weight
        // in the lower half (0.50..0.65)
        groundedScore = (centerY - 0.5) * 2.0;
    }

    return skyScore + lumGradScore + foliageScore + baseDarkScore +
           portraitScore + structureScore + groundedScore;
}

} // anonymous namespace

int AutoOrient::detectUprightRotation(const QImage& image)
{
    if (image.isNull() || image.width() < 16 || image.height() < 16)
    {
        return 0;
    }

    // Downscale once for fast evaluation
    const QImage base = image.scaled(160, 160, Qt::KeepAspectRatio, Qt::FastTransformation);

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
    constexpr double kConfidenceMargin = 0.45;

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
