/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2026-10-30
 * Description : an unit-test to check current-albums cleanup on album deletion
 *
 * SPDX-FileCopyrightText: 2026 by Andreas Winther <git.tumble747@simplelogin.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#pragma once

// Qt includes

#include <QDateTime>
#include <QMap>
#include <QString>
#include <QObject>

class TestAlbumManager : public QObject
{
    Q_OBJECT

public:

    explicit TestAlbumManager(QObject* const parent = nullptr)
        : QObject(parent)
    {
    }

private Q_SLOTS:

    void initTestCase();
    void cleanupTestCase();
    void init();

    void testRemoveFromCurrentAlbums();
    void testSetCurrentAlbumsEmptyList();
    void testDeleteCurrentTAlbum();
    void testDeleteCurrentSAlbum();
    void testScanRebuildClearsCurrentSAlbum();
    void testScanRemovesDeletedTAlbum();
    void testScanRemovesDeletedTAlbumTree();
    void testScanRemovesNestedStaleTAlbums();
    void testScanRecreatesMovedTAlbum();
    void testScanKeepsInternalTAlbum();
    void testScanKeepsTAlbumsOnFailedScanQuery();
    void testScanKeepsSAlbumsOnFailedScanQuery();
    void testScanKeepsPAlbumsOnFailedScanQuery();
    void testDeleteCurrentPAlbum();
    void testDeleteCurrentDAlbum();
    void testAlbumHistoryPurgeFromBackward();
    void testAlbumHistoryPurgeFromForward();
    void testAlbumHistoryPurgeOnRealDeletion();
    void testAlbumHistoryPurgeOnScanRemoval();
    void testAlbumHistoryPurgeCurrentEntry();
    void testAlbumHistoryPurgeRefillsForward();
    void testAlbumHistoryDeletionBracketGuard();
    void testAlbumHistoryIgnoresDeletionDrivenChanges();
    void testAlbumHistoryKeepsEntriesOnTAlbumMove();
    void testAlbumHistoryIgnoresMoveWindowChanges();
    void testAlbumHistoryPurgesTAlbumAfterMove();
    void testAlbumHistoryPurgesOnMergedTAlbum();
    void testAlbumHistoryPurgesStoredPositions();

private:

    QString m_dbPath;
    QString m_palbumFolderPath;

Q_SIGNALS:

    void datesJobData(const QMap<QDateTime, int>& map);
};
