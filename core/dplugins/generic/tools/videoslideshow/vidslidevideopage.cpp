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

#include "vidslidevideopage.h"

// Qt includes

#include <QIcon>
#include <QLabel>
#include <QSpinBox>
#include <QUrl>
#include <QWidget>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QTreeWidget>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "digikam_globals.h"
#include "vidslidewizard.h"
#include "transitionpreview.h"
#include "effectpreview.h"
#include "digikam_debug.h"

namespace DigikamGenericVideoSlideShowPlugin
{

class Q_DECL_HIDDEN VidSlideVideoPage::Private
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

    QSpinBox*          framesVal    = nullptr;
    QComboBox*         typeVal      = nullptr;
    QComboBox*         bitrateVal   = nullptr;
    QComboBox*         stdVal       = nullptr;
    QComboBox*         codecVal     = nullptr;
    QComboBox*         transVal     = nullptr;
    QPushButton*       autoImportTransBtn = nullptr;
    QComboBox*         effVal             = nullptr;
    QPushButton*       autoImportEffBtn   = nullptr;
    QCheckBox*         prologueCheck   = nullptr;
    QLineEdit*         prologueEdit    = nullptr;
    QCheckBox*         epilogueCheck   = nullptr;
    QLineEdit*         epilogueEdit    = nullptr;
    QCheckBox*         videoClipsCheck  = nullptr;
    QSpinBox*          videoClipsSpin   = nullptr;
    QDoubleSpinBox*    videoClipSecSpin = nullptr;
    QCheckBox*         autoOrientCheck  = nullptr;
    QCheckBox*         autoEnhanceCheck = nullptr;
    QCheckBox*         subdirPrefCheck  = nullptr;
    QTreeWidget*       subdirTree       = nullptr;
    QPushButton*       selectAllSubBtn  = nullptr;
    QPushButton*       clearAllSubBtn   = nullptr;
    bool               subdirOrderChanged = false;
    QLabel*            duration         = nullptr;
    VidSlideWizard*    wizard       = nullptr;
    VidSlideSettings*  settings     = nullptr;
    TransitionPreview* transPreview = nullptr;
    EffectPreview*     effPreview   = nullptr;
};

