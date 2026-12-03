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

#include "vidslideorientreviewpage.h"

// C++ includes

#include <functional>

// Qt includes

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTransform>
#include <QVBoxLayout>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "autoorient.h"
#include "vidslidesettings.h"
#include "vidslidewizard.h"

namespace DigikamGenericVideoSlideShowPlugin
{

namespace
{

QImage loadBaseImage(const QString& filePath, int maxDim)
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    const QSize origSz = reader.size();

    if (origSz.isValid() && (origSz.width() > maxDim || origSz.height() > maxDim))
    {
        reader.setScaledSize(origSz.scaled(maxDim, maxDim, Qt::KeepAspectRatio));
    }

    return reader.read();
}

int resolveEffectiveAngle(const QString& filePath,
                          VidSlideSettings* const settings,
                          QHash<QString, int>& autoOrientCache,
                          const QImage& hintBaseImg = QImage(),
                          bool* outManual = nullptr)
{
    bool hasManual  = false;
    const int saved = settings ? settings->savedOrientationFor(filePath, &hasManual) : -1;

    if (outManual)
    {
        *outManual = hasManual;
    }

    if (hasManual && saved >= 0)
    {
        return saved;
    }

    if (!settings || !settings->enableAutoOrient)
    {
        return 0;
    }

    if (autoOrientCache.contains(filePath))
    {
        return autoOrientCache.value(filePath, 0);
    }

    if (saved >= 0)
    {
        autoOrientCache.insert(filePath, saved);
        return saved;
    }

    const QImage evalImg = !hintBaseImg.isNull() ? hintBaseImg : loadBaseImage(filePath, 640);
    const int angle      = evalImg.isNull() ? 0 : AutoOrient::detectUprightRotation(evalImg);
    autoOrientCache.insert(filePath, angle);
    settings->saveOrientation(filePath, angle, false);
    return angle;
}

QImage rotateByAngle(const QImage& base, int angle)
{
    if (base.isNull() || angle == 0)
    {
        return base;
    }

    QTransform tr;
    tr.rotate(angle);
    return base.transformed(tr, Qt::SmoothTransformation);
}

} // anonymous namespace

class Q_DECL_HIDDEN VidSlideOrientReviewPage::Private
{
public:

    explicit Private(QWizard* const dialog)
    {
        wizard = dynamic_cast<VidSlideWizard*>(dialog);

        if (wizard)
        {
            settings = wizard->settings();
        }
    }

public:

    QListWidget*                   albumList       = nullptr;
    QListWidget*                   thumbGrid       = nullptr;
    QLabel*                        statusLabel     = nullptr;
    QLabel*                        previewLabel    = nullptr;
    QLabel*                        orientInfoLabel = nullptr;
    QPushButton*                   rotLeftBtn      = nullptr;
    QPushButton*                   rotRightBtn     = nullptr;
    QPushButton*                   rot180Btn       = nullptr;
    QPushButton*                   rotResetBtn     = nullptr;
    QPushButton*                   confirmAlbumBtn = nullptr;
    QPushButton*                   confirmAllBtn   = nullptr;

    QStringList                    albumOrder;
    QHash<QString, QStringList>    albumPhotos;
    QSet<QString>                  confirmedAlbums;
    QHash<QString, int>            autoOrientCache;

    QString                        currentFile;
    QImage                         currentBaseImg;
    int                            currentAngle    = 0;

    VidSlideWizard*                wizard          = nullptr;
    VidSlideSettings*              settings        = nullptr;
};

