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

#include "albummanager_utest.h"

// Qt includes

#include <QDir>
#include <QDateTime>
#include <QList>
#include <QMetaObject>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QTime>
#include <QWidget>

// Local includes

#include "album.h"
#include "albumhistory.h"
#include "albummanager.h"
#include "coredb.h"
#include "coredbaccess.h"
#include "coredbbackend.h"
#include "coredbconstants.h"
#include "coredbsearchxml.h"
#include "dbengineparameters.h"
#include "digikam_debug.h"
#include "dtestdatadir.h"
#include "facedbaccess.h"
#include "scancontroller.h"
#include "tagscache.h"
#include "thumbsdbaccess.h"

using namespace Digikam;

QTEST_MAIN(TestAlbumManager)

namespace
{

QString minimalSearchQuery()
{
    SearchXmlWriter writer;
    writer.setFieldOperator(SearchXml::standardFieldOperator());
    writer.writeGroup();
    writer.writeField(QLatin1String("nottagged"), SearchXml::Equal);
    writer.finishField();
    writer.finishGroup();
    writer.finish();

    return writer.xml();
}

void connectHistorySlots(AlbumHistory* const history)
{
    const AlbumManager* const manager = AlbumManager::instance();

    QObject::connect(manager, SIGNAL(signalAlbumAboutToBeMoved(Album*)),
                     history, SLOT(slotAlbumAboutToBeMoved(Album*)));

    QObject::connect(manager, SIGNAL(signalAlbumAboutToBeDeleted(Album*)),
                     history, SLOT(slotAlbumAboutToBeDeleted(Album*)));

    QObject::connect(manager, SIGNAL(signalAlbumDeleted(Album*)),
                     history, SLOT(slotAlbumDeleted(Album*)));

    QObject::connect(manager, SIGNAL(signalAlbumHasBeenDeleted(Album*)),
                     history, SLOT(slotAlbumHasBeenDeleted(Album*)));

    QObject::connect(manager, SIGNAL(signalAlbumMoved(Album*)),
                     history, SLOT(slotAlbumMoved(Album*)));
}

bool hideDbTable(const QString& tableName)
{
    return (CoreDbAccess().backend()->execDirectSql(QLatin1String("ALTER TABLE ") + tableName
                                                    + QLatin1String(" RENAME TO ") + tableName + QLatin1String("HiddenByTest"))
                == BdEngineBackend::NoErrors);
}

bool restoreDbTable(const QString& tableName)
{
    return (CoreDbAccess().backend()->execDirectSql(QLatin1String("ALTER TABLE ") + tableName
                                                    + QLatin1String("HiddenByTest RENAME TO ") + tableName)
                == BdEngineBackend::NoErrors);
}

} // namespace

void TestAlbumManager::initTestCase()
{
    const QString suffix = QLatin1String("albummanager-utest-")
                         + QTime::currentTime().toString(QLatin1String("hhmmsszzz"));

    m_dbPath = QDir::temp().absoluteFilePath(suffix);

    QVERIFY2(!QDir::temp().exists(suffix), "Temporary database path already exists");

    QDir::temp().mkdir(suffix);

    qCDebug(DIGIKAM_TESTS_LOG) << "Using database path for test:" << m_dbPath;

    const QString filesPath = DTestDataDir::TestData(QString::fromUtf8("core/tests/database"))
                                     .root().path() + QLatin1Char('/');

    DbEngineParameters params;
    params.databaseType          = DbEngineParameters::SQLiteDatabaseType();
    params.setCoreDatabasePath(m_dbPath       + QLatin1String("/digikam-core-test.db"));
    params.setThumbsDatabasePath(m_dbPath     + QLatin1String("/digikam-thumbs-test.db"));
    params.setFaceDatabasePath(m_dbPath       + QLatin1String("/digikam-faces-test.db"));
    params.setSimilarityDatabasePath(m_dbPath + QLatin1String("/digikam-similarity-test.db"));
    params.legacyAndDefaultChecks();

    QVERIFY2(AlbumManager::instance()->setDatabase(params, false, filesPath),
             "Cannot initialize Sqlite database");

    ScanController::instance()->completeCollectionScan();

    // The scan below creates the root search album.

    QVERIFY(AlbumManager::instance()->findSAlbum(QLatin1String("PreScanSearch")) == nullptr);
    QVERIFY(AlbumManager::instance()->findSAlbumsBySearchType(DatabaseSearch::AdvancedSearch).isEmpty());
    QVERIFY(AlbumManager::instance()->createSAlbum(QLatin1String("PreScanSearch"),
                                                   DatabaseSearch::AdvancedSearch,
                                                   minimalSearchQuery())          == nullptr);

    AlbumManager::instance()->startScan();

    QVERIFY2(AlbumManager::instance()->findTAlbum(0) != nullptr,
             "Root tag album is missing after scan");

    QVERIFY2(AlbumManager::instance()->findSAlbum(QLatin1String("PreScanSearch")) == nullptr,
             "Pre-scan createSAlbum attempt left a search behind");
}