VidSlideVideoPage::VidSlideVideoPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d          (new Private(dialog))
{
    setObjectName(QLatin1String("VideoPage"));

    QWidget* const main       = new QWidget(this);

    // --------------------

    QLabel* const framesLabel = new QLabel(main);
    framesLabel->setWordWrap(false);
    framesLabel->setText(i18n("Number of Frames by Image:"));
    d->framesVal              = new QSpinBox(main);
    d->framesVal->setRange(1, 15000);
    d->framesVal->setToolTip(i18n("This value repeat one image in the sequence.\nWhile creating timelapse; it is usual to use 1.\n"
                                  "Typically, the number of frames will determine\nthe time to show the same frame in the video.\n"
                                  "The result will depend of the number of frames\nper second used to encode the media."));
    framesLabel->setBuddy(d->framesVal);

    // --------------------

    QLabel* const stdLabel = new QLabel(main);
    stdLabel->setWordWrap(false);
    stdLabel->setText(i18n("Video Standard:"));
    d->stdVal              = new QComboBox(main);
    d->stdVal->setEditable(false);

    QMap<VidSlideSettings::VidStd, QString> map3                = VidSlideSettings::videoStdNames();
    QMap<VidSlideSettings::VidStd, QString>::const_iterator it3 = map3.constBegin();

    while (it3 != map3.constEnd())
    {
        d->stdVal->addItem(it3.value(), (int)it3.key());
        ++it3;
    }

    stdLabel->setBuddy(d->stdVal);

    // --------------------

    QLabel* const typeLabel = new QLabel(main);
    typeLabel->setWordWrap(false);
    typeLabel->setText(i18n("Video Type:"));
    d->typeVal              = new QComboBox(main);
    d->typeVal->setEditable(false);

    QMap<VidSlideSettings::VidType, QString> map                = VidSlideSettings::videoTypeNames();
    QMap<VidSlideSettings::VidType, QString>::const_iterator it = map.constBegin();

    while (it != map.constEnd())
    {
        if (VidSlideSettings::isVideoTVFormat(it.key()))
        {
            d->typeVal->addItem(it.value(), (int)it.key());
        }

        ++it;
    }

    typeLabel->setBuddy(d->typeVal);

    // --------------------

    QLabel* const bitrateLabel = new QLabel(main);
    bitrateLabel->setWordWrap(false);
    bitrateLabel->setText(i18n("Video Bit Rate:"));
    d->bitrateVal              = new QComboBox(main);
    d->bitrateVal->setEditable(false);

    QMap<VidSlideSettings::VidBitRate, QString> map2                = VidSlideSettings::videoBitRateNames();
    QMap<VidSlideSettings::VidBitRate, QString>::const_iterator it2 = map2.constBegin();

    while (it2 != map2.constEnd())
    {
        d->bitrateVal->addItem(it2.value(), (int)it2.key());
        ++it2;
    }

    bitrateLabel->setBuddy(d->bitrateVal);

    // --------------------

    QLabel* const codecLabel = new QLabel(main);
    codecLabel->setWordWrap(false);
    codecLabel->setText(i18n("Video Codec:"));
    d->codecVal              = new QComboBox(main);
    d->codecVal->setToolTip(i18n("This control allows to choose the codec used to encode the video stream."
                                 "The entries in this list are populated corresponding to the codec supported by FFMpeg."));
    d->codecVal->setEditable(false);
    codecLabel->setBuddy(d->codecVal);

    // --------------------

    QGroupBox* const effGrp = new QGroupBox(i18n("Effect While Displaying Images"), main);
    QLabel* const effLabel  = new QLabel(effGrp);
    effLabel->setWordWrap(false);
    effLabel->setText(i18n("Type:"));
    d->effVal               = new QComboBox(effGrp);
    d->effVal->setEditable(false);
    effLabel->setBuddy(d->effVal);

    d->autoImportEffBtn     = new QPushButton(i18n("Auto-Import"), effGrp);
    d->autoImportEffBtn->setToolTip(i18n("Automatically discover and import system FFmpeg video filters and external effect_plugins/*.json packages."));

    populateEffects();

    QLabel* const effNote  = new QLabel(effGrp);
    effNote->setWordWrap(true);
    effNote->setText(i18n("<i>An effect is an visual panning or zooming applied while an image "
                          "is displayed. The effect duration will follow the number of frames used "
                          "to render the image on video stream. For a timelapse, let this setting to None.</i>"));

    d->effPreview              = new EffectPreview(effGrp);
    QGridLayout* const effGrid = new QGridLayout(effGrp);
    effGrid->setSpacing(layoutSpacing());
    effGrid->addWidget(effLabel,            0, 0, 1, 1);
    effGrid->addWidget(d->effVal,           0, 1, 1, 1);
    effGrid->addWidget(d->autoImportEffBtn, 0, 2, 1, 1);
    effGrid->addWidget(effNote,             1, 0, 1, 3);
    effGrid->addWidget(d->effPreview,       0, 3, 2, 1);
    effGrid->setColumnStretch(1, 10);
    effGrid->setRowStretch(1, 10);

    // --------------------

    QGroupBox* const transGrp = new QGroupBox(i18n("Transition Between Images"), main);
    QLabel* const transLabel  = new QLabel(transGrp);
    transLabel->setWordWrap(false);
    transLabel->setText(i18n("Type:"));
    d->transVal               = new QComboBox(transGrp);
    d->transVal->setEditable(false);
    transLabel->setBuddy(d->transVal);

    d->autoImportTransBtn     = new QPushButton(i18n("Auto-Import"), transGrp);
    d->autoImportTransBtn->setToolTip(i18n("Automatically discover and import system FFmpeg xfade transitions and external transition_plugins/*.json packages."));

    populateTransitions();

    QLabel* const transNote  = new QLabel(transGrp);
    transNote->setWordWrap(true);
    transNote->setText(i18n("<i>A transition is an visual effect applied between two images. "
                            "For some effects, the duration can depend of random values and "
                            "can change while the slideshow. For a timelapse, let this setting to None.</i>"));

    d->transPreview              = new TransitionPreview(transGrp);
    QGridLayout* const transGrid = new QGridLayout(transGrp);
    transGrid->setSpacing(layoutSpacing());

    transGrid->addWidget(transLabel,            0, 0, 1, 1);
    transGrid->addWidget(d->transVal,           0, 1, 1, 1);
    transGrid->addWidget(d->autoImportTransBtn, 0, 2, 1, 1);
    transGrid->addWidget(transNote,             1, 0, 1, 3);
    transGrid->addWidget(d->transPreview,       0, 3, 2, 1);
    transGrid->setColumnStretch(1, 10);
    transGrid->setRowStretch(1, 10);

    // --------------------

    d->duration     = new QLabel(main);

    // --------------------

    QGridLayout* const grid = new QGridLayout(main);
    grid->setSpacing(layoutSpacing());

    grid->addWidget(framesLabel,     0, 0, 1, 1);
    grid->addWidget(d->framesVal,    0, 1, 1, 1);
    grid->addWidget(stdLabel,        1, 0, 1, 1);
    grid->addWidget(d->stdVal,       1, 1, 1, 1);
    grid->addWidget(typeLabel,       2, 0, 1, 1);
    grid->addWidget(d->typeVal,      2, 1, 1, 1);
    grid->addWidget(bitrateLabel,    3, 0, 1, 1);
    grid->addWidget(d->bitrateVal,   3, 1, 1, 1);
    grid->addWidget(codecLabel,      4, 0, 1, 1);
    grid->addWidget(d->codecVal,     4, 1, 1, 1);
    // --------------------

    QGroupBox* const storyGrp  = new QGroupBox(i18n("Story Structure, Chapters && Video Clips"), main);
    d->prologueCheck           = new QCheckBox(i18n("Show top-level folder name as opening prologue:"), storyGrp);
    d->prologueEdit            = new QLineEdit(storyGrp);
    d->prologueEdit->setPlaceholderText(i18n("Opening prologue title"));

    d->epilogueCheck           = new QCheckBox(i18n("Show closing epilogue:"), storyGrp);
    d->epilogueEdit            = new QLineEdit(storyGrp);
    d->epilogueEdit->setPlaceholderText(i18n("Closing epilogue title (e.g. Thank You for Watching)"));

    d->videoClipsCheck         = new QCheckBox(i18n("Support videos: automatically clip story segments and play sequentially"), storyGrp);
    QLabel* const clipLbl      = new QLabel(i18n("Segments:"), storyGrp);
    d->videoClipsSpin          = new QSpinBox(storyGrp);
    d->videoClipsSpin->setRange(1, 10);
    d->videoClipsSpin->setValue(3);
    d->videoClipsSpin->setToolTip(i18n("Number of story segments automatically clipped from each video (default: 3)."));
    clipLbl->setBuddy(d->videoClipsSpin);

    QLabel* const secLbl       = new QLabel(i18n("Sec/segment:"), storyGrp);
    d->videoClipSecSpin        = new QDoubleSpinBox(storyGrp);
    d->videoClipSecSpin->setRange(0.5, 60.0);
    d->videoClipSecSpin->setSingleStep(0.5);
    d->videoClipSecSpin->setDecimals(1);
    d->videoClipSecSpin->setSuffix(i18n(" s"));
    d->videoClipSecSpin->setValue(3.0);
    d->videoClipSecSpin->setToolTip(i18n("Duration in seconds for each video story segment (default: 3.0 s)."));
    secLbl->setBuddy(d->videoClipSecSpin);

    QHBoxLayout* const clipRow = new QHBoxLayout;
    clipRow->addWidget(d->videoClipsCheck);
    clipRow->addStretch(10);
    clipRow->addWidget(clipLbl);
    clipRow->addWidget(d->videoClipsSpin);
    clipRow->addWidget(secLbl);
    clipRow->addWidget(d->videoClipSecSpin);

    d->autoOrientCheck         = new QCheckBox(i18n("Automatically upright-orient photos (people, sky, buildings, cars, trees, animals)"), storyGrp);
    d->autoEnhanceCheck        = new QCheckBox(i18n("Auto-enhance photo clarity, lighting and contrast"), storyGrp);

    d->subdirPrefCheck         = new QCheckBox(i18n("Insert chapter preface when switching subdirectories:"), storyGrp);
    d->selectAllSubBtn         = new QPushButton(i18n("Select All"), storyGrp);
    d->clearAllSubBtn          = new QPushButton(i18n("Clear All"), storyGrp);

    QHBoxLayout* const subHdrRow = new QHBoxLayout;
    subHdrRow->addWidget(d->subdirPrefCheck);
    subHdrRow->addStretch(10);
    subHdrRow->addWidget(d->selectAllSubBtn);
    subHdrRow->addWidget(d->clearAllSubBtn);

    d->subdirTree              = new QTreeWidget(storyGrp);
    d->subdirTree->setHeaderLabels(QStringList() << i18n("Subdirectory (Check to insert)") << i18n("Preface Title (Double-click to edit)"));
    d->subdirTree->setRootIsDecorated(false);
    d->subdirTree->setMaximumHeight(110);
    d->subdirTree->setDragEnabled(true);
    d->subdirTree->viewport()->setAcceptDrops(true);
    d->subdirTree->setDragDropMode(QAbstractItemView::InternalMove);
    d->subdirTree->setDropIndicatorShown(true);
    d->subdirTree->setDefaultDropAction(Qt::MoveAction);
    d->subdirTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    d->subdirTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);

    QGridLayout* const storyGrid = new QGridLayout(storyGrp);
    storyGrid->setSpacing(QApplication::style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing));
    storyGrid->addWidget(d->prologueCheck,   0, 0, 1, 1);
    storyGrid->addWidget(d->prologueEdit,    0, 1, 1, 1);
    storyGrid->addWidget(d->epilogueCheck,   1, 0, 1, 1);
    storyGrid->addWidget(d->epilogueEdit,    1, 1, 1, 1);
    storyGrid->addLayout(clipRow,            2, 0, 1, 2);
    storyGrid->addWidget(d->autoOrientCheck,  3, 0, 1, 2);
    storyGrid->addWidget(d->autoEnhanceCheck, 4, 0, 1, 2);
    storyGrid->addLayout(subHdrRow,           5, 0, 1, 2);
    storyGrid->addWidget(d->subdirTree,       6, 0, 1, 2);

    connect(d->prologueCheck, SIGNAL(toggled(bool)),
            d->prologueEdit, SLOT(setEnabled(bool)));

    connect(d->epilogueCheck, SIGNAL(toggled(bool)),
            d->epilogueEdit, SLOT(setEnabled(bool)));

    connect(d->videoClipsCheck, SIGNAL(toggled(bool)),
            d->videoClipsSpin, SLOT(setEnabled(bool)));

    connect(d->videoClipsCheck, SIGNAL(toggled(bool)),
            clipLbl, SLOT(setEnabled(bool)));

    connect(d->videoClipsCheck, SIGNAL(toggled(bool)),
            d->videoClipSecSpin, SLOT(setEnabled(bool)));

    connect(d->videoClipsCheck, SIGNAL(toggled(bool)),
            secLbl, SLOT(setEnabled(bool)));

    connect(d->subdirPrefCheck, SIGNAL(toggled(bool)),
            d->subdirTree, SLOT(setEnabled(bool)));

    connect(d->subdirPrefCheck, SIGNAL(toggled(bool)),
            d->selectAllSubBtn, SLOT(setEnabled(bool)));

    connect(d->subdirPrefCheck, SIGNAL(toggled(bool)),
            d->clearAllSubBtn, SLOT(setEnabled(bool)));

    connect(d->subdirTree->model(), &QAbstractItemModel::rowsMoved,
            this, &VidSlideVideoPage::slotSubdirOrderChanged);

    connect(d->selectAllSubBtn, SIGNAL(clicked()),
            this, SLOT(slotSelectAllSubdirs()));

    connect(d->clearAllSubBtn, SIGNAL(clicked()),
            this, SLOT(slotClearAllSubdirs()));

    // --------------------

    grid->addWidget(storyGrp,        5, 0, 1, 2);
    grid->addWidget(effGrp,          6, 0, 1, 2);
    grid->addWidget(transGrp,        7, 0, 1, 2);
    grid->addWidget(d->duration,     8, 0, 1, 2);
    grid->setRowStretch(9, 10);

    QScrollArea* const scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(main);

    setPageWidget(scroll);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("video-mp4")));

    // --------------------

    connect(d->framesVal, SIGNAL(valueChanged(int)),
            this, SLOT(slotSlideDuration()));

    connect(d->stdVal, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotSlideDuration()));

    connect(d->transVal, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotTransitionChanged()));

    connect(d->autoImportTransBtn, &QPushButton::clicked,
            this, &VidSlideVideoPage::slotAutoImportTransitions);

    connect(d->effVal, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotEffectChanged()));

    connect(d->autoImportEffBtn, &QPushButton::clicked,
            this, &VidSlideVideoPage::slotAutoImportEffects);
}

