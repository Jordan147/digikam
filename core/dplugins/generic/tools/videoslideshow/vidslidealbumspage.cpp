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

#include "vidslidealbumspage.h"

// Qt includes

#include <QAbstractItemModel>
#include <QHBoxLayout>
#include <QIcon>
#include <QPixmap>
#include <QPushButton>
#include <QTreeView>
#include <QVBoxLayout>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "vidslidewizard.h"

namespace DigikamGenericVideoSlideShowPlugin
{

class Q_DECL_HIDDEN VidSlideAlbumsPage::Private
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

    bool              albumSupport  = false;
    QWidget*          albumSelector = nullptr;
    VidSlideWizard*   wizard        = nullptr;
    VidSlideSettings* settings      = nullptr;
};

VidSlideAlbumsPage::VidSlideAlbumsPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d          (new Private(dialog))
{
    QWidget* const container = new QWidget(this);
    QVBoxLayout* const vbox  = new QVBoxLayout(container);
    vbox->setContentsMargins(QMargins());

    QPushButton* const selectSubBtn = new QPushButton(i18n("Select Sub-albums"), container);
    QPushButton* const clearSubBtn  = new QPushButton(i18n("Clear Sub-albums"), container);

    QHBoxLayout* const btnRow = new QHBoxLayout;
    btnRow->addWidget(selectSubBtn);
    btnRow->addWidget(clearSubBtn);
    btnRow->addStretch(10);

    vbox->addLayout(btnRow);

    if (d->settings && d->settings->iface)
    {
        d->albumSelector = d->settings->iface->albumChooser(container);

        connect(d->settings->iface, SIGNAL(signalAlbumChooserSelectionChanged()),
                this, SIGNAL(completeChanged()));
    }
    else
    {
        d->albumSelector = new QWidget(container);
    }

    vbox->addWidget(d->albumSelector, 10);

    connect(selectSubBtn, SIGNAL(clicked()),
            this, SLOT(slotSelectSubAlbums()));

    connect(clearSubBtn, SIGNAL(clicked()),
            this, SLOT(slotClearSubAlbums()));

    setPageWidget(container);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("folder-pictures")));
}

VidSlideAlbumsPage::~VidSlideAlbumsPage()
{
    delete d;
}

bool VidSlideAlbumsPage::validatePage()
{
    if (d->settings && d->wizard)
    {
        if (!d->settings->iface)
        {
            return false;
        }

        if (d->settings->iface->albumChooserItems().isEmpty())
        {
            return false;
        }

        d->wizard->settings()->inputImages.clear();

        // update image list with album contents.

        const auto urls = d->settings->iface->albumsItems(d->settings->iface->albumChooserItems());

        for (const QUrl& url : urls)
        {
            d->wizard->settings()->inputImages << url;
        }

        return true;
    }

    return false;
}

bool VidSlideAlbumsPage::isComplete() const
{
    if (d->settings && d->settings->iface)
    {
        return (!d->settings->iface->albumChooserItems().isEmpty());
    }

    return false;
}

namespace
{

void setCheckStateRecursive(QAbstractItemModel* const model,
                            const QModelIndex& parent,
                            Qt::CheckState state)
{
    if (!model)
    {
        return;
    }

    if (parent.isValid() && (model->flags(parent) & Qt::ItemIsUserCheckable))
    {
        model->setData(parent, state, Qt::CheckStateRole);
    }

    const int rows = model->rowCount(parent);

    for (int r = 0; r < rows; ++r)
    {
        const QModelIndex child = model->index(r, 0, parent);
        setCheckStateRecursive(model, child, state);
    }
}

void applyCheckStateToSelectedBranch(QWidget* const selector, Qt::CheckState state)
{
    if (!selector)
    {
        return;
    }

    const QList<QTreeView*> views = selector->findChildren<QTreeView*>();

    for (QTreeView* const view : views)
    {
        if (!view || !view->isVisible() || !view->model())
        {
            continue;
        }

        const QModelIndexList selected = view->selectionModel()
                                         ? view->selectionModel()->selectedIndexes()
                                         : QModelIndexList();

        if (!selected.isEmpty())
        {
            for (const QModelIndex& idx : selected)
            {
                if (idx.column() == 0)
                {
                    setCheckStateRecursive(view->model(), idx, state);
                }
            }
        }
        else if (view->currentIndex().isValid())
        {
            setCheckStateRecursive(view->model(),
                                   view->currentIndex().siblingAtColumn(0),
                                   state);
        }
        else
        {
            setCheckStateRecursive(view->model(), QModelIndex(), state);
        }
    }
}

} // anonymous namespace

void VidSlideAlbumsPage::slotSelectSubAlbums()
{
    applyCheckStateToSelectedBranch(d->albumSelector, Qt::Checked);
    Q_EMIT completeChanged();
}

void VidSlideAlbumsPage::slotClearSubAlbums()
{
    applyCheckStateToSelectedBranch(d->albumSelector, Qt::Unchecked);
    Q_EMIT completeChanged();
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslidealbumspage.cpp"
