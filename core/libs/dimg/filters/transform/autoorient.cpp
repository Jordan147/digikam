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
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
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
 *  - Head-up / feet-down portrait & doll cues (skin/face symmetry in upper-center + hair/crown + wider body/base below)
 *  - Tree cues (canopy/foliage in upper-mid + vertical trunk edges in lower-center)
 *  - Tower / building cues (narrower upper spire/roof tapering to wider base + vertical central structure)
 *  - Grounded object stability (cars, animals: heavier visual mass & dark base/wheels/paws in bottom 30%)
 */
struct UprightFeatures
{
    double sky         = 0.0;
    double lumGrad     = 0.0;
    double foliage     = 0.0;
    double baseDark    = 0.0;
    double portrait    = 0.0;
    double textureGrad = 0.0;
    double horizon     = 0.0;
    double uprightObj  = 0.0;
    double grounded    = 0.0;
};

struct UprightWeights
{
    double sky         = 3.5;
    double lumGrad     = 1.1;
    double foliage     = 1.4;
    double baseDark    = 1.1;
    double portrait    = 2.6;
    double textureGrad = 1.4;
    double horizon     = 0.8;
    double uprightObj  = 1.0;
    double grounded    = 2.2;
    bool   loaded      = false;
};

QMutex& weightsMutex()
{
    static QMutex m;
    return m;
}

UprightWeights& learnedWeights()
{
    static UprightWeights w;
    return w;
}

QString resolveWeightsPath(const QString& customPath)
{
    if (!customPath.isEmpty())
    {
        return customPath;
    }

    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

    if (dir.isEmpty())
    {
        dir = QDir::homePath() + QLatin1String("/.local/share/digikam");
    }

    return QDir(dir).filePath(QLatin1String("autoorient_weights.json"));
}

void ensureWeightsLoaded(const QString& customPath = QString())
{
    UprightWeights& w = learnedWeights();

    if (w.loaded && customPath.isEmpty())
    {
        return;
    }

    w.loaded = true;
    const QString path = resolveWeightsPath(customPath);
    QFile f(path);

    if (!f.open(QIODevice::ReadOnly))
    {
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());

    if (!doc.isObject())
    {
        return;
    }

    const QJsonObject obj = doc.object();
    auto loadVal = [&](const char* key, double& dst)
    {
        if (obj.contains(QLatin1String(key)))
        {
            dst = qBound(0.15, obj.value(QLatin1String(key)).toDouble(dst), 5.0);
        }
    };

    loadVal("sky",         w.sky);
    loadVal("lumGrad",     w.lumGrad);
    loadVal("foliage",     w.foliage);
    loadVal("baseDark",    w.baseDark);
    loadVal("portrait",    w.portrait);
    loadVal("textureGrad", w.textureGrad);
    loadVal("horizon",     w.horizon);
    loadVal("uprightObj",  w.uprightObj);
    loadVal("grounded",    w.grounded);
}