VidSlideVideoPage::~VidSlideVideoPage()
{
    delete d;
}

void VidSlideVideoPage::populateTransitions()
{
    if (!d->transVal)
    {
        return;
    }

    const QVariant prevType = d->transVal->currentData(Qt::UserRole);
    const QString prevExt   = d->transVal->currentData(Qt::UserRole + 1).toString();

    const QSignalBlocker blocker(d->transVal);
    d->transVal->clear();

    const QMap<TransitionMngr::TransType, QString> map4 = TransitionMngr::transitionNames();

    for (auto it4 = map4.constBegin(); it4 != map4.constEnd(); ++it4)
    {
        d->transVal->addItem(it4.value(), (int)it4.key());
    }

    const QString ffmpegBin = d->settings
                                  ? VidSlideSettings::resolveWorkingFFmpegPath(d->settings->ffmpegPath)
                                  : QString();
    const QList<TransitionMngr::SystemTransitionInfo> sysList = TransitionMngr::discoverSystemTransitions(ffmpegBin);

    if (!sysList.isEmpty())
    {
        d->transVal->insertSeparator(d->transVal->count());

        for (const auto& info : sysList)
        {
            const int row = d->transVal->count();
            d->transVal->addItem(info.name, (int)TransitionMngr::External);
            d->transVal->setItemData(row, info.id, Qt::UserRole + 1);
        }
    }

    if (prevType.isValid())
    {
        if (prevType.toInt() == (int)TransitionMngr::External && !prevExt.isEmpty())
        {
            for (int i = 0; i < d->transVal->count(); ++i)
            {
                if (d->transVal->itemData(i, Qt::UserRole).toInt() == (int)TransitionMngr::External &&
                    d->transVal->itemData(i, Qt::UserRole + 1).toString() == prevExt)
                {
                    d->transVal->setCurrentIndex(i);
                    return;
                }
            }
        }
        else
        {
            const int idx = d->transVal->findData(prevType.toInt(), Qt::UserRole);

            if (idx >= 0)
            {
                d->transVal->setCurrentIndex(idx);
            }
        }
    }
}