VidSlideOrientReviewPage::VidSlideOrientReviewPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d          (new Private(dialog))
{
    setObjectName(QLatin1String("OrientReviewPage"));

    QWidget* const container = new QWidget(this);
    QVBoxLayout* const vbox  = new QVBoxLayout(container);
    vbox->setContentsMargins(0, 4, 0, 0);
    vbox->setSpacing(6);

    QLabel* const desc = new QLabel(container);
    desc->setWordWrap(true);
    desc->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    desc->setText(i18n("Review each album before transcoding to verify that people, landscapes, "
                       "buildings, vehicles, trees, and objects are oriented upright. "
                       "Confirm all albums to proceed."));

    d->statusLabel = new QLabel(container);

    QHBoxLayout* const split = new QHBoxLayout;
    split->setSpacing(8);

    // Left: Albums list
    d->albumList = new QListWidget(container);
    d->albumList->setMinimumWidth(210);
    d->albumList->setMaximumWidth(270);

    // Middle: Photo thumbnails in selected album
    d->thumbGrid = new QListWidget(container);
    d->thumbGrid->setViewMode(QListView::IconMode);
    d->thumbGrid->setResizeMode(QListView::Adjust);
    d->thumbGrid->setMovement(QListView::Static);
    d->thumbGrid->setIconSize(QSize(112, 84));
    d->thumbGrid->setGridSize(QSize(132, 114));
    d->thumbGrid->setSpacing(4);
    d->thumbGrid->setUniformItemSizes(true);
    d->thumbGrid->setWrapping(true);
    d->thumbGrid->setFlow(QListView::LeftToRight);
    d->thumbGrid->installEventFilter(this);

    // Right: Selected photo preview + manual rotation + learning
    QFrame* const previewFrame = new QFrame(container);
    previewFrame->setFrameShape(QFrame::StyledPanel);
    previewFrame->setMinimumWidth(250);
    QVBoxLayout* const pbox = new QVBoxLayout(previewFrame);
    pbox->setContentsMargins(8, 8, 8, 8);
    pbox->setSpacing(6);

    d->previewLabel = new QLabel(previewFrame);
    d->previewLabel->setAlignment(Qt::AlignCenter);
    d->previewLabel->setMinimumSize(230, 190);
    d->previewLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    d->orientInfoLabel = new QLabel(previewFrame);
    d->orientInfoLabel->setAlignment(Qt::AlignCenter);
    d->orientInfoLabel->setWordWrap(true);

    QHBoxLayout* const rotRow = new QHBoxLayout;
    d->rotLeftBtn  = new QPushButton(i18n("Rotate Left 90°"), previewFrame);
    d->rotRightBtn = new QPushButton(i18n("Rotate Right 90°"), previewFrame);
    d->rot180Btn   = new QPushButton(i18n("Flip 180°"), previewFrame);
    d->rotResetBtn = new QPushButton(i18n("Auto"), previewFrame);

    rotRow->addWidget(d->rotLeftBtn);
    rotRow->addWidget(d->rotRightBtn);
    rotRow->addWidget(d->rot180Btn);
    rotRow->addWidget(d->rotResetBtn);

    pbox->addWidget(d->previewLabel, 10);
    pbox->addWidget(d->orientInfoLabel, 0);
    pbox->addLayout(rotRow, 0);

    split->addWidget(d->albumList, 2);
    split->addWidget(d->thumbGrid, 5);
    split->addWidget(previewFrame, 3);

    QHBoxLayout* const actionRow = new QHBoxLayout;
    d->confirmAlbumBtn = new QPushButton(i18n("Confirm Album & Next"), container);
    d->confirmAllBtn   = new QPushButton(i18n("Confirm All Albums"), container);
    actionRow->addWidget(d->statusLabel, 10);
    actionRow->addWidget(d->confirmAlbumBtn);
    actionRow->addWidget(d->confirmAllBtn);

    vbox->addWidget(desc, 0);
    vbox->addLayout(split, 10);
    vbox->addLayout(actionRow, 0);

    setPageWidget(container);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("object-rotate-right")));

    connect(d->albumList, &QListWidget::currentRowChanged,
            this, &VidSlideOrientReviewPage::slotAlbumSelected);
    connect(d->thumbGrid, &QListWidget::currentRowChanged,
            this, &VidSlideOrientReviewPage::slotPhotoSelected);
    connect(d->rotLeftBtn,  &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotRotateLeft);
    connect(d->rotRightBtn, &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotRotateRight);
    connect(d->rot180Btn,   &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotRotate180);
    connect(d->rotResetBtn, &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotResetOrient);
    connect(d->confirmAlbumBtn, &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotConfirmCurrentAlbum);
    connect(d->confirmAllBtn,   &QPushButton::clicked, this, &VidSlideOrientReviewPage::slotConfirmAllAlbums);

    auto bindShiftKey = [this](Qt::Key key, const std::function<void()>& action)
    {
        QShortcut* const sc = new QShortcut(QKeySequence(Qt::SHIFT | key), this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, [this, action]()
        {
            if (isVisible())
            {
                action();
            }
        });
    };

    bindShiftKey(Qt::Key_Up,    [this]() { setManualRotationAngle(0); });
    bindShiftKey(Qt::Key_Right, [this]() { slotRotateRight(); });
    bindShiftKey(Qt::Key_Down,  [this]() { slotRotate180(); });
    bindShiftKey(Qt::Key_Left,  [this]() { slotRotateLeft(); });
}