void saveWeightsToDisk(const UprightWeights& w, const QString& customPath)
{
    const QString path = resolveWeightsPath(customPath);
    QDir dir(QFileInfo(path).absolutePath());

    if (!dir.exists())
    {
        dir.mkpath(QLatin1String("."));
    }

    QJsonObject obj;
    obj.insert(QLatin1String("sky"),         w.sky);
    obj.insert(QLatin1String("lumGrad"),     w.lumGrad);
    obj.insert(QLatin1String("foliage"),     w.foliage);
    obj.insert(QLatin1String("baseDark"),    w.baseDark);
    obj.insert(QLatin1String("portrait"),    w.portrait);
    obj.insert(QLatin1String("textureGrad"), w.textureGrad);
    obj.insert(QLatin1String("horizon"),     w.horizon);
    obj.insert(QLatin1String("uprightObj"),  w.uprightObj);
    obj.insert(QLatin1String("grounded"),    w.grounded);

    QFile f(path);

    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

double weightedScore(const UprightFeatures& f, const UprightWeights& w)
{
    return (f.sky         * w.sky)         +
           (f.lumGrad     * w.lumGrad)     +
           (f.foliage     * w.foliage)     +
           (f.baseDark    * w.baseDark)    +
           (f.portrait    * w.portrait)    +
           (f.textureGrad * w.textureGrad) +
           (f.horizon     * w.horizon)     +
           (f.uprightObj  * w.uprightObj)  +
           (f.grounded    * w.grounded);
}

UprightFeatures extractUprightFeatures(const QImage& smallImg)
{
    UprightFeatures feat;
    const int w = smallImg.width();
    const int h = smallImg.height();

    if (w < 8 || h < 8)
    {
        return feat;
    }

    const QImage rgb = smallImg.convertToFormat(QImage::Format_RGB32);

    double topSky = 0.0, botSky = 0.0;
    double upperFoliage = 0.0, lowerFoliage = 0.0;
    double topSkin = 0.0, botSkin = 0.0;
    double crownDark = 0.0;
    double topDark = 0.0, botDark = 0.0;
    double topLum = 0.0, botLum = 0.0;
    int topCount = 0, botCount = 0;
    int upperFolCount = 0, lowerFolCount = 0;

    // 1. Color & region distribution
    for (int y = 0; y < h; ++y)
    {
        const QRgb* line      = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const bool inTopBand  = (y < (h * 28) / 100);
        const bool inBotBand  = (y >= (h * 72) / 100);
        const bool inUpperFol = (y >= (h * 5) / 100 && y < (h * 60) / 100);
        const bool inLowerFol = (y >= (h * 65) / 100);
        const bool inCrown    = (y < (h * 18) / 100);
        const bool inUpper    = (y < h / 2);

            // Count skin-colored pixels per row to filter out full-width wooden tables/floors/walls
            // (a real face/head is localized and does not span >60% of the image width).
            int rowSkin = 0;

            for (int x = 0; x < w; ++x)
            {
                const QRgb px = line[x];
                const int r   = qRed(px);
                const int g   = qGreen(px);
                const int b   = qBlue(px);

                if (isSkinPixel(r, g, b))
                {
                    ++rowSkin;
                }
            }

            const bool localizedSkinRow = (rowSkin > 0 && rowSkin <= (w * 60) / 100);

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
                    if (lum < 55)                     topDark += 1.0;
                }
                else if (inBotBand)
                {
                    ++botCount;
                    botLum += lum;
                    if (isSkyPixel(r, g, b, lum))     botSky += 1.0;
                    if (lum < 55)                     botDark += 1.0;
                }

                if (inUpperFol)
                {
                    ++upperFolCount;
                    if (isFoliagePixel(r, g, b))      upperFoliage += 1.0;
                }
                else if (inLowerFol)
                {
                    ++lowerFolCount;
                    if (isFoliagePixel(r, g, b))      lowerFoliage += 1.0;
                }

                // Head/face (people & dolls) usually sits in upper-center (12%..50% height, 20%..80% width)
                if (x > w / 5 && x < (w * 4) / 5)
                {
                    if (localizedSkinRow && isSkinPixel(r, g, b))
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

    feat.sky      = (topSky * invTop) - (botSky * invBot);
    feat.lumGrad  = ((topLum * invTop) - (botLum * invBot)) / 255.0;
    feat.foliage  = (upperFolCount > 0 ? upperFoliage / upperFolCount : 0.0) -
                    (lowerFolCount > 0 ? lowerFoliage / lowerFolCount : 0.0);
    feat.baseDark = (botDark * invBot) - (topDark * invTop);

    const double totalSkin = topSkin + botSkin;

    if (totalSkin > (w * h) * 0.010)
    {
        feat.portrait = (topSkin - botSkin) / totalSkin;

        if (topSkin > botSkin && crownDark > (w * h) * 0.004)
        {
            feat.portrait += 0.12;
        }
    }

    // 2. Sobel gradient texture, vertical trunk/tower structure, and tapering silhouette (top width vs base width)
    double topEdge      = 0.0;
    double botEdge      = 0.0;
    double midHoriz     = 0.0;
    double trunkVert    = 0.0;
    double trunkHoriz   = 0.0;
    double centerVert   = 0.0;
    double centerHoriz  = 0.0;
    double weightedY    = 0.0;
    double totalEdge    = 0.0;
    int topEdgePx       = 0;
    int botEdgePx       = 0;

    int topMinX = w, topMaxX = -1;
    int botMinX = w, botMaxX = -1;

    for (int y = 1; y < h - 1; ++y)
    {
        const QRgb* prev = reinterpret_cast<const QRgb*>(rgb.constScanLine(y - 1));
        const QRgb* curr = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const QRgb* next = reinterpret_cast<const QRgb*>(rgb.constScanLine(y + 1));

        const bool inTop       = (y < (h * 28) / 100);
        const bool inBot       = (y >= (h * 72) / 100);
        const bool inTopSpan   = (y >= (h * 12) / 100 && y <= (h * 38) / 100);
        const bool inBotSpan   = (y >= (h * 62) / 100 && y <= (h * 88) / 100);
        const bool inMid       = (y >= (h * 35) / 100 && y <= (h * 85) / 100);
        const bool inTrunkBand = (y >= (h * 52) / 100 && y <= (h * 92) / 100);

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

            if (mag > 45.0)
            {
                if (inTopSpan)
                {
                    if (x < topMinX) topMinX = x;
                    if (x > topMaxX) topMaxX = x;
                }
                else if (inBotSpan)
                {
                    if (x < botMinX) botMinX = x;
                    if (x > botMaxX) botMaxX = x;
                }
            }

            if (inMid && gy > gx * 1.4)
            {
                midHoriz += gy;
            }

            if (x >= (w * 22) / 100 && x <= (w * 78) / 100)
            {
                if (gx > gy * 1.35)      centerVert  += gx;
                else if (gy > gx * 1.35) centerHoriz += gy;

                if (inTrunkBand)
                {
                    if (gx > gy * 1.35)      trunkVert  += gx;
                    else if (gy > gx * 1.35) trunkHoriz += gy;
                }
            }

            weightedY += (static_cast<double>(y) / h) * mag;
            totalEdge += mag;
        }
    }

    if (topEdgePx > 0 && botEdgePx > 0)
    {
        const double avgTop = topEdge / topEdgePx;
        const double avgBot = botEdge / botEdgePx;
        const double denom  = avgTop + avgBot + 1.0;
        feat.textureGrad    = (avgBot - avgTop) / denom;
    }

    if (totalEdge > 1.0)
    {
        feat.horizon = midHoriz / totalEdge;
    }

    if (trunkVert + trunkHoriz > 1.0)
    {
        const double trunkRatio = (trunkVert - trunkHoriz) / (trunkVert + trunkHoriz);
        feat.uprightObj        += trunkRatio * 0.55;
    }

    if (centerVert + centerHoriz > 1.0)
    {
        const double cVertRatio = centerVert / (centerVert + centerHoriz);
        feat.uprightObj        += (cVertRatio - 0.5) * 0.35;
    }

    if (topMaxX > topMinX && botMaxX > botMinX)
    {
        const double topSpan = static_cast<double>(topMaxX - topMinX);
        const double botSpan = static_cast<double>(botMaxX - botMinX);
        const double taper   = (botSpan - topSpan) / static_cast<double>(w);
        feat.uprightObj     += qBound(-0.6, taper * 1.4, 0.8);
    }

    if (totalEdge > 1.0)
    {
        const double centerY = weightedY / totalEdge;
        feat.grounded        = centerY - 0.5;
    }

    return feat;
}

} // anonymous namespace

