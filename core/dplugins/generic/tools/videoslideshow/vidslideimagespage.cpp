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

#include "vidslideimagespage.h"

// Qt includes

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "vidslidewizard.h"
#include "ditemslist.h"
#include "dlayoutbox.h"

namespace DigikamGenericVideoSlideShowPlugin
{

class Q_DECL_HIDDEN VidSlideImagesPage::Private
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

    DItemsList*       imageList      = nullptr;
    QPushButton*      moveAlbumUpBtn = nullptr;
    QPushButton*      moveAlbumDnBtn = nullptr;
    bool              orderAdjusted  = false;
    VidSlideWizard*   wizard         = nullptr;
    VidSlideSettings* settings       = nullptr;
};

VidSlideImagesPage::VidSlideImagesPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d          (new Private(dialog))
{
    setObjectName(QLatin1String("ImagesSelectorPage"));

    QWidget* const container = new QWidget(this);
    QVBoxLayout* const vbox  = new QVBoxLayout(container);
    vbox->setContentsMargins(0, 4, 0, 0);
    vbox->setSpacing(6);

    QLabel* const desc = new QLabel(container);
    desc->setWordWrap(true);
    desc->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    desc->setText(i18n("<p>This view list all items to include on video stream.</p>"
                       "<p>The first one is on top of the list, the last one</p>"
                       "<p>on the bottom. You can adjust the order of each item.</p>"));

    d->imageList       = new DItemsList(container);
    d->imageList->setObjectName(QLatin1String("VideoSlideshow ImagesList"));
    d->imageList->setControlButtonsPlacement(DItemsList::ControlButtonsBelow);
    d->imageList->listView()->setDragDropMode(QAbstractItemView::InternalMove);
    d->imageList->listView()->setSelectionMode(QAbstractItemView::ExtendedSelection);

    QHBoxLayout* const albumOrderRow = new QHBoxLayout;
    d->moveAlbumUpBtn = new QPushButton(i18n("Move Album Up"), container);
    d->moveAlbumDnBtn = new QPushButton(i18n("Move Album Down"), container);
    d->moveAlbumUpBtn->setToolTip(i18n("Move the entire album/directory of the selected item up in the list."));
    d->moveAlbumDnBtn->setToolTip(i18n("Move the entire album/directory of the selected item down in the list."));
    albumOrderRow->addStretch(10);
    albumOrderRow->addWidget(d->moveAlbumUpBtn);
    albumOrderRow->addWidget(d->moveAlbumDnBtn);

    vbox->addWidget(desc, 0);
    vbox->addWidget(d->imageList, 10);
    vbox->addLayout(albumOrderRow, 0);

    setPageWidget(container);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("view-list-details")));

    connect(d->imageList, SIGNAL(signalImageListChanged()),
            this, SIGNAL(completeChanged()));
    connect(d->imageList, SIGNAL(signalMoveUpItem()),
            this, SLOT(slotOrderChanged()));
    connect(d->imageList, SIGNAL(signalMoveDownItem()),
            this, SLOT(slotOrderChanged()));
    connect(d->imageList->listView()->model(), &QAbstractItemModel::rowsMoved,
            this, &VidSlideImagesPage::slotOrderChanged);
    connect(d->moveAlbumUpBtn, &QPushButton::clicked,
            this, &VidSlideImagesPage::slotMoveAlbumUp);
    connect(d->moveAlbumDnBtn, &QPushButton::clicked,
            this, &VidSlideImagesPage::slotMoveAlbumDown);
}

VidSlideImagesPage::~VidSlideImagesPage()
{
    delete d;
}

void VidSlideImagesPage::setItemsList(const QList<QUrl>& urls)
{
    d->imageList->slotAddImages(urls);
}

void VidSlideImagesPage::initializePage()
{
    d->orderAdjusted = false;
    d->imageList->setIface(d->settings->iface);
    d->imageList->listView()->clear();

    if (d->wizard->settings()->selMode == VidSlideSettings::IMAGES)
    {
        d->imageList->loadImagesFromCurrentSelection();
    }
    else
    {
        setItemsList(d->wizard->settings()->inputImages);
    }
}

void VidSlideImagesPage::slotOrderChanged()
{
    d->orderAdjusted = true;
}

void VidSlideImagesPage::slotMoveAlbumUp()
{
    moveSelectedAlbum(-1);
}

void VidSlideImagesPage::slotMoveAlbumDown()
{
    moveSelectedAlbum(1);
}

void VidSlideImagesPage::moveSelectedAlbum(int direction)
{
    const QList<QUrl> urls = d->imageList->imageUrls();

    if (urls.isEmpty() || !d->settings)
    {
        return;
    }

    const int curRow = d->imageList->listView()->currentIndex().row();

    if (curRow < 0 || curRow >= urls.size())
    {
        return;
    }

    const QString rootDir = d->settings->detectRootDirectory();
    auto albumKeyOf = [&](const QUrl& u) -> QString
    {
        QString sub = d->settings->subdirectoryForUrl(u, rootDir);

        if (sub.isEmpty())
        {
            sub = QFileInfo(u.toLocalFile()).dir().dirName();
        }

        return sub;
    };

    QStringList albumOrder;
    QHash<QString, QList<QUrl>> grouped;

    for (const QUrl& u : urls)
    {
        const QString key = albumKeyOf(u);

        if (!grouped.contains(key))
        {
            albumOrder.append(key);
        }

        grouped[key].append(u);
    }

    const QString targetKey = albumKeyOf(urls.at(curRow));
    const int idx           = albumOrder.indexOf(targetKey);
    const int nextIdx       = idx + direction;

    if (idx < 0 || nextIdx < 0 || nextIdx >= albumOrder.size())
    {
        return;
    }

    albumOrder.swapItemsAt(idx, nextIdx);

    QList<QUrl> reordered;
    reordered.reserve(urls.size());
    int newFocusRow = 0;

    for (const QString& key : std::as_const(albumOrder))
    {
        if (key == targetKey)
        {
            newFocusRow = reordered.size();
        }

        reordered.append(grouped.value(key));
    }

    d->imageList->listView()->clear();
    d->imageList->slotAddImages(reordered);

    if (newFocusRow >= 0 && newFocusRow < d->imageList->listView()->model()->rowCount())
    {
        const QModelIndex mi = d->imageList->listView()->model()->index(newFocusRow, 0);
        d->imageList->listView()->setCurrentIndex(mi);
        d->imageList->listView()->scrollTo(mi);
    }

    d->orderAdjusted = true;
}

bool VidSlideImagesPage::validatePage()
{
    if (d->imageList->imageUrls().isEmpty())
    {
        return false;
    }

    d->wizard->settings()->inputImages = d->imageList->imageUrls();

    if (d->orderAdjusted)
    {
        d->wizard->settings()->preserveCustomItemOrder = true;
        const QString rootDir = d->wizard->settings()->detectRootDirectory();
        QStringList newSubOrder;
        QSet<QString> seen;

        for (const QUrl& url : std::as_const(d->wizard->settings()->inputImages))
        {
            const QString sub = d->wizard->settings()->subdirectoryForUrl(url, rootDir);

            if (!sub.isEmpty() && !seen.contains(sub))
            {
                seen.insert(sub);
                newSubOrder.append(sub);
            }
        }

        d->wizard->settings()->subdirOrder = newSubOrder;
    }

    return true;
}

bool VidSlideImagesPage::isComplete() const
{
    return (!d->imageList->imageUrls().isEmpty());
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslideimagespage.cpp"