void TestAlbumManager::cleanupTestCase()
{
    if (!m_palbumFolderPath.isEmpty())
    {
        QDir dir(m_palbumFolderPath);
        dir.removeRecursively();
        m_palbumFolderPath.clear();
    }

    ScanController::instance()->shutDown();
    AlbumManager::instance()->cleanUp();
    CoreDbAccess::cleanUpDatabase();
    ThumbsDbAccess::cleanUpDatabase();
    FaceDbAccess::cleanUpDatabase();

    QDir dir(m_dbPath);
    dir.removeRecursively();
}

void TestAlbumManager::init()
{
    if (!m_palbumFolderPath.isEmpty())
    {
        QDir dir(m_palbumFolderPath);
        dir.removeRecursively();
        m_palbumFolderPath.clear();
    }

    AlbumManager::instance()->clearCurrentAlbums();
}

void TestAlbumManager::testRemoveFromCurrentAlbums()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("CurrentA"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("CurrentB"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());

    QList<Album*> albums;
    albums << tagA << tagB;
    manager->setCurrentAlbums(albums);
    QCOMPARE(manager->currentAlbums().size(), 2);

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    manager->removeFromCurrentAlbums(tagB);
    QCOMPARE(manager->currentAlbums().size(), 1);
    QVERIFY(manager->currentAlbums().contains(tagA));
    QVERIFY(!manager->currentAlbums().contains(tagB));
    QCOMPARE(currentSpy.count(), 1);

    manager->removeFromCurrentAlbums(tagB);
    QCOMPARE(manager->currentAlbums().size(), 1);
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testSetCurrentAlbumsEmptyList()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tag = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("CurrentEmpty"), QString(), errMsg);
    QVERIFY2(tag, errMsg.toLatin1().constData());

    manager->setCurrentAlbums(QList<Album*>() << tag);
    QVERIFY(manager->currentAlbums().contains(tag));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    manager->setCurrentAlbums(QList<Album*>());
    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testDeleteCurrentTAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tag = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("CurrentTag"), QString(), errMsg);
    QVERIFY2(tag, errMsg.toLatin1().constData());

    manager->setCurrentAlbums(QList<Album*>() << tag);
    QVERIFY(manager->currentAlbums().contains(tag));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    QVERIFY2(manager->deleteTAlbum(tag, errMsg), errMsg.toLatin1().constData());

    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testDeleteCurrentSAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    SAlbum* const search        = manager->createSAlbum(QLatin1String("CurrentSearch"),
                                                        DatabaseSearch::AdvancedSearch,
                                                        minimalSearchQuery());
    QVERIFY(search != nullptr);

    manager->setCurrentAlbums(QList<Album*>() << search);
    QVERIFY(manager->currentAlbums().contains(search));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    QVERIFY(manager->deleteSAlbum(search));

    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testScanRebuildClearsCurrentSAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    SAlbum* const search        = manager->createSAlbum(QLatin1String("VanishingSearch"),
                                                        DatabaseSearch::AdvancedSearch,
                                                        minimalSearchQuery());
    QVERIFY(search != nullptr);

    manager->setCurrentAlbums(QList<Album*>() << search);
    QVERIFY(manager->currentAlbums().contains(search));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    // Remove the search behind the manager's back, as an external database change does.

    CoreDbAccess().db()->deleteSearch(search->id());

    // The deferred scan rebuild must drop the stale SAlbum from current albums.

    QMetaObject::invokeMethod(manager, "scanSAlbums");

    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testScanRemovesDeletedTAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tag    = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("VanishingTag"), QString(), errMsg);
    QVERIFY2(tag, errMsg.toLatin1().constData());
    TAlbum* const keeper = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("SurvivingTag"), QString(), errMsg);
    QVERIFY2(keeper, errMsg.toLatin1().constData());

    const int newTagId   = CoreDbAccess().db()->addTag(0, QLatin1String("AddedTag"), QString(), 0);
    QVERIFY2(newTagId != -1, "Failed to add tag to database");
    const int tagId      = tag->id();

    manager->setCurrentAlbums(QList<Album*>() << tag << keeper);
    QVERIFY(manager->currentAlbums().contains(tag));
    QVERIFY(manager->currentAlbums().contains(keeper));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);
    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Remove the tag behind the manager's back, as another process does.

    CoreDbAccess().db()->deleteTag(tagId);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(tagId) == nullptr);
    QVERIFY(manager->allTAlbums().contains(keeper));
    QVERIFY(manager->findTAlbum(newTagId) != nullptr);

    QCOMPARE(manager->currentAlbums().size(), 1);
    QVERIFY(manager->currentAlbums().contains(keeper));
    QCOMPARE(currentSpy.count(), 1);
    QCOMPARE(deletedSpy.count(), 1);
}

