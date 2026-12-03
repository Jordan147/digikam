/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-24
 * Description : video frame effects manager.
 *
 * SPDX-FileCopyrightText: 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#pragma once

// Qt includes

#include <QMap>
#include <QString>
#include <QImage>

// Local includes

#include "digikam_export.h"

namespace Digikam
{

class DIGIKAM_EXPORT EffectMngr
{
public:

    /**
     * See KEn Burns effect description: https://en.wikipedia.org/wiki/Ken_Burns_effect
     */
    enum EffectType
    {
        None = 0,        ///< Static camera
        KenBurnsZoomIn,
        KenBurnsZoomOut,
        KenBurnsPanLR,
        KenBurnsPanRL,
        KenBurnsPanTB,
        KenBurnsPanBT,
        KenBurnsZoomInDiagTL,
        KenBurnsZoomInDiagBR,
        KenBurnsSwingLR,
        KenBurnsPulse,
        VignetteWarm,
        SepiaTone,
        BlackAndWhite,
        Random,
        External = 1000
    };

    struct SystemEffectInfo
    {
        QString id;
        QString name;
        QString vfFilter;
        QString source;
    };

public:

    explicit EffectMngr();
    ~EffectMngr();

    void setOutputSize(const QSize& size);
    void setEffect(EffectType eff);
    void setExternalEffect(const QString& externalId, const QString& ffmpegPath = QString());
    void setImage(const QImage& img);
    void setFrames(int ifrms);

    QImage currentFrame(int& tmout);

    static QMap<EffectType, QString>   effectNames();
    static QList<SystemEffectInfo>     discoverSystemEffects(const QString& ffmpegPath = QString());
    static QString                     ffmpegFilterForExternalEffect(const QString& externalId,
                                                                     const QString& ffmpegPath = QString());

private:

    /// @note disabled
    EffectMngr(const EffectMngr&)            = delete;
    EffectMngr& operator=(const EffectMngr&) = delete;

private:

    class Private;
    Private* const d = nullptr;
};

} // namespace Digikam
