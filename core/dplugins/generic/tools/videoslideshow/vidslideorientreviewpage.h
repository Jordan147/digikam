/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2026-12-03
 * Description : Pre-transcode album-by-album orientation review page.
 *
 * SPDX-FileCopyrightText: 2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#pragma once

// Local includes

#include "dwizardpage.h"

using namespace Digikam;

namespace DigikamGenericVideoSlideShowPlugin
{

class VidSlideOrientReviewPage : public DWizardPage
{
    Q_OBJECT

public:

    explicit VidSlideOrientReviewPage(QWizard* const dialog, const QString& title);
    ~VidSlideOrientReviewPage() override;

    void initializePage()   override;
    bool validatePage()     override;
    bool isComplete() const override;

protected:

    bool eventFilter(QObject* obj, QEvent* event) override;

private Q_SLOTS:

    void slotAlbumSelected(int row);
    void slotPhotoSelected(int row);
    void slotRotateLeft();
    void slotRotateRight();
    void slotRotate180();
    void slotResetOrient();
    void slotConfirmCurrentAlbum();
    void slotConfirmAllAlbums();

private:

    void populateAlbumPhotos(int albumRow);
    void applyManualRotationDelta(int deltaDeg);
    void setManualRotationAngle(int targetAngle);
    void refreshNonManualThumbnails();
    void updateAlbumItemLabel(int row);

private:

    class Private;
    Private* const d = nullptr;
};

} // namespace DigikamGenericVideoSlideShowPlugin
