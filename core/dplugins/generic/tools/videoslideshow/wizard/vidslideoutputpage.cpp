/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2017-05-25
 * Description : a tool to generate video slideshow from images.
 *
 * Copyright (C) 2017-2019 by Gilles Caulier <caulier dot gilles at gmail dot com>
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

#include "vidslideoutputpage.h"

// Qt includes

#include <QCheckBox>
#include <QDir>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QUrl>
#include <QWidget>
#include <QApplication>
#include <QStyle>
#include <QComboBox>
#include <QGridLayout>

// KDE includes

#include <klocalizedstring.h>

// QtAv includes

#include <QtAV/AVMuxer.h>    // krazy:exclude=includes

// Local includes

#include "vidslidewizard.h"
#include "vidslidematerialcache.h"
#include "dfileselector.h"
#include "filesaveconflictbox.h"

using namespace QtAV;

namespace DigikamGenericVideoSlideShowPlugin
{

class Q_DECL_HIDDEN VidSlideOutputPage::Private
{
public:

    explicit Private(QWizard* const dialog)
      : destUrl(nullptr),
        conflictBox(nullptr),
        playerVal(nullptr),
        formatVal(nullptr),
        cacheCheck(nullptr),
        cacheList(nullptr),
        keepAllBtn(nullptr),
        discardAllBtn(nullptr),
        wizard(nullptr),
        settings(nullptr)
    {
        wizard = dynamic_cast<VidSlideWizard*>(dialog);

        if (wizard)
        {
            settings = wizard->settings();
        }
    }

