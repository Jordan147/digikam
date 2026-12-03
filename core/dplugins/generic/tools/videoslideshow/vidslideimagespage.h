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

#pragma once

// Qt includes

#include <QList>
#include <QUrl>
#include <QString>

class QListWidgetItem;

// Local includes

#include "dwizardpage.h"

using namespace Digikam;

namespace DigikamGenericVideoSlideShowPlugin
{

class VidSlideImagesPage : public DWizardPage
{
    Q_OBJECT

public:

    explicit VidSlideImagesPage(QWizard* const dialog, const QString& title);
    ~VidSlideImagesPage()   override;

    void initializePage()   override;
    void cleanupPage()      override;
    bool validatePage()     override;
    bool isComplete() const override;

    void setItemsList(const QList<QUrl>& urls);

protected:

    bool eventFilter(QObject* obj, QEvent* event) override;

private Q_SLOTS:

    void slotOrderChanged();
    void slotDirectoryClicked();
    void slotDirectoryRowsMoved();
    void slotListSelectionChanged();
    void slotThumbSelected(int row);
    void slotThumbCheckChanged(QListWidgetItem* item);
    void slotResetChecks();
    void slotVideoPreviewTick();

private:

    void populateDirectoryList(const QList<QUrl>& urls);
    void populateThumbGridForDir(const QString& dirKey, const QString& selectPath = QString());
    void stopVideoPreview();
    void setManualRotationAngle(int targetAngle);
    void applyManualRotationDelta(int deltaDeg);
    void refreshNonManualThumbnails();

private:

    class Private;
    Private* const d = nullptr;
};

} // namespace DigikamGenericVideoSlideShowPlugin