VidSlideOrientReviewPage::~VidSlideOrientReviewPage()
{
    delete d;
}

void VidSlideOrientReviewPage::initializePage()
{
    d->albumOrder.clear();
    d->albumPhotos.clear();
    d->confirmedAlbums.clear();
    d->autoOrientCache.clear();
    d->albumList->clear();
    d->thumbGrid->clear();
    d->currentFile.clear();
    d->currentBaseImg = QImage();

    if (!d->settings)
    {
        return;
    }

    const QString rootDir = d->settings->detectRootDirectory();
    QHash<QString, QStringList> grouped;

    for (const QUrl& url : std::as_const(d->settings->inputImages))
    {
        const QString path = url.toLocalFile();

        if (path.isEmpty() || VidSlideSettings::isVideoFile(path))
        {
            continue;
        }

        QString albumName = d->settings->subdirectoryForUrl(url, rootDir);

        if (albumName.isEmpty())
        {
            albumName = QFileInfo(path).dir().dirName();
        }

        if (!grouped.contains(albumName))
        {
            d->albumOrder.append(albumName);
        }

        grouped[albumName].append(path);
    }

    const QStringList preferredOrder = d->settings->orderedSubdirectories();
    QStringList finalOrder;
    QSet<QString> addedAlbums;

    if (d->settings->preserveCustomItemOrder)
    {
        finalOrder = d->albumOrder;
    }
    else
    {
        for (const QString& sub : preferredOrder)
        {
            if (d->albumPhotos.contains(sub) && !addedAlbums.contains(sub))
            {
                addedAlbums.insert(sub);
                finalOrder.append(sub);
            }
        }

        std::sort(d->albumOrder.begin(), d->albumOrder.end(), VidSlideSettings::compareSubdirNames);

        for (const QString& alb : std::as_const(d->albumOrder))
        {
            if (!addedAlbums.contains(alb))
            {
                addedAlbums.insert(alb);
                finalOrder.append(alb);
            }
        }

        d->albumOrder = finalOrder;
    }
    d->albumPhotos = grouped;

    d->albumList->setUpdatesEnabled(false);

    for (int i = 0; i < d->albumOrder.size(); ++i)
    {
        new QListWidgetItem(d->albumList);
        updateAlbumItemLabel(i);
    }

    d->albumList->setUpdatesEnabled(true);

    if (!d->albumOrder.isEmpty())
    {
        d->albumList->setCurrentRow(0);
    }

    d->confirmAlbumBtn->setEnabled(!d->albumOrder.isEmpty());
    d->confirmAllBtn->setEnabled(!d->albumOrder.isEmpty());
    Q_EMIT completeChanged();
}

void VidSlideOrientReviewPage::updateAlbumItemLabel(int row)
{
    if (row < 0 || row >= d->albumOrder.size())
    {
        return;
    }

    QListWidgetItem* const item = d->albumList->item(row);

    if (!item)
    {
        return;
    }

    const QString& album     = d->albumOrder.at(row);
    const bool confirmed     = d->confirmedAlbums.contains(album);
    const int photoCount     = d->albumPhotos.value(album).size();
    const QString prefix     = confirmed ? i18n("[Confirmed]") : i18n("[Pending]");

    item->setText(QString::fromLatin1("%1 %2 (%3)").arg(prefix, album).arg(photoCount));

    d->statusLabel->setText(i18n("Confirmed albums: %1 / %2",
                                 d->confirmedAlbums.size(),
                                 d->albumOrder.size()));
}