    DFileSelector*       destUrl;
    FileSaveConflictBox* conflictBox;
    QComboBox*           playerVal;
    QComboBox*           formatVal;
    QCheckBox*           cacheCheck;
    QListWidget*         cacheList;
    QPushButton*         keepAllBtn;
    QPushButton*         discardAllBtn;
    VidSlideWizard*      wizard;
    VidSlideSettings*    settings;
};

VidSlideOutputPage::VidSlideOutputPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d(new Private(dialog))
{
    setObjectName(QLatin1String("OutputPage"));

    QWidget* const main       = new QWidget(this);

    // --------------------

    QLabel* const formatLabel = new QLabel(main);
    formatLabel->setWordWrap(false);
    formatLabel->setText(i18n("Media Container Format:"));
    d->formatVal              = new QComboBox(main);
    d->formatVal->setEditable(false);

    QMap<VidSlideSettings::VidFormat, QString> map                = VidSlideSettings::videoFormatNames();
    QMap<VidSlideSettings::VidFormat, QString>::const_iterator it = map.constBegin();

    while (it != map.constEnd())
    {
        d->formatVal->addItem(it.value(), (int)it.key());

        // Disable format entry if QtAV/ffmpeg format is not available.

        VidSlideSettings tmp;
        tmp.vFormat = (VidSlideSettings::VidFormat)it.key();

        if (!AVMuxer::supportedExtensions().contains(tmp.videoFormat()))
            d->formatVal->setItemData((int)it.key(), false, Qt::UserRole-1);

        ++it;
    }

    formatLabel->setBuddy(d->formatVal);

    // --------------------

    QLabel* const fileLabel = new QLabel(main);
    fileLabel->setWordWrap(false);
    fileLabel->setText(i18n("Destination Folder:"));

    d->destUrl              = new DFileSelector(main);
    d->destUrl->setFileDlgMode(QFileDialog::Directory);
    d->destUrl->setFileDlgOptions(QFileDialog::ShowDirsOnly);
    d->destUrl->setFileDlgTitle(i18n("Destination Folder"));
    d->destUrl->lineEdit()->setPlaceholderText(i18n("Output Destination Path"));
    fileLabel->setBuddy(d->destUrl);

    // --------------------

    QLabel* const outputLbl = new QLabel(main);
    outputLbl->setText(i18n("The video output file name will be generated automatically."));
    d->conflictBox          = new FileSaveConflictBox(main);

    // --------------------

    QLabel* const playerLabel = new QLabel(main);
    playerLabel->setWordWrap(false);
    playerLabel->setText(i18n("Open in Player:"));
    d->playerVal              = new QComboBox(main);
    d->playerVal->setEditable(false);

    QMap<VidSlideSettings::VidPlayer, QString> map2                = VidSlideSettings::videoPlayerNames();
    QMap<VidSlideSettings::VidPlayer, QString>::const_iterator it2 = map2.constBegin();

    while (it2 != map2.constEnd())
    {
        d->playerVal->addItem(it2.value(), (int)it2.key());
        ++it2;
    }

    playerLabel->setBuddy(d->playerVal);

    // --------------------

    QGroupBox* const cacheGrp = new QGroupBox(i18n("Transcoded Material Cache"), main);
    d->cacheCheck             = new QCheckBox(i18n("Preserve transcoded photos and video clips to speed up regeneration"), cacheGrp);
    d->cacheList              = new QListWidget(cacheGrp);
    d->cacheList->setMaximumHeight(130);
    d->keepAllBtn             = new QPushButton(i18n("Keep All"), cacheGrp);
    d->discardAllBtn          = new QPushButton(i18n("Discard All"), cacheGrp);

    QHBoxLayout* const btnLayout = new QHBoxLayout;
    btnLayout->addWidget(d->keepAllBtn);
    btnLayout->addWidget(d->discardAllBtn);
    btnLayout->addStretch(10);

    QGridLayout* const cacheGrid = new QGridLayout(cacheGrp);
    cacheGrid->setSpacing(QApplication::style()->pixelMetric(QStyle::PM_DefaultLayoutSpacing));
    cacheGrid->addWidget(d->cacheCheck, 0, 0, 1, 1);
    cacheGrid->addWidget(d->cacheList,  1, 0, 1, 1);
    cacheGrid->addLayout(btnLayout,     2, 0, 1, 1);

    // --------------------

    QGridLayout* const grid = new QGridLayout(main);
    grid->setSpacing(QApplication::style()->pixelMetric(QStyle::PM_DefaultLayoutSpacing));
    grid->addWidget(formatLabel,     0, 0, 1, 1);
    grid->addWidget(d->formatVal,    0, 1, 1, 1);
    grid->addWidget(fileLabel,       1, 0, 1, 1);
    grid->addWidget(d->destUrl,      1, 1, 1, 1);
    grid->addWidget(outputLbl,       2, 0, 1, 2);
    grid->addWidget(d->conflictBox,  3, 0, 1, 2);
    grid->addWidget(playerLabel,     4, 0, 1, 1);
    grid->addWidget(d->playerVal,    4, 1, 1, 1);
    grid->addWidget(cacheGrp,        5, 0, 1, 2);
    grid->setRowStretch(6, 10);

    setPageWidget(main);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("folder-video")));

    connect(d->destUrl->lineEdit(), SIGNAL(textEdited(QString)),
            this, SIGNAL(completeChanged()));

    connect(d->destUrl, SIGNAL(signalUrlSelected(QUrl)),
            this, SIGNAL(completeChanged()));

    connect(d->destUrl, SIGNAL(signalUrlSelected(QUrl)),
            this, SLOT(slotRefreshCacheList()));

    connect(d->cacheCheck, SIGNAL(toggled(bool)),
            d->cacheList, SLOT(setEnabled(bool)));

    connect(d->cacheCheck, SIGNAL(toggled(bool)),
            d->keepAllBtn, SLOT(setEnabled(bool)));

    connect(d->cacheCheck, SIGNAL(toggled(bool)),
            d->discardAllBtn, SLOT(setEnabled(bool)));

    connect(d->keepAllBtn, SIGNAL(clicked()),
            this, SLOT(slotKeepAllMaterials()));

    connect(d->discardAllBtn, SIGNAL(clicked()),
            this, SLOT(slotDiscardAllMaterials()));
}

