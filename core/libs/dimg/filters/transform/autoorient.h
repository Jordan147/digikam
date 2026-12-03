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

#ifndef DIGIKAM_AUTO_ORIENT_H
#define DIGIKAM_AUTO_ORIENT_H

// Qt includes

#include <QImage>

// Local includes

#include "dimg.h"
#include "digikam_export.h"

namespace Digikam
{

class DIGIKAM_EXPORT AutoOrient
{
public:

    /**
     * Detect the clockwise rotation angle in degrees (0, 90, 180, or 270)
     * needed to make the image upright.
     * Evaluates head-up/feet-down, sky-up/ground-down, buildings, vehicles,
     * trees, and animal posture/grounding cues.
     */
    static int    detectUprightRotation(const QImage& image);
    static int    detectUprightRotation(const DImg& image);

    /**
     * Return an upright-rotated copy of the image if a non-zero rotation
     * is detected with sufficient confidence; otherwise returns the original.
     */
    static QImage autoRotateImage(const QImage& image);
    static void   autoRotateDImg(DImg& image);

    /**
     * Learn from a user's manual upright correction (`targetClockwiseAngle` in {0, 90, 180, 270}
     * applied to `exifRotatedImage`) and persist updated scoring weights into experience.
     */
    static void   learnFromManualCorrection(const QImage& exifRotatedImage,
                                            int targetClockwiseAngle,
                                            const QString& weightsPath = QString());
    static void   resetLearnedWeights(const QString& weightsPath = QString());
};

} // namespace Digikam

#endif // DIGIKAM_AUTO_ORIENT_H