void TestAlbumManager::testScanRemovesDeletedTAlbumTree()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const parent        = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("VanishingParent"), QString(), errMsg);
    QVERIFY2(parent, errMsg.toLatin1().constData());
    TAlbum* const child         = manager->createTAlbum(parent, QLatin1String("VanishingChild"), QString(), errMsg);
    QVERIFY2(child, errMsg.toLatin1().constData());

    const int parentId          = parent->id();
    const int childId           = child->id();

    manager->setCurrentAlbums(QList<Album*>() << child);
    QVERIFY(manager->currentAlbums().contains(child));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);
    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Remove the whole tag subtree behind the manager's back. The SQLite
    // delete_tagstree trigger cascade-deletes the descendant rows with the parent.

    CoreDbAccess().db()->deleteTag(parentId);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(parentId) == nullptr);
    QVERIFY(manager->findTAlbum(childId) == nullptr);
    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);

    // Each album is removed exactly once, the child with its parent.

    QCOMPARE(deletedSpy.count(), 2);
}

void TestAlbumManager::testScanRemovesNestedStaleTAlbums()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const grandparent   = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("VanishingGrandparent"), QString(), errMsg);
    QVERIFY2(grandparent, errMsg.toLatin1().constData());
    TAlbum* const middle        = manager->createTAlbum(grandparent, QLatin1String("VanishingMiddleTag"), QString(), errMsg);
    QVERIFY2(middle, errMsg.toLatin1().constData());
    TAlbum* const grandchild    = manager->createTAlbum(middle, QLatin1String("VanishingGrandchild"), QString(), errMsg);
    QVERIFY2(grandchild, errMsg.toLatin1().constData());

    const int grandparentId     = grandparent->id();
    const int middleId          = middle->id();
    const int grandchildId      = grandchild->id();

    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Remove the nested subtree behind the manager's back. The SQLite
    // delete_tagstree trigger cascade-deletes every descendant row, so one
    // deleteTag removes all three rows; a row outliving its parent is only
    // reachable on MariaDB, whose trigger prunes TagsTree alone.

    CoreDbAccess().db()->deleteTag(grandparentId);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(grandparentId) == nullptr);
    QVERIFY(manager->findTAlbum(middleId) == nullptr);
    QVERIFY(manager->findTAlbum(grandchildId) == nullptr);
    QCOMPARE(deletedSpy.count(), 3);
}