void VidSlideOrientReviewPage::populateAlbumPhotos(int albumRow)
{
    d->thumbGrid->setUpdatesEnabled(false);
    d->thumbGrid->clear();

    if (albumRow >= 0 && albumRow < d->albumOrder.size())
    {
        const QString& album      = d->albumOrder.at(albumRow);
        const QStringList& photos = d->albumPhotos.value(album);

        for (const QString& path : photos)
        {
            const QImage baseThumb = loadBaseImage(path, 192);
            const int angle        = resolveEffectiveAngle(path, d->settings, d->autoOrientCache, baseThumb);
            const QImage thumb     = rotateByAngle(baseThumb, angle);
            QListWidgetItem* const item = new QListWidgetItem(
                QIcon(QPixmap::fromImage(thumb)),
                QFileInfo(path).fileName(),
                d->thumbGrid);
            item->setData(Qt::UserRole, path);
        }
    }

    d->thumbGrid->setUpdatesEnabled(true);

    if (d->thumbGrid->count() > 0)
    {
        d->thumbGrid->setCurrentRow(0);
    }
    else
    {
        slotPhotoSelected(-1);
    }
}

void VidSlideOrientReviewPage::slotAlbumSelected(int row)
{
    populateAlbumPhotos(row);
}

void VidSlideOrientReviewPage::slotPhotoSelected(int row)
{
    if (row < 0 || row >= d->thumbGrid->count())
    {
        d->currentFile.clear();
        d->currentBaseImg = QImage();
        d->previewLabel->setPixmap(QPixmap());
        d->previewLabel->setText(i18n("Select a photo to preview"));
        d->orientInfoLabel->clear();
        d->rotLeftBtn->setEnabled(false);
        d->rotRightBtn->setEnabled(false);
        d->rot180Btn->setEnabled(false);
        d->rotResetBtn->setEnabled(false);
        return;
    }

    const QString path = d->thumbGrid->item(row)->data(Qt::UserRole).toString();
    d->rotLeftBtn->setEnabled(true);
    d->rotRightBtn->setEnabled(true);
    d->rot180Btn->setEnabled(true);
    d->rotResetBtn->setEnabled(true);

    if (d->currentFile != path || d->currentBaseImg.isNull())
    {
        d->currentBaseImg = loadBaseImage(path, 640);
        d->currentFile    = path;
    }

    bool isManual    = false;
    const int angle  = resolveEffectiveAngle(path, d->settings, d->autoOrientCache, d->currentBaseImg, &isManual);
    d->currentAngle  = angle;
    const QImage shown = rotateByAngle(d->currentBaseImg, angle);

    const QSize targetSz = d->previewLabel->size().expandedTo(QSize(220, 180));
    d->previewLabel->setPixmap(QPixmap::fromImage(shown).scaled(targetSz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    d->orientInfoLabel->setText(isManual
        ? i18n("Manual orientation: %1° (Shift+Arrows)", angle)
        : i18n("Auto-orient: %1° (Shift+Arrows)", angle));
}

void VidSlideOrientReviewPage::setManualRotationAngle(int targetAngle)
{
    const int row = d->thumbGrid->currentRow();

    if (d->currentFile.isEmpty() || d->currentBaseImg.isNull() || !d->settings || row < 0)
    {
        return;
    }

    const int nextAngle = ((targetAngle % 360) + 360) % 360;
    d->settings->saveOrientation(d->currentFile, nextAngle, true);
    AutoOrient::learnFromManualCorrection(d->currentBaseImg, nextAngle);

    // Refresh current photo immediately
    const QImage thumb = rotateByAngle(loadBaseImage(d->currentFile, 192), nextAngle);
    d->thumbGrid->item(row)->setIcon(QIcon(QPixmap::fromImage(thumb)));
    slotPhotoSelected(row);

    // Apply learned AutoOrient rule to non-manual photos without touching manual overrides (no ping-pong)
    refreshNonManualThumbnails();
}

void VidSlideOrientReviewPage::applyManualRotationDelta(int deltaDeg)
{
    setManualRotationAngle(d->currentAngle + deltaDeg);
}

void VidSlideOrientReviewPage::refreshNonManualThumbnails()
{
    d->autoOrientCache.clear();

    if (d->settings)
    {
        d->settings->autoOrientations.clear();
    }

    d->thumbGrid->setUpdatesEnabled(false);

    for (int i = 0; i < d->thumbGrid->count(); ++i)
    {
        QListWidgetItem* const item = d->thumbGrid->item(i);
        const QString path          = item ? item->data(Qt::UserRole).toString() : QString();
        bool isManual               = false;

        if (path.isEmpty() || (d->settings && (d->settings->savedOrientationFor(path, &isManual) >= 0) && isManual))
        {
            continue;
        }

        const QImage baseThumb = loadBaseImage(path, 192);
        const int angle        = resolveEffectiveAngle(path, d->settings, d->autoOrientCache, baseThumb);
        item->setIcon(QIcon(QPixmap::fromImage(rotateByAngle(baseThumb, angle))));
    }

    d->thumbGrid->setUpdatesEnabled(true);
}

bool VidSlideOrientReviewPage::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == d->thumbGrid && event &&
        (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride))
    {
        QKeyEvent* const ke = static_cast<QKeyEvent*>(event);
        const bool hasShift = (ke->modifiers() & Qt::ShiftModifier) != 0;

        if (hasShift)
        {
            const int key = ke->key();

            if (key == Qt::Key_Up || key == Qt::Key_Right ||
                key == Qt::Key_Down || key == Qt::Key_Left)
            {
                if (event->type() == QEvent::ShortcutOverride)
                {
                    event->accept();
                }
                else
                {
                    switch (key)
                    {
                        case Qt::Key_Up:    setManualRotationAngle(0); break;
                        case Qt::Key_Right: slotRotateRight();         break;
                        case Qt::Key_Down:  slotRotate180();           break;
                        case Qt::Key_Left:  slotRotateLeft();          break;
                        default: break;
                    }
                }

                return true;
            }
        }
    }

    return DWizardPage::eventFilter(obj, event);
}