void VidSlideVideoPage::slotAutoImportTransitions()
{
    populateTransitions();
    slotTransitionChanged();
}

void VidSlideVideoPage::slotTransitionChanged()
{
    d->transPreview->stopPreview();
    const QVariant dataVal = d->transVal->currentData(Qt::UserRole);

    if (!dataVal.isValid())
    {
        return;
    }

    const auto transType = (TransitionMngr::TransType)dataVal.toInt();

    if (transType == TransitionMngr::External)
    {
        const QString extId     = d->transVal->currentData(Qt::UserRole + 1).toString();
        const QString ffmpegBin = d->settings
                                      ? VidSlideSettings::resolveWorkingFFmpegPath(d->settings->ffmpegPath)
                                      : QString();
        d->transPreview->startExternalPreview(extId, ffmpegBin);
    }
    else
    {
        d->transPreview->startPreview(transType);
    }
}

void VidSlideVideoPage::populateEffects()
{
    if (!d->effVal)
    {
        return;
    }

    const QVariant prevType = d->effVal->currentData(Qt::UserRole);
    const QString prevExt   = d->effVal->currentData(Qt::UserRole + 1).toString();

    const QSignalBlocker blocker(d->effVal);
    d->effVal->clear();

    const QMap<EffectMngr::EffectType, QString> map6 = EffectMngr::effectNames();

    for (auto it6 = map6.constBegin(); it6 != map6.constEnd(); ++it6)
    {
        d->effVal->addItem(it6.value(), (int)it6.key());
    }

    const QString ffmpegBin = d->settings
                                  ? VidSlideSettings::resolveWorkingFFmpegPath(d->settings->ffmpegPath)
                                  : QString();
    const QList<EffectMngr::SystemEffectInfo> sysList = EffectMngr::discoverSystemEffects(ffmpegBin);

    if (!sysList.isEmpty())
    {
        d->effVal->insertSeparator(d->effVal->count());

        for (const auto& info : sysList)
        {
            const int row = d->effVal->count();
            d->effVal->addItem(info.name, (int)EffectMngr::External);
            d->effVal->setItemData(row, info.id, Qt::UserRole + 1);
        }
    }

    if (prevType.isValid())
    {
        if (prevType.toInt() == (int)EffectMngr::External && !prevExt.isEmpty())
        {
            for (int i = 0; i < d->effVal->count(); ++i)
            {
                if (d->effVal->itemData(i, Qt::UserRole).toInt() == (int)EffectMngr::External &&
                    d->effVal->itemData(i, Qt::UserRole + 1).toString() == prevExt)
                {
                    d->effVal->setCurrentIndex(i);
                    return;
                }
            }
        }
        else
        {
            const int idx = d->effVal->findData(prevType.toInt(), Qt::UserRole);

            if (idx >= 0)
            {
                d->effVal->setCurrentIndex(idx);
            }
        }
    }
}