void TestAlbumManager::testScanRecreatesMovedTAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const oldParent     = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("VanishingMoveParent"), QString(), errMsg);
    QVERIFY2(oldParent, errMsg.toLatin1().constData());
    TAlbum* const newParent     = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("SurvivingMoveParent"), QString(), errMsg);
    QVERIFY2(newParent, errMsg.toLatin1().constData());
    TAlbum* const movedTag      = manager->createTAlbum(oldParent, QLatin1String("MovedTag"), QString(), errMsg);
    QVERIFY2(movedTag, errMsg.toLatin1().constData());

    const int oldParentId       = oldParent->id();
    const int newParentId       = newParent->id();
    const int movedTagId        = movedTag->id();

    manager->setCurrentAlbums(QList<Album*>() << movedTag);
    QVERIFY(manager->currentAlbums().contains(movedTag));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    // Record only this test's tags: a scan can also emit for tags created
    // behind the manager's back (e.g. the count job's person tags).

    QStringList lifecycleOrder;
    QObject lifecycleScope;

    QObject::connect(manager, &AlbumManager::signalAlbumDeleted, &lifecycleScope,
                     [&lifecycleOrder, movedTagId, oldParentId](Album* a)
        {
            if ((a->id() == movedTagId) || (a->id() == oldParentId))
            {
                lifecycleOrder << QLatin1String("deleted:") + QString::number(a->id());
            }
        });

    QObject::connect(manager, &AlbumManager::signalAlbumAdded, &lifecycleScope,
                     [&lifecycleOrder, movedTagId](Album* a)
        {
            if (a->id() == movedTagId)
            {
                lifecycleOrder << QLatin1String("added:") + QString::number(a->id());
            }
        });

    // Move the tag behind the manager's back, then remove its old parent.

    CoreDbAccess().db()->setTagParentID(movedTagId, newParentId);
    CoreDbAccess().db()->deleteTag(oldParentId);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(oldParentId) == nullptr);

    TAlbum* const recreated = manager->findTAlbum(movedTagId);
    QVERIFY2(recreated, "Moved tag album was not recreated under its new parent");
    QVERIFY(recreated->parent() == newParent);

    // Front-ends observe a deleted+added pair for the moved tag, the deletion first.

    QCOMPARE(lifecycleOrder,
             QStringList() << QLatin1String("deleted:") + QString::number(movedTagId)
                           << QLatin1String("deleted:") + QString::number(oldParentId)
                           << QLatin1String("added:")   + QString::number(movedTagId));

    // The freed album leaves the current selection; recreation does not restore it.

    QVERIFY(manager->currentAlbums().isEmpty());
    QVERIFY(!manager->currentAlbums().contains(recreated));
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testScanKeepsInternalTAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    // Create the internal color-label tag the way the label machinery does,
    // which also creates its internal root parent.

    const int redTagId          = TagsCache::instance()->getOrCreateInternalTag(InternalTagName::colorLabelRed());
    QVERIFY2(redTagId > 0, "Failed to create the internal color-label tag");

    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    // scanTags() returns internal tags as well, so the scan creates their albums.

    TAlbum* const internalRoot  = manager->findTAlbum(QLatin1String("/_Digikam_Internal_Tags_"));
    QVERIFY2(internalRoot, "Internal root tag has no album after scan");

    TAlbum* const redTag        = manager->findTAlbum(redTagId);
    QVERIFY2(redTag, "Internal color-label tag has no album after scan");
    QVERIFY(redTag->parent() == internalRoot);
    QVERIFY(redTag->isInternalTag());
    QVERIFY(internalRoot->isInternalTag());

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    // An internal tag is never absent from the scan: the same albums must survive.

    QVERIFY(manager->findTAlbum(redTagId) == redTag);
    QVERIFY(manager->findTAlbum(QLatin1String("/_Digikam_Internal_Tags_")) == internalRoot);
    QCOMPARE(deletedSpy.count(), 0);
}

void TestAlbumManager::testScanKeepsTAlbumsOnFailedScanQuery()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const parent        = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("ScanFailureParent"), QString(), errMsg);
    QVERIFY2(parent, errMsg.toLatin1().constData());
    TAlbum* const child         = manager->createTAlbum(parent, QLatin1String("ScanFailureChild"), QString(), errMsg);
    QVERIFY2(child, errMsg.toLatin1().constData());

    const int parentId          = parent->id();
    const int childId           = child->id();

    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Hide the Tags table so the scan query fails, as a transient database failure does.

    QVERIFY2(hideDbTable(QLatin1String("Tags")), "Failed to hide the Tags table");

    BdEngineBackend::QueryState scanState;
    CoreDbAccess().db()->scanTags(&scanState);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    // Capture the tree before restoring, so a failing assertion cannot leave the table hidden.

    const bool parentSurvived   = (manager->findTAlbum(parentId) != nullptr);
    const bool childSurvived    = (manager->findTAlbum(childId) != nullptr);
    const int  deletionCount    = deletedSpy.count();

    QVERIFY2(restoreDbTable(QLatin1String("Tags")), "Failed to restore the Tags table");

    QVERIFY2(scanState != BdEngineBackend::NoErrors, "scanTags did not report the failed query");
    QVERIFY2(parentSurvived, "Failed scan wiped the tag tree");
    QVERIFY2(childSurvived, "Failed scan wiped the tag tree");
    QCOMPARE(deletionCount, 0);

    // The next scan reconciles against the working database again.

    CoreDbAccess().db()->scanTags(&scanState);
    QVERIFY2(scanState == BdEngineBackend::NoErrors, "scanTags still reports an error after recovery");

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(parentId) != nullptr);
    QVERIFY(manager->findTAlbum(childId) != nullptr);
    QCOMPARE(deletedSpy.count(), 0);
}