VidSlideOutputPage::~VidSlideOutputPage()
{
    delete d;
}

void VidSlideOutputPage::slotRefreshCacheList()
{
    d->cacheList->clear();

    const QString outDir = d->destUrl->fileDlgPath();

    if (outDir.isEmpty())
    {
        return;
    }

    VidSlideMaterialCache cache(QDir(outDir).filePath(QLatin1String(".vidslide_cache")));
    cache.loadManifest();

    const QList<VidSlideMaterialCache::MaterialEntry> entries = cache.entries();

    for (const VidSlideMaterialCache::MaterialEntry& entry : entries)
    {
        const QString sizeStr = QString::number(qMax<qint64>(1, entry.cachedBytes / 1024)) + QLatin1String(" KB");
        const QString text    = QString::fromLatin1("[%1] %2 (%3x%4, %5)")
                                    .arg(entry.kind)
                                    .arg(entry.label)
                                    .arg(entry.width)
                                    .arg(entry.height)
                                    .arg(sizeStr);

        QListWidgetItem* const item = new QListWidgetItem(text, d->cacheList);
        item->setData(Qt::UserRole, entry.key);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);

        const bool discarded = d->settings->discardedMaterials.contains(entry.key);
        item->setCheckState(discarded ? Qt::Unchecked : Qt::Checked);
    }

    const bool hasItems = (d->cacheList->count() > 0);
    d->keepAllBtn->setEnabled(d->cacheCheck->isChecked() && hasItems);
    d->discardAllBtn->setEnabled(d->cacheCheck->isChecked() && hasItems);
}

void VidSlideOutputPage::slotKeepAllMaterials()
{
    for (int i = 0; i < d->cacheList->count(); ++i)
    {
        d->cacheList->item(i)->setCheckState(Qt::Checked);
    }
}

void VidSlideOutputPage::slotDiscardAllMaterials()
{
    for (int i = 0; i < d->cacheList->count(); ++i)
    {
        d->cacheList->item(i)->setCheckState(Qt::Unchecked);
    }
}

void VidSlideOutputPage::initializePage()
{
    d->formatVal->setCurrentIndex(d->settings->vFormat);
    d->destUrl->setFileDlgPath(d->settings->outputDir.toLocalFile());
    d->conflictBox->setConflictRule(d->settings->conflictRule);
    d->playerVal->setCurrentIndex(d->settings->outputPlayer);
    d->cacheCheck->setChecked(d->settings->enableMaterialCache);
    d->cacheList->setEnabled(d->settings->enableMaterialCache);
    slotRefreshCacheList();
}

bool VidSlideOutputPage::validatePage()
{
    if (d->destUrl->fileDlgPath().isEmpty())
        return false;

    d->settings->vFormat             = (VidSlideSettings::VidFormat)d->formatVal->currentIndex();
    d->settings->outputDir           = QUrl::fromLocalFile(d->destUrl->fileDlgPath());
    d->settings->conflictRule        = d->conflictBox->conflictRule();
    d->settings->outputPlayer        = (VidSlideSettings::VidPlayer)d->playerVal->currentIndex();
    d->settings->enableMaterialCache = d->cacheCheck->isChecked();

    d->settings->discardedMaterials.clear();

    for (int i = 0; i < d->cacheList->count(); ++i)
    {
        QListWidgetItem* const item = d->cacheList->item(i);

        if (item->checkState() == Qt::Unchecked)
        {
            d->settings->discardedMaterials.append(item->data(Qt::UserRole).toString());
        }
    }

    return true;
}

bool VidSlideOutputPage::isComplete() const
{
    return (!d->destUrl->fileDlgPath().isEmpty());
}

} // namespace DigikamGenericVideoSlideShowPlugin