void VidSlideVideoPage::slotAutoImportEffects()
{
    populateEffects();
    slotEffectChanged();
}

void VidSlideVideoPage::slotEffectChanged()
{
    d->effPreview->stopPreview();
    const QVariant dataVal = d->effVal->currentData(Qt::UserRole);

    if (!dataVal.isValid())
    {
        return;
    }

    const auto effType = (EffectMngr::EffectType)dataVal.toInt();

    if (effType == EffectMngr::External)
    {
        const QString extId     = d->effVal->currentData(Qt::UserRole + 1).toString();
        const QString ffmpegBin = d->settings
                                      ? VidSlideSettings::resolveWorkingFFmpegPath(d->settings->ffmpegPath)
                                      : QString();
        d->effPreview->startExternalPreview(extId, ffmpegBin);
    }
    else
    {
        d->effPreview->startPreview(effType);
    }
}

void VidSlideVideoPage::slotSlideDuration()
{
    VidSlideSettings tmp;
    tmp.imgFrames = d->framesVal->value();
    tmp.vStandard = (VidSlideSettings::VidStd)d->stdVal->currentIndex();
    qreal titem   = tmp.imgFrames / tmp.videoFrameRate();
    qreal ttotal  = titem * d->settings->inputImages.count();
    d->duration->setText(i18n("Duration : %1 seconds by item, total %2 seconds (without transitions)",
                              titem, ttotal));
}