void TestAlbumManager::testScanKeepsSAlbumsOnFailedScanQuery()
{
    AlbumManager* const manager = AlbumManager::instance();

    const SAlbum* const search  = manager->createSAlbum(QLatin1String("ScanFailureSearch"),
                                                        DatabaseSearch::AdvancedSearch,
                                                        minimalSearchQuery());
    QVERIFY(search != nullptr);

    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Hide the Searches table so the scan query fails, as a transient database failure does.

    QVERIFY2(hideDbTable(QLatin1String("Searches")), "Failed to hide the Searches table");

    BdEngineBackend::QueryState scanState;
    CoreDbAccess().db()->scanSearches(&scanState);

    QMetaObject::invokeMethod(manager, "scanSAlbums");

    // Capture the tree before restoring, so a failing assertion cannot leave the table hidden.

    const bool searchSurvived   = (manager->findSAlbum(QLatin1String("ScanFailureSearch")) != nullptr);
    const int  deletionCount    = deletedSpy.count();

    QVERIFY2(restoreDbTable(QLatin1String("Searches")), "Failed to restore the Searches table");

    QVERIFY2(scanState != BdEngineBackend::NoErrors, "scanSearches did not report the failed query");
    QVERIFY2(searchSurvived, "Failed scan wiped the search tree");
    QCOMPARE(deletionCount, 0);

    // The next scan reconciles against the working database again.

    CoreDbAccess().db()->scanSearches(&scanState);
    QVERIFY2(scanState == BdEngineBackend::NoErrors, "scanSearches still reports an error after recovery");

    QMetaObject::invokeMethod(manager, "scanSAlbums");

    QVERIFY(manager->findSAlbum(QLatin1String("ScanFailureSearch")) != nullptr);
    QCOMPARE(deletedSpy.count(), 0);
}

void TestAlbumManager::testScanKeepsPAlbumsOnFailedScanQuery()
{
    AlbumManager* const manager = AlbumManager::instance();

    PAlbum* rootAlbum           = nullptr;

    const AlbumList palbums     = manager->allPAlbums();

    for (Album* const album : std::as_const(palbums))
    {
        PAlbum* const palbum = static_cast<PAlbum*>(album);

        if (palbum->isAlbumRoot() && !palbum->isRoot())
        {
            rootAlbum = palbum;
            break;
        }
    }

    QVERIFY2(rootAlbum, "No album root found for the collection");

    QSignalSpy deletedSpy(manager, &AlbumManager::signalAlbumDeleted);

    // Hide the Albums table so the scan query fails, as a transient database failure does.

    QVERIFY2(hideDbTable(QLatin1String("Albums")), "Failed to hide the Albums table");

    BdEngineBackend::QueryState scanState;
    CoreDbAccess().db()->scanAlbums(&scanState);

    QMetaObject::invokeMethod(manager, "scanPAlbums");

    // Capture the tree before restoring, so a failing assertion cannot leave the table hidden.

    const bool rootSurvived     = manager->allPAlbums().contains(rootAlbum);
    const int  deletionCount    = deletedSpy.count();

    QVERIFY2(restoreDbTable(QLatin1String("Albums")), "Failed to restore the Albums table");

    QVERIFY2(scanState != BdEngineBackend::NoErrors, "scanAlbums did not report the failed query");
    QVERIFY2(rootSurvived, "Failed scan wiped the album tree");
    QCOMPARE(deletionCount, 0);

    // The next scan reconciles against the working database again.

    CoreDbAccess().db()->scanAlbums(&scanState);
    QVERIFY2(scanState == BdEngineBackend::NoErrors, "scanAlbums still reports an error after recovery");

    QMetaObject::invokeMethod(manager, "scanPAlbums");

    QVERIFY(manager->allPAlbums().contains(rootAlbum));
    QCOMPARE(deletedSpy.count(), 0);
}