void VidSlideOrientReviewPage::slotRotateLeft()
{
    applyManualRotationDelta(270);
}

void VidSlideOrientReviewPage::slotRotateRight()
{
    applyManualRotationDelta(90);
}

void VidSlideOrientReviewPage::slotRotate180()
{
    applyManualRotationDelta(180);
}

void VidSlideOrientReviewPage::slotResetOrient()
{
    const int row = d->thumbGrid->currentRow();

    if (!d->currentFile.isEmpty() && d->settings && row >= 0)
    {
        d->settings->clearManualOrientation(d->currentFile);
        d->autoOrientCache.remove(d->currentFile);
        const QImage baseThumb = loadBaseImage(d->currentFile, 192);
        const int angle        = resolveEffectiveAngle(d->currentFile, d->settings, d->autoOrientCache, baseThumb);
        d->thumbGrid->item(row)->setIcon(QIcon(QPixmap::fromImage(rotateByAngle(baseThumb, angle))));
        slotPhotoSelected(row);
    }
}

void VidSlideOrientReviewPage::slotConfirmCurrentAlbum()
{
    const int row = d->albumList->currentRow();

    if (row < 0 || row >= d->albumOrder.size())
    {
        return;
    }

    d->confirmedAlbums.insert(d->albumOrder.at(row));
    updateAlbumItemLabel(row);

    for (int i = 0; i < d->albumOrder.size(); ++i)
    {
        const int nextRow = (row + 1 + i) % d->albumOrder.size();

        if (!d->confirmedAlbums.contains(d->albumOrder.at(nextRow)))
        {
            d->albumList->setCurrentRow(nextRow);
            break;
        }
    }

    Q_EMIT completeChanged();
}

void VidSlideOrientReviewPage::slotConfirmAllAlbums()
{
    for (int i = 0; i < d->albumOrder.size(); ++i)
    {
        d->confirmedAlbums.insert(d->albumOrder.at(i));
        updateAlbumItemLabel(i);
    }

    Q_EMIT completeChanged();
}

bool VidSlideOrientReviewPage::validatePage()
{
    return isComplete();
}

bool VidSlideOrientReviewPage::isComplete() const
{
    return (d->albumOrder.isEmpty() || d->confirmedAlbums.size() >= d->albumOrder.size());
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslideorientreviewpage.cpp"