void VidSlideVideoPage::initializePage()
{
    // Populate Codecs List

    d->codecVal->clear();
    QMap<VidSlideSettings::VidCodec, QString> map5                = VidSlideSettings::videoCodecNames();
    QMap<VidSlideSettings::VidCodec, QString>::const_iterator it5 = map5.constBegin();

    QStringList codecs = d->settings->ffmpegCodecs.keys();
    int currentCodec   = d->settings->vCodec;

    while (it5 != map5.constEnd())
    {
        d->codecVal->insertItem((int)it5.key(), it5.value(), (int)it5.key());

        // Disable entry if FFmpeg codec is not available.

        VidSlideSettings tmp;
        tmp.vCodec = (VidSlideSettings::VidCodec)it5.key();

        if (!codecs.contains(tmp.videoCodec()))
        {
            d->codecVal->setItemData((int)it5.key(), false, Qt::UserRole - 1);
        }
        else
        {
            if ((int)it5.key() == currentCodec)
            {
                d->codecVal->setCurrentIndex(currentCodec);
            }
        }

        ++it5;
    }

    d->framesVal->setValue(d->settings->imgFrames);
    d->typeVal->setCurrentIndex(d->typeVal->findData(d->settings->vType));
    d->bitrateVal->setCurrentIndex(d->settings->vbitRate);
    d->stdVal->setCurrentIndex(d->settings->vStandard);
    populateEffects();

    if (d->settings->vEffect == EffectMngr::External && !d->settings->externalEffectId.isEmpty())
    {
        int foundIdx = -1;

        for (int i = 0; i < d->effVal->count(); ++i)
        {
            if (d->effVal->itemData(i, Qt::UserRole).toInt() == (int)EffectMngr::External &&
                d->effVal->itemData(i, Qt::UserRole + 1).toString() == d->settings->externalEffectId)
            {
                foundIdx = i;
                break;
            }
        }

        d->effVal->setCurrentIndex((foundIdx >= 0) ? foundIdx : 0);
    }
    else
    {
        const int idx = d->effVal->findData((int)d->settings->vEffect, Qt::UserRole);
        d->effVal->setCurrentIndex((idx >= 0) ? idx : 0);
    }
    populateTransitions();

    if (d->settings->transition == TransitionMngr::External && !d->settings->externalTransitionId.isEmpty())
    {
        int foundIdx = -1;

        for (int i = 0; i < d->transVal->count(); ++i)
        {
            if (d->transVal->itemData(i, Qt::UserRole).toInt() == (int)TransitionMngr::External &&
                d->transVal->itemData(i, Qt::UserRole + 1).toString() == d->settings->externalTransitionId)
            {
                foundIdx = i;
                break;
            }
        }

        d->transVal->setCurrentIndex((foundIdx >= 0) ? foundIdx : 0);
    }
    else
    {
        const int idx = d->transVal->findData((int)d->settings->transition, Qt::UserRole);
        d->transVal->setCurrentIndex((idx >= 0) ? idx : 0);
    }

    QList<QUrl> previewUrls;
    QList<int>  previewAngles;
    previewUrls.reserve(2);
    previewAngles.reserve(2);

    for (const QUrl& url : std::as_const(d->settings->inputImages))
    {
        const QString path = url.toLocalFile();

        if (!path.isEmpty() && !VidSlideSettings::isVideoFile(path))
        {
            bool isManual   = false;
            const int saved = d->settings->savedOrientationFor(path, &isManual);
            const int angle = isManual ? saved : (d->settings->enableAutoOrient ? saved : 0);
            previewUrls.append(url);
            previewAngles.append(angle);

            if (previewUrls.size() >= 2)
            {
                break;
            }
        }
    }

    d->transPreview->setImagesList(previewUrls, d->settings->enableAutoOrient, previewAngles);
    d->effPreview->setImagesList(previewUrls, d->settings->enableAutoOrient, previewAngles);
    slotTransitionChanged();
    slotEffectChanged();

    d->settings->syncDirectoryMetadata();

    d->prologueCheck->setChecked(d->settings->enablePrologue);
    d->prologueEdit->setEnabled(d->settings->enablePrologue);
    d->prologueEdit->setText(d->settings->prologueTitle);
    d->epilogueCheck->setChecked(d->settings->enableEpilogue);
    d->epilogueEdit->setEnabled(d->settings->enableEpilogue);
    d->epilogueEdit->setText(d->settings->epilogueTitle);
    d->videoClipsCheck->setChecked(d->settings->enableVideoClips);
    d->videoClipsSpin->setValue(qBound(1, d->settings->videoClipCount, 10));
    d->videoClipsSpin->setEnabled(d->settings->enableVideoClips);
    d->videoClipSecSpin->setValue(qBound(0.5, d->settings->videoClipSeconds, 60.0));
    d->videoClipSecSpin->setEnabled(d->settings->enableVideoClips);
    d->autoOrientCheck->setChecked(d->settings->enableAutoOrient);
    d->autoEnhanceCheck->setChecked(d->settings->autoEnhancePhoto);

    d->subdirOrderChanged = false;
    d->subdirPrefCheck->setChecked(d->settings->enableSubdirPrefaces);
    d->subdirTree->clear();

    const QStringList subdirs = d->settings->orderedSubdirectories();

    for (const QString& sub : subdirs)
    {
        const VidSlideSettings::SubdirPreface pref = d->settings->subdirPrefaces.value(sub);
        QTreeWidgetItem* const item = new QTreeWidgetItem(d->subdirTree);
        item->setText(0, sub);
        item->setText(1, pref.title);
        item->setData(0, Qt::UserRole, sub);
        item->setFlags((item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
        item->setCheckState(0, pref.enabled ? Qt::Checked : Qt::Unchecked);
    }

    const bool hasSubdirs = !subdirs.isEmpty();
    d->subdirPrefCheck->setEnabled(hasSubdirs);
    d->subdirTree->setEnabled(hasSubdirs && d->settings->enableSubdirPrefaces);
    d->selectAllSubBtn->setEnabled(hasSubdirs && d->settings->enableSubdirPrefaces);
    d->clearAllSubBtn->setEnabled(hasSubdirs && d->settings->enableSubdirPrefaces);

    slotSlideDuration();
}

void VidSlideVideoPage::slotSelectAllSubdirs()
{
    for (int i = 0; i < d->subdirTree->topLevelItemCount(); ++i)
    {
        d->subdirTree->topLevelItem(i)->setCheckState(0, Qt::Checked);
    }
}

void VidSlideVideoPage::slotClearAllSubdirs()
{
    for (int i = 0; i < d->subdirTree->topLevelItemCount(); ++i)
    {
        d->subdirTree->topLevelItem(i)->setCheckState(0, Qt::Unchecked);
    }
}

void VidSlideVideoPage::slotSubdirOrderChanged()
{
    d->subdirOrderChanged = true;
}

bool VidSlideVideoPage::validatePage()
{
    d->transPreview->stopPreview();
    d->effPreview->stopPreview();
    d->settings->imgFrames  = d->framesVal->value();
    d->settings->vType      = (VidSlideSettings::VidType)d->typeVal->currentData().toInt();
    d->settings->vbitRate   = (VidSlideSettings::VidBitRate)d->bitrateVal->currentIndex();
    d->settings->vStandard  = (VidSlideSettings::VidStd)d->stdVal->currentIndex();
    d->settings->vCodec     = (VidSlideSettings::VidCodec)d->codecVal->currentData().toInt();
    const QVariant effData = d->effVal->currentData(Qt::UserRole);
    d->settings->vEffect   = effData.isValid()
                                 ? (EffectMngr::EffectType)effData.toInt()
                                 : EffectMngr::None;
    d->settings->externalEffectId = (d->settings->vEffect == EffectMngr::External)
                                        ? d->effVal->currentData(Qt::UserRole + 1).toString()
                                        : QString();
    const QVariant transData = d->transVal->currentData(Qt::UserRole);
    d->settings->transition  = transData.isValid()
                                   ? (TransitionMngr::TransType)transData.toInt()
                                   : TransitionMngr::None;
    d->settings->externalTransitionId = (d->settings->transition == TransitionMngr::External)
                                            ? d->transVal->currentData(Qt::UserRole + 1).toString()
                                            : QString();

    d->settings->enablePrologue       = d->prologueCheck->isChecked();
    d->settings->prologueTitle        = d->prologueEdit->text().trimmed();
    d->settings->enableEpilogue       = d->epilogueCheck->isChecked();
    d->settings->epilogueTitle        = d->epilogueEdit->text().trimmed();
    d->settings->enableVideoClips     = d->videoClipsCheck->isChecked();
    d->settings->videoClipCount       = d->videoClipsSpin->value();
    d->settings->videoClipSeconds     = d->videoClipSecSpin->value();
    d->settings->enableAutoOrient     = d->autoOrientCheck->isChecked();
    d->settings->autoEnhancePhoto     = d->autoEnhanceCheck->isChecked();
    d->settings->enableSubdirPrefaces = d->subdirPrefCheck->isChecked();

    QStringList newOrder;

    for (int i = 0; i < d->subdirTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* const item = d->subdirTree->topLevelItem(i);
        const QString sub           = item->data(0, Qt::UserRole).toString();

        if (!sub.isEmpty())
        {
            newOrder.append(sub);
            VidSlideSettings::SubdirPreface pref;
            pref.enabled = (item->checkState(0) == Qt::Checked);
            pref.title   = item->text(1).trimmed();

            if (pref.title.isEmpty())
            {
                pref.title = QFileInfo(sub).fileName();
            }

            d->settings->subdirPrefaces[sub] = pref;
        }
    }

    if (!newOrder.isEmpty())
    {
        d->settings->subdirOrder = newOrder;

        if (d->subdirOrderChanged)
        {
            d->settings->preserveCustomItemOrder = false;
        }

        d->settings->saveSelectionState();
    }

    return true;
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslidevideopage.cpp"