void TestAlbumManager::testDeleteCurrentPAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    PAlbum* parent              = nullptr;

    const AlbumList palbums     = manager->allPAlbums();

    for (Album* const album : std::as_const(palbums))
    {
        PAlbum* const palbum = static_cast<PAlbum*>(album);

        if (palbum->isAlbumRoot() && !palbum->isRoot())
        {
            parent = palbum;
            break;
        }
    }

    QVERIFY2(parent, "No album root found for the collection");

    const QString albumName     = QLatin1String("CurrentPAlbum-")
                                  + QTime::currentTime().toString(QLatin1String("hhmmsszzz"));
    m_palbumFolderPath          = QDir(parent->folderPath()).filePath(albumName);

    QString errMsg;
    PAlbum* const album         = manager->createPAlbum(parent, albumName,
                                                        QString(), QDate(2020, 1, 1),
                                                        QLatin1String("Test"), errMsg);
    QVERIFY2(album, errMsg.toLatin1().constData());

    manager->setCurrentAlbums(QList<Album*>() << album);
    QVERIFY(manager->currentAlbums().contains(album));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    CoreDbAccess().db()->deleteAlbum(album->id());

    QMetaObject::invokeMethod(manager, "scanPAlbums");

    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testDeleteCurrentDAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    QMap<QDateTime, int> datesMap;
    datesMap[QDateTime(QDate(2020, 6, 15), QTime(12, 0))] = 3;

    connect(this, SIGNAL(datesJobData(QMap<QDateTime,int>)),
            manager, SLOT(slotDatesJobData(QMap<QDateTime,int>)));

    Q_EMIT datesJobData(datesMap);

    DAlbum* currentAlbum        = nullptr;

    const AlbumList dalbums = manager->allDAlbums();

    for (Album* const album : std::as_const(dalbums))
    {
        DAlbum* const dalbum = static_cast<DAlbum*>(album);

        if ((dalbum->range() == DAlbum::Month) && (dalbum->date() == QDate(2020, 6, 1)))
        {
            currentAlbum = dalbum;
            break;
        }
    }

    QVERIFY2(currentAlbum, "Month DAlbum was not created");

    manager->setCurrentAlbums(QList<Album*>() << currentAlbum);
    QVERIFY(manager->currentAlbums().contains(currentAlbum));

    QSignalSpy currentSpy(manager, &AlbumManager::signalAlbumCurrentChanged);

    QMap<QDateTime, int> otherDatesMap;
    otherDatesMap[QDateTime(QDate(2019, 3, 2), QTime(12, 0))] = 1;

    Q_EMIT datesJobData(otherDatesMap);

    QVERIFY(manager->currentAlbums().isEmpty());
    QCOMPARE(currentSpy.count(), 1);
}

void TestAlbumManager::testAlbumHistoryPurgeFromBackward()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryA"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryB"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryC"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    history.addAlbums(QList<Album*>() << tagA, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagC, &widget);

    history.deleteAlbum(tagA);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagC);

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("HistoryB"));
}

void TestAlbumManager::testAlbumHistoryPurgeFromForward()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryD"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryE"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryF"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    history.addAlbums(QList<Album*>() << tagC, &widget);
    history.addAlbums(QList<Album*>() << tagA, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget, 2);

    history.deleteAlbum(tagA);

    QVERIFY(history.isForwardEmpty());

    QStringList forwardTitles;
    history.getForwardHistory(forwardTitles);
    QVERIFY(forwardTitles.isEmpty());
}

void TestAlbumManager::testAlbumHistoryPurgeOnRealDeletion()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryG"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryH"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryI"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connect(manager, SIGNAL(signalAlbumDeleted(Album*)),
            &history, SLOT(slotAlbumDeleted(Album*)));

    history.addAlbums(QList<Album*>() << tagA, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagC, &widget);

    QVERIFY2(manager->deleteTAlbum(tagA, errMsg), errMsg.toLatin1().constData());

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("HistoryH"));

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagC);

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget);
    QVERIFY(walkedAlbums.first() == tagB);
}

void TestAlbumManager::testAlbumHistoryPurgeOnScanRemoval()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryQ"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryR"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryS"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connectHistorySlots(&history);

    history.addAlbums(QList<Album*>() << tagA, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagB, &widget);
    history.addAlbums(QList<Album*>() << tagC, &widget);

    const int tagAId = tagA->id();

    // Remove the tag behind the manager's back, as another process does.

    CoreDbAccess().db()->deleteTag(tagAId);

    QMetaObject::invokeMethod(manager, "scanTAlbums");

    QVERIFY(manager->findTAlbum(tagAId) == nullptr);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagC);

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("HistoryR"));

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget);
    QVERIFY(walkedAlbums.first() == tagB);
}

void TestAlbumManager::testAlbumHistoryPurgeCurrentEntry()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tag           = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryJ"), QString(), errMsg);
    QVERIFY2(tag, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    history.addAlbums(QList<Album*>() << tag, &widget);

    history.deleteAlbum(tag);

    QVERIFY(history.isBackwardEmpty());
    QVERIFY(history.isForwardEmpty());
}