int AutoOrient::detectUprightRotation(const QImage& image)
{
    if (image.isNull() || image.width() < 16 || image.height() < 16)
    {
        return 0;
    }

    UprightWeights w;

    {
        QMutexLocker locker(&weightsMutex());
        ensureWeightsLoaded();
        w = learnedWeights();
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

        scores[i] = weightedScore(extractUprightFeatures(cand), w);
    }

    int bestIdx = 0;

    for (int i = 1; i < 4; ++i)
    {
        if (scores[i] > scores[bestIdx])
        {
            bestIdx = i;
        }
    }

    // Require a solid confidence margin before rotating away from 0 deg
    // so already-upright photos (trees, towers, dolls) are not falsely rotated.
    constexpr double kConfidenceMargin = 0.50;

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

void AutoOrient::learnFromManualCorrection(const QImage& exifRotatedImage,
                                           int targetClockwiseAngle,
                                           const QString& weightsPath)
{
    if (exifRotatedImage.isNull() || exifRotatedImage.width() < 16 || exifRotatedImage.height() < 16)
    {
        return;
    }

    const int normAngle = ((targetClockwiseAngle % 360) + 360) % 360;
    int targetIdx       = 0;

    if      (normAngle == 90)  targetIdx = 1;
    else if (normAngle == 180) targetIdx = 2;
    else if (normAngle == 270) targetIdx = 3;

    const QImage base   = exifRotatedImage.scaled(192, 192, Qt::KeepAspectRatio, Qt::FastTransformation);
    const int angles[4] = { 0, 90, 180, 270 };
    UprightFeatures feats[4];

    for (int i = 0; i < 4; ++i)
    {
        QImage cand = base;

        if (angles[i] != 0)
        {
            QTransform tr;
            tr.rotate(angles[i]);
            cand = base.transformed(tr, Qt::FastTransformation);
        }

        feats[i] = extractUprightFeatures(cand);
    }

    QMutexLocker locker(&weightsMutex());
    ensureWeightsLoaded(weightsPath);
    UprightWeights& w = learnedWeights();

    bool changed = false;

    for (int iter = 0; iter < 5; ++iter)
    {
        int predIdx      = 0;
        double bestScore = weightedScore(feats[0], w);

        for (int i = 1; i < 4; ++i)
        {
            const double sc = weightedScore(feats[i], w);

            if (sc > bestScore)
            {
                bestScore = sc;
                predIdx   = i;
            }
        }

        const double targetScore = weightedScore(feats[targetIdx], w);
        const bool alreadyAligned = (targetIdx == 0)
                                        ? ((bestScore - targetScore) <= 0.50)
                                        : ((predIdx == targetIdx) && ((targetScore - weightedScore(feats[0], w)) > 0.50));

        if (alreadyAligned)
        {
            break;
        }

        const int loserIdx = (predIdx == targetIdx) ? 0 : predIdx;
        const double lr    = 0.15;
        auto updateWeight  = [&](double& wt, double fTarget, double fPred)
        {
            wt = qBound(0.15, wt + lr * (fTarget - fPred), 5.0);
        };

        updateWeight(w.sky,         feats[targetIdx].sky,         feats[loserIdx].sky);
        updateWeight(w.lumGrad,     feats[targetIdx].lumGrad,     feats[loserIdx].lumGrad);
        updateWeight(w.foliage,     feats[targetIdx].foliage,     feats[loserIdx].foliage);
        updateWeight(w.baseDark,    feats[targetIdx].baseDark,    feats[loserIdx].baseDark);
        updateWeight(w.portrait,    feats[targetIdx].portrait,    feats[loserIdx].portrait);
        updateWeight(w.textureGrad, feats[targetIdx].textureGrad, feats[loserIdx].textureGrad);
        updateWeight(w.horizon,     feats[targetIdx].horizon,     feats[loserIdx].horizon);
        updateWeight(w.uprightObj,  feats[targetIdx].uprightObj,  feats[loserIdx].uprightObj);
        updateWeight(w.grounded,    feats[targetIdx].grounded,    feats[loserIdx].grounded);
        changed = true;
    }

    if (changed)
    {
        saveWeightsToDisk(w, weightsPath);
    }
}

void AutoOrient::resetLearnedWeights(const QString& weightsPath)
{
    QMutexLocker locker(&weightsMutex());
    learnedWeights()        = UprightWeights();
    learnedWeights().loaded = true;
    QFile::remove(resolveWeightsPath(weightsPath));
}

} // namespace Digikam