void TestAlbumManager::testAlbumHistoryPurgeRefillsForward()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagK          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryK"), QString(), errMsg);
    QVERIFY2(tagK, errMsg.toLatin1().constData());
    TAlbum* const tagL          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryL"), QString(), errMsg);
    QVERIFY2(tagL, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    history.addAlbums(QList<Album*>() << tagK, &widget);
    history.addAlbums(QList<Album*>() << tagL, &widget);

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget);

    history.deleteAlbum(tagK);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagL);

    QVERIFY(history.isForwardEmpty());
}

void TestAlbumManager::testAlbumHistoryDeletionBracketGuard()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tag           = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryM"), QString(), errMsg);
    QVERIFY2(tag, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    history.slotAlbumAboutToBeDeleted(tag);

    history.addAlbums(QList<Album*>() << tag, &widget);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == nullptr);

    QHash<LabelsTreeView::Labels, QList<int> > labels;
    history.addAlbums(QList<Album*>() << tag, &widget, labels);

    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == nullptr);

    history.slotAlbumHasBeenDeleted(tag);

    history.addAlbums(QList<Album*>() << tag, &widget);

    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tag);
}

void TestAlbumManager::testAlbumHistoryIgnoresDeletionDrivenChanges()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryN"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryO"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("HistoryP"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connect(manager, SIGNAL(signalAlbumAboutToBeDeleted(Album*)),
            &history, SLOT(slotAlbumAboutToBeDeleted(Album*)));

    connect(manager, SIGNAL(signalAlbumDeleted(Album*)),
            &history, SLOT(slotAlbumDeleted(Album*)));

    connect(manager, SIGNAL(signalAlbumHasBeenDeleted(Album*)),
            &history, SLOT(slotAlbumHasBeenDeleted(Album*)));

    QMetaObject::Connection pushConnection =
        connect(manager, &AlbumManager::signalAlbumCurrentChanged, &history,
                [&history, &widget]()
            {
                history.addAlbums(AlbumManager::instance()->currentAlbums(), &widget);
            }
    );

    manager->setCurrentAlbums(QList<Album*>() << tagC);
    manager->setCurrentAlbums(QList<Album*>() << tagA);

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget);

    QVERIFY(!history.isForwardEmpty());

    manager->setCurrentAlbums(QList<Album*>() << tagC);

    manager->setCurrentAlbums(QList<Album*>() << tagA << tagB);

    QVERIFY2(manager->deleteTAlbum(tagA, errMsg), errMsg.toLatin1().constData());

    QVERIFY(history.isBackwardEmpty());

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagC);

    QStringList forwardTitles;
    history.getForwardHistory(forwardTitles);
    QVERIFY(forwardTitles.isEmpty());

    disconnect(pushConnection);

    history.addAlbums(QList<Album*>() << tagB, &widget);

    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagB);
}

void TestAlbumManager::testAlbumHistoryKeepsEntriesOnTAlbumMove()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveKeepA"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveKeepB"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveKeepC"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connectHistorySlots(&history);

    history.addAlbums(QList<Album*>() << tagC, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);

    QVERIFY2(manager->moveTAlbum(tagB, tagC, errMsg), errMsg.toLatin1().constData());

    QVERIFY(tagB->parent() == tagC);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagA);

    QVERIFY(!history.isBackwardEmpty());

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("MoveKeepC"));

    QList<Album*> walkedAlbums;
    QWidget* walkedWidget       = nullptr;
    history.back(walkedAlbums, &walkedWidget);
    QVERIFY(walkedAlbums == QList<Album*>() << tagC);

    QVERIFY(!history.isForwardEmpty());

    QStringList forwardTitles;
    history.getForwardHistory(forwardTitles);
    QCOMPARE(forwardTitles, QStringList() << QLatin1String("MoveKeepA/MoveKeepB"));
}

void TestAlbumManager::testAlbumHistoryIgnoresMoveWindowChanges()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveSpanA"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveSpanB"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveSpanC"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connectHistorySlots(&history);

    history.addAlbums(QList<Album*>() << tagC, &widget);
    history.addAlbums(QList<Album*>() << tagA << tagB, &widget);

    // signalAlbumAdded arrives between signalAlbumHasBeenDeleted and
    // signalAlbumMoved: a listener changing the selection there must not
    // push a history entry.

    QMetaObject::Connection pushConnection =
        connect(manager, &AlbumManager::signalAlbumAdded, &history,
                [&history, &widget, tagC]()
            {
                history.addAlbums(QList<Album*>() << tagC, &widget);
            }
    );

    QVERIFY2(manager->moveTAlbum(tagB, tagC, errMsg), errMsg.toLatin1().constData());

    disconnect(pushConnection);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagA);

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("MoveSpanC"));

    history.addAlbums(QList<Album*>() << tagB, &widget);

    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagB);
}

void TestAlbumManager::testAlbumHistoryPurgesTAlbumAfterMove()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagD          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MovePurgeD"), QString(), errMsg);
    QVERIFY2(tagD, errMsg.toLatin1().constData());
    TAlbum* const tagE          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MovePurgeE"), QString(), errMsg);
    QVERIFY2(tagE, errMsg.toLatin1().constData());
    TAlbum* const tagF          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MovePurgeF"), QString(), errMsg);
    QVERIFY2(tagF, errMsg.toLatin1().constData());

    QWidget widget;
    AlbumHistory history;

    connectHistorySlots(&history);

    history.addAlbums(QList<Album*>() << tagD, &widget);
    history.addAlbums(QList<Album*>() << tagD << tagE, &widget);
    history.addAlbums(QList<Album*>() << tagF, &widget);

    QVERIFY2(manager->moveTAlbum(tagE, tagF, errMsg), errMsg.toLatin1().constData());

    QVERIFY2(manager->deleteTAlbum(tagE, errMsg), errMsg.toLatin1().constData());

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagF);

    QStringList backwardTitles;
    history.getBackwardHistory(backwardTitles);
    QCOMPARE(backwardTitles, QStringList() << QLatin1String("MovePurgeD"));

    QVERIFY(history.isForwardEmpty());
}

void TestAlbumManager::testAlbumHistoryPurgesOnMergedTAlbum()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagG          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveMergeG"), QString(), errMsg);
    QVERIFY2(tagG, errMsg.toLatin1().constData());
    TAlbum* const tagH          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("MoveMergeH"), QString(), errMsg);
    QVERIFY2(tagH, errMsg.toLatin1().constData());
    TAlbum* const tagG2         = manager->createTAlbum(tagH, QLatin1String("MoveMergeG"), QString(), errMsg);
    QVERIFY2(tagG2, errMsg.toLatin1().constData());

    const int tagGId            = tagG->id();

    QWidget widget;
    AlbumHistory history;

    connectHistorySlots(&history);

    history.addAlbums(QList<Album*>() << tagH, &widget);
    history.addAlbums(QList<Album*>() << tagG << tagG2, &widget);

    QVERIFY2(manager->mergeTAlbum(tagG, tagG2, false, errMsg), errMsg.toLatin1().constData());

    QVERIFY(manager->findTAlbum(tagGId) == nullptr);

    Album* currentAlbum         = nullptr;
    QWidget* currentW           = nullptr;
    history.getCurrentAlbum(&currentAlbum, &currentW);
    QVERIFY(currentAlbum == tagH);

    QVERIFY(history.isBackwardEmpty());
    QVERIFY(history.isForwardEmpty());
}

void TestAlbumManager::testAlbumHistoryPurgesStoredPositions()
{
    AlbumManager* const manager = AlbumManager::instance();

    QString errMsg;
    TAlbum* const tagA          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("PosPurgeA"), QString(), errMsg);
    QVERIFY2(tagA, errMsg.toLatin1().constData());
    TAlbum* const tagB          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("PosPurgeB"), QString(), errMsg);
    QVERIFY2(tagB, errMsg.toLatin1().constData());
    TAlbum* const tagC          = manager->createTAlbum(manager->findTAlbum(0), QLatin1String("PosPurgeC"), QString(), errMsg);
    QVERIFY2(tagC, errMsg.toLatin1().constData());

    AlbumHistory history;

    manager->setCurrentAlbums(QList<Album*>() << tagA << tagB);
    history.slotCurrentChange(ItemInfo());

    manager->setCurrentAlbums(QList<Album*>() << tagC);
    history.slotCurrentChange(ItemInfo());

    QSignalSpy restoreSpy(&history, &AlbumHistory::signalSetCurrent);

    manager->setCurrentAlbums(QList<Album*>() << tagA << tagB);
    history.slotAlbumSelected();
    QCOMPARE(restoreSpy.count(), 1);

    manager->setCurrentAlbums(QList<Album*>() << tagC);
    history.slotAlbumSelected();
    QCOMPARE(restoreSpy.count(), 2);

    history.deleteAlbum(tagA);

    manager->setCurrentAlbums(QList<Album*>() << tagA << tagB);
    history.slotAlbumSelected();
    QCOMPARE(restoreSpy.count(), 2);

    manager->setCurrentAlbums(QList<Album*>() << tagC);
    history.slotAlbumSelected();
    QCOMPARE(restoreSpy.count(), 3);
}
