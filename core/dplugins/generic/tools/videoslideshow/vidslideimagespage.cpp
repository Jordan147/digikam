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

// C++ includes

#include <functional>

// Qt includes

#include <QAbstractItemModel>
#include <QAbstractItemView>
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
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTimer>
#include <QTransform>
#include <QVBoxLayout>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "autoorient.h"
#include "ditemslist.h"
#include "vidslidesettings.h"
#include "vidslidewizard.h"

namespace DigikamGenericVideoSlideShowPlugin
{

namespace
{

QImage loadPreviewBaseImage(const QString& filePath, int maxDim)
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

int resolveEffectivePhotoAngle(const QString& filePath,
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

    const QImage evalImg = !hintBaseImg.isNull() ? hintBaseImg : loadPreviewBaseImage(filePath, 640);
    const int angle      = evalImg.isNull() ? 0 : AutoOrient::detectUprightRotation(evalImg);
    autoOrientCache.insert(filePath, angle);
    settings->saveOrientation(filePath, angle, false);
    return angle;
}

QImage rotatePreviewByAngle(const QImage& base, int angle)
{
    if (base.isNull() || angle == 0)
    {
        return base;
    }

    QTransform tr;
    tr.rotate(angle);
    return base.transformed(tr, Qt::SmoothTransformation);
}

QVector<QImage> extractVideoPreviewFrames(const QString& videoPath,
                                          const QString& ffmpegHint,
                                          int maxFrames,
                                          int maxDim)
{
    QVector<QImage> frames;
    const QString ffmpegBin = VidSlideSettings::resolveWorkingFFmpegPath(ffmpegHint);

    if (ffmpegBin.isEmpty() || videoPath.isEmpty())
    {
        return frames;
    }

    QProcess proc;
#ifdef Q_OS_MACOS
    const QString libDir = QDir(QFileInfo(ffmpegBin).absolutePath()).filePath(QLatin1String("../lib"));

    if (QFileInfo::exists(libDir))
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString prev      = env.value(QLatin1String("DYLD_LIBRARY_PATH"));
        const QString canonical = QDir(libDir).canonicalPath();
        env.insert(QLatin1String("DYLD_LIBRARY_PATH"),
                   prev.isEmpty() ? canonical : (canonical + QLatin1Char(':') + prev));
        proc.setProcessEnvironment(env);
    }
#endif

    const QString vf = (maxFrames <= 1)
                           ? QString::fromLatin1("scale=%1:%1:force_original_aspect_ratio=decrease").arg(maxDim)
                           : QString::fromLatin1("fps=1,scale=%1:%1:force_original_aspect_ratio=decrease").arg(maxDim);

    QStringList args;
    args << QLatin1String("-hide_banner") << QLatin1String("-loglevel") << QLatin1String("error");

    if (maxFrames <= 1)
    {
        args << QLatin1String("-ss") << QLatin1String("0.5");
    }

    args << QLatin1String("-i") << videoPath
         << QLatin1String("-vf") << vf
         << QLatin1String("-frames:v") << QString::number(qMax(1, maxFrames))
         << QLatin1String("-f") << QLatin1String("image2pipe")
         << QLatin1String("-vcodec") << QLatin1String("png")
         << QLatin1String("pipe:1");

    proc.start(ffmpegBin, args);

    if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
    {
        return frames;
    }

    const QByteArray raw      = proc.readAllStandardOutput();
    const QByteArray pngMagic = QByteArray::fromHex("89504e470d0a1a0a");
    qsizetype pos             = raw.indexOf(pngMagic);

    while (pos >= 0)
    {
        const qsizetype next   = raw.indexOf(pngMagic, pos + pngMagic.size());
        const QByteArray chunk = (next > pos) ? raw.mid(pos, next - pos) : raw.mid(pos);
        QImage img;

        if (img.loadFromData(chunk, "PNG") && !img.isNull())
        {
            frames.append(img.convertToFormat(QImage::Format_ARGB32));
        }

        pos = next;
    }

    return frames;
}

QImage addVideoPlayBadge(const QImage& base)
{
    if (base.isNull())
    {
        return base;
    }

    QImage out = base.convertToFormat(QImage::Format_ARGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int r  = qMax(10, qMin(out.width(), out.height()) / 5);
    const int cx = out.width() - r - 6;
    const int cy = out.height() - r - 6;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 165));
    p.drawEllipse(QPoint(cx, cy), r, r);
    p.setBrush(Qt::white);
    QPolygonF tri;
    tri << QPointF(cx - r * 0.3, cy - r * 0.45)
        << QPointF(cx - r * 0.3, cy + r * 0.45)
        << QPointF(cx + r * 0.5, cy);
    p.drawPolygon(tri);
    p.end();
    return out;
}

} // anonymous namespace

class Q_DECL_HIDDEN VidSlideImagesPage::Private
{
public:

    explicit Private(QWizard* const dialog)
        : wizard(dynamic_cast<VidSlideWizard*>(dialog))
    {
        if (wizard)
        {
            settings = wizard->settings();
        }
    }

    QListWidget*        dirList         = nullptr;
    DItemsList*         imageList       = nullptr;
    QListWidget*        thumbGrid       = nullptr;
    QPushButton*        resetChecksBtn  = nullptr;
    QLabel*             previewLabel    = nullptr;
    QLabel*             orientInfoLabel = nullptr;
    QString             activeDirKey;
    QString             currentFile;
    QImage              currentBaseImg;
    int                 currentAngle    = 0;
    QHash<QString, int> autoOrientCache;
    QHash<QString, QImage> baseThumbCache;
    QVector<QImage>     videoPreviewFrames;
    int                 videoPreviewIdx = 0;
    QTimer              videoPreviewTimer;
    bool                orderAdjusted   = false;
    bool                populatingGrid  = false;
    bool                populatingDirs  = false;
    bool                syncingSelection = false;
    VidSlideWizard*     wizard          = nullptr;
    VidSlideSettings*   settings        = nullptr;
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

    QHBoxLayout* const hsplit = new QHBoxLayout;
    hsplit->setSpacing(8);

    // Left column: Clickable & draggable directories + items list
    QVBoxLayout* const leftCol = new QVBoxLayout;
    leftCol->setSpacing(6);

    d->dirList = new QListWidget(container);
    d->dirList->setMinimumWidth(180);
    d->dirList->setMaximumWidth(270);
    d->dirList->setDragEnabled(true);
    d->dirList->setAcceptDrops(true);
    d->dirList->setDragDropMode(QAbstractItemView::InternalMove);
    d->dirList->setDropIndicatorShown(true);
    d->dirList->setDefaultDropAction(Qt::MoveAction);
    d->dirList->setToolTip(i18n("Click a directory to preview its photos, or drag and drop to reorder directories."));

    d->imageList = new DItemsList(container);
    d->imageList->setObjectName(QLatin1String("VideoSlideshow ImagesList"));
    d->imageList->setControlButtonsPlacement(DItemsList::ControlButtonsBelow);
    d->imageList->listView()->setDragDropMode(QAbstractItemView::InternalMove);
    d->imageList->listView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    d->imageList->listView()->installEventFilter(this);

    leftCol->addWidget(d->dirList, 4);
    leftCol->addWidget(d->imageList, 6);

    // Middle column: Directory all-photos thumbnail grid (checkable + rotatable)
    QFrame* const thumbFrame = new QFrame(container);
    thumbFrame->setFrameShape(QFrame::StyledPanel);
    thumbFrame->setMinimumWidth(260);
    QVBoxLayout* const tbox  = new QVBoxLayout(thumbFrame);
    tbox->setContentsMargins(6, 6, 6, 6);
    tbox->setSpacing(6);

    QHBoxLayout* const thumbHdrRow = new QHBoxLayout;
    QLabel* const pTitle = new QLabel(i18n("Directory Photos (Check to Include, Shift+Arrows to Rotate)"), thumbFrame);
    pTitle->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    pTitle->setWordWrap(true);

    d->resetChecksBtn = new QPushButton(i18n("Reset Checks"), thumbFrame);
    d->resetChecksBtn->setToolTip(i18n("Re-check all photos and videos for inclusion without changing photo orientations."));

    thumbHdrRow->addWidget(pTitle, 10);
    thumbHdrRow->addWidget(d->resetChecksBtn, 0);

    d->thumbGrid = new QListWidget(thumbFrame);
    d->thumbGrid->setViewMode(QListView::IconMode);
    d->thumbGrid->setResizeMode(QListView::Adjust);
    d->thumbGrid->setMovement(QListView::Static);
    d->thumbGrid->setIconSize(QSize(96, 72));
    d->thumbGrid->setGridSize(QSize(114, 104));
    d->thumbGrid->setSpacing(4);
    d->thumbGrid->setUniformItemSizes(true);
    d->thumbGrid->setWrapping(true);
    d->thumbGrid->setFlow(QListView::LeftToRight);
    d->thumbGrid->installEventFilter(this);

    tbox->addLayout(thumbHdrRow, 0);
    tbox->addWidget(d->thumbGrid, 10);

    // Right column: Enlarged original photo preview when clicking a thumbnail
    QFrame* const previewFrame = new QFrame(container);
    previewFrame->setFrameShape(QFrame::StyledPanel);
    previewFrame->setMinimumWidth(280);
    QVBoxLayout* const pbox    = new QVBoxLayout(previewFrame);
    pbox->setContentsMargins(6, 6, 6, 6);
    pbox->setSpacing(6);

    d->previewLabel = new QLabel(previewFrame);
    d->previewLabel->setAlignment(Qt::AlignCenter);
    d->previewLabel->setMinimumSize(260, 240);
    d->previewLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    d->previewLabel->setText(i18n("Select a photo to preview"));

    d->orientInfoLabel = new QLabel(previewFrame);
    d->orientInfoLabel->setAlignment(Qt::AlignCenter);
    d->orientInfoLabel->setWordWrap(true);

    pbox->addWidget(d->previewLabel, 10);
    pbox->addWidget(d->orientInfoLabel, 0);

    hsplit->addLayout(leftCol, 3);
    hsplit->addWidget(thumbFrame, 4);
    hsplit->addWidget(previewFrame, 4);

    vbox->addWidget(desc, 0);
    vbox->addLayout(hsplit, 10);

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
    connect(d->imageList->listView(), &QTreeWidget::currentItemChanged,
            this, &VidSlideImagesPage::slotListSelectionChanged);
    connect(d->dirList, &QListWidget::itemClicked,
            this, &VidSlideImagesPage::slotDirectoryClicked);
    connect(d->dirList, &QListWidget::currentItemChanged,
            this, [this](QListWidgetItem* cur, QListWidgetItem*)
    {
        if (!d->populatingDirs && cur)
        {
            slotDirectoryClicked();
        }
    });
    connect(&d->videoPreviewTimer, &QTimer::timeout,
            this, &VidSlideImagesPage::slotVideoPreviewTick);
    connect(d->dirList->model(), &QAbstractItemModel::rowsMoved,
            this, &VidSlideImagesPage::slotDirectoryRowsMoved);
    connect(d->thumbGrid, &QListWidget::currentRowChanged,
            this, &VidSlideImagesPage::slotThumbSelected);
    connect(d->thumbGrid, &QListWidget::itemChanged,
            this, &VidSlideImagesPage::slotThumbCheckChanged);
    connect(d->resetChecksBtn, &QPushButton::clicked,
            this, &VidSlideImagesPage::slotResetChecks);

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
    bindShiftKey(Qt::Key_Right, [this]() { applyManualRotationDelta(90); });
    bindShiftKey(Qt::Key_Down,  [this]() { applyManualRotationDelta(180); });
    bindShiftKey(Qt::Key_Left,  [this]() { applyManualRotationDelta(270); });
}

VidSlideImagesPage::~VidSlideImagesPage()
{
    delete d;
}

void VidSlideImagesPage::setItemsList(const QList<QUrl>& urls)
{
    d->imageList->slotAddImages(urls);
}

void VidSlideImagesPage::cleanupPage()
{
    stopVideoPreview();
    d->dirList->clear();
    d->imageList->listView()->clear();
    d->thumbGrid->clear();
    d->previewLabel->setPixmap(QPixmap());
    d->previewLabel->setText(i18n("Select a photo to preview"));
    d->orientInfoLabel->clear();
    d->activeDirKey.clear();
    d->currentFile.clear();
    d->currentBaseImg = QImage();
    DWizardPage::cleanupPage();
}

void VidSlideImagesPage::initializePage()
{
    stopVideoPreview();
    d->orderAdjusted = false;
    d->autoOrientCache.clear();
    d->baseThumbCache.clear();
    d->activeDirKey.clear();
    d->currentFile.clear();
    d->currentBaseImg = QImage();

    d->dirList->clear();
    d->thumbGrid->clear();
    d->previewLabel->setPixmap(QPixmap());
    d->previewLabel->setText(i18n("Select a photo to preview"));
    d->orientInfoLabel->clear();

    d->imageList->setIface(d->settings->iface);
    d->imageList->listView()->clear();

    if (d->wizard->settings()->selMode == VidSlideSettings::IMAGES)
    {
        d->imageList->loadImagesFromCurrentSelection();
    }
    else
    {
        QList<QUrl> input = d->wizard->settings()->inputImages;

        if (d->settings && !d->settings->subdirOrder.isEmpty() && !input.isEmpty())
        {
            const QString rootDir = d->settings->detectRootDirectory();
            QHash<QString, QList<QUrl>> grouped;

            for (const QUrl& u : std::as_const(input))
            {
                QString sub = d->settings->subdirectoryForUrl(u, rootDir);

                if (sub.isEmpty())
                {
                    sub = QFileInfo(u.toLocalFile()).dir().dirName();
                }

                grouped[sub].append(u);
            }

            QList<QUrl> orderedInput;
            orderedInput.reserve(input.size());
            const QStringList subOrder = d->settings->orderedSubdirectories();
            QSet<QString> added;

            for (const QString& sub : subOrder)
            {
                if (grouped.contains(sub))
                {
                    added.insert(sub);
                    orderedInput.append(grouped.value(sub));
                }
            }

            for (const QUrl& u : std::as_const(input))
            {
                QString sub = d->settings->subdirectoryForUrl(u, rootDir);

                if (sub.isEmpty())
                {
                    sub = QFileInfo(u.toLocalFile()).dir().dirName();
                }

                if (!added.contains(sub))
                {
                    orderedInput.append(u);
                }
            }

            input = orderedInput;
            d->wizard->settings()->inputImages = input;
        }

        setItemsList(input);
    }

    const QList<QUrl> urls = d->imageList->imageUrls();
    populateDirectoryList(urls);

    if (!urls.isEmpty() && d->settings)
    {
        const QString rootDir = d->settings->detectRootDirectory();
        QString firstSub      = d->settings->subdirectoryForUrl(urls.first(), rootDir);

        if (firstSub.isEmpty())
        {
            firstSub = QFileInfo(urls.first().toLocalFile()).dir().dirName();
        }

        if (d->dirList->count() > 0)
        {
            d->populatingDirs = true;
            d->dirList->setCurrentRow(0);
            d->populatingDirs = false;
        }

        if (d->imageList->listView()->model()->rowCount() > 0)
        {
            d->syncingSelection = true;
            d->imageList->listView()->setCurrentIndex(d->imageList->listView()->model()->index(0, 0));
            d->syncingSelection = false;
        }

        const QString firstPath = urls.first().toLocalFile();
        QTimer::singleShot(0, this, [this, firstSub, firstPath]()
        {
            if (isVisible())
            {
                populateThumbGridForDir(firstSub, firstPath);
            }
        });
    }
    else
    {
        slotThumbSelected(-1);
    }
}

void VidSlideImagesPage::populateDirectoryList(const QList<QUrl>& urls)
{
    d->populatingDirs = true;
    d->dirList->clear();

    if (!d->settings)
    {
        d->dirList->hide();
        d->imageList->show();
        d->populatingDirs = false;
        return;
    }

    const QString rootDir = d->settings->detectRootDirectory();
    QStringList order;
    QHash<QString, int> counts;

    for (const QUrl& u : urls)
    {
        QString sub = d->settings->subdirectoryForUrl(u, rootDir);

        if (sub.isEmpty())
        {
            sub = QFileInfo(u.toLocalFile()).dir().dirName();
        }

        if (!counts.contains(sub))
        {
            order.append(sub);
        }

        counts[sub] = counts.value(sub, 0) + 1;
    }

    if (order.size() <= 1)
    {
        d->dirList->hide();
        d->imageList->show();
        d->populatingDirs = false;
        return;
    }

    d->dirList->show();
    d->imageList->hide();

    for (const QString& sub : order)
    {
        QListWidgetItem* const item = new QListWidgetItem(
            QIcon::fromTheme(QLatin1String("folder")),
            QString::fromLatin1("%1 (%2)").arg(sub).arg(counts.value(sub)),
            d->dirList);
        item->setData(Qt::UserRole, sub);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
    }

    d->populatingDirs = false;
}

void VidSlideImagesPage::populateThumbGridForDir(const QString& dirKey, const QString& selectPath)
{
    if (!d->settings)
    {
        return;
    }

    d->activeDirKey   = dirKey;
    d->populatingGrid = true;
    d->thumbGrid->setUpdatesEnabled(false);
    d->thumbGrid->clear();

    const QList<QUrl> urls = d->imageList->imageUrls();
    const QString rootDir  = d->settings->detectRootDirectory();
    int rowToSelect        = -1;

    for (const QUrl& u : urls)
    {
        const QString path = u.toLocalFile();

        if (path.isEmpty())
        {
            continue;
        }

        QString sub = d->settings->subdirectoryForUrl(u, rootDir);

        if (sub.isEmpty())
        {
            sub = QFileInfo(path).dir().dirName();
        }

        if (sub != dirKey)
        {
            continue;
        }

        QIcon icon;

        if (VidSlideSettings::isVideoFile(path))
        {
            QImage vidThumb = d->baseThumbCache.value(path);

            if (vidThumb.isNull())
            {
                const QVector<QImage> vf = extractVideoPreviewFrames(path, d->settings->ffmpegPath, 1, 192);

                if (!vf.isEmpty())
                {
                    vidThumb = addVideoPlayBadge(vf.constFirst());
                    d->baseThumbCache.insert(path, vidThumb);
                }
            }

            icon = vidThumb.isNull()
                       ? QIcon::fromTheme(QLatin1String("video-x-generic"))
                       : QIcon(QPixmap::fromImage(vidThumb));
        }
        else
        {
            QImage baseThumb = d->baseThumbCache.value(path);

            if (baseThumb.isNull())
            {
                baseThumb = loadPreviewBaseImage(path, 192);

                if (!baseThumb.isNull())
                {
                    d->baseThumbCache.insert(path, baseThumb);
                }
            }

            const int angle = resolveEffectivePhotoAngle(path, d->settings, d->autoOrientCache, baseThumb);
            icon            = QIcon(QPixmap::fromImage(rotatePreviewByAngle(baseThumb, angle)));
        }

        QListWidgetItem* const item = new QListWidgetItem(icon, QFileInfo(path).fileName(), d->thumbGrid);
        item->setData(Qt::UserRole, path);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(d->settings->isFileExcluded(path) ? Qt::Unchecked : Qt::Checked);

        if (!selectPath.isEmpty() && path == selectPath)
        {
            rowToSelect = d->thumbGrid->count() - 1;
        }
    }

    d->thumbGrid->setUpdatesEnabled(true);
    d->populatingGrid = false;

    if (d->thumbGrid->count() > 0)
    {
        const int targetRow = (rowToSelect >= 0) ? rowToSelect : 0;
        d->thumbGrid->setCurrentRow(targetRow);
    }
    else
    {
        slotThumbSelected(-1);
    }
}

void VidSlideImagesPage::slotOrderChanged()
{
    d->orderAdjusted = true;
}

void VidSlideImagesPage::slotListSelectionChanged()
{
    if (d->syncingSelection)
    {
        return;
    }

    const QModelIndex idx = d->imageList->listView()->currentIndex();

    if (!idx.isValid() || !d->settings)
    {
        return;
    }

    const QList<QUrl> urls = d->imageList->imageUrls();
    const int row          = idx.row();

    if (row < 0 || row >= urls.size())
    {
        return;
    }

    const QString path    = urls.at(row).toLocalFile();
    const QString rootDir = d->settings->detectRootDirectory();
    QString sub           = d->settings->subdirectoryForUrl(urls.at(row), rootDir);

    if (sub.isEmpty())
    {
        sub = QFileInfo(path).dir().dirName();
    }

    if (sub != d->activeDirKey)
    {
        populateThumbGridForDir(sub, path);
    }
    else
    {
        for (int i = 0; i < d->thumbGrid->count(); ++i)
        {
            if (d->thumbGrid->item(i)->data(Qt::UserRole).toString() == path)
            {
                if (d->thumbGrid->currentRow() != i)
                {
                    d->thumbGrid->setCurrentRow(i);
                }

                break;
            }
        }
    }
}

void VidSlideImagesPage::slotDirectoryClicked()
{
    QListWidgetItem* const cur = d->dirList->currentItem();

    if (!cur || !d->settings)
    {
        return;
    }

    const QString targetSub = cur->data(Qt::UserRole).toString();
    const QList<QUrl> urls  = d->imageList->imageUrls();
    const QString rootDir   = d->settings->detectRootDirectory();
    QString firstPath;

    for (int i = 0; i < urls.size(); ++i)
    {
        QString sub = d->settings->subdirectoryForUrl(urls.at(i), rootDir);

        if (sub.isEmpty())
        {
            sub = QFileInfo(urls.at(i).toLocalFile()).dir().dirName();
        }

        if (sub == targetSub)
        {
            firstPath            = urls.at(i).toLocalFile();
            const QModelIndex mi = d->imageList->listView()->model()->index(i, 0);
            d->syncingSelection  = true;
            d->imageList->listView()->setCurrentIndex(mi);
            d->imageList->listView()->scrollTo(mi, QAbstractItemView::PositionAtTop);
            d->syncingSelection  = false;
            break;
        }
    }

    populateThumbGridForDir(targetSub, firstPath);
}

void VidSlideImagesPage::slotDirectoryRowsMoved()
{
    const QList<QUrl> urls = d->imageList->imageUrls();

    if (urls.isEmpty() || !d->settings)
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

    QHash<QString, QList<QUrl>> grouped;

    for (const QUrl& u : urls)
    {
        grouped[albumKeyOf(u)].append(u);
    }

    QList<QUrl> reordered;
    reordered.reserve(urls.size());
    const QListWidgetItem* curDirItem = d->dirList->currentItem();
    const QString focusSub            = curDirItem ? curDirItem->data(Qt::UserRole).toString() : QString();
    int newFocusRow                   = 0;

    QStringList newSubOrder;

    for (int i = 0; i < d->dirList->count(); ++i)
    {
        const QString key = d->dirList->item(i)->data(Qt::UserRole).toString();
        newSubOrder.append(key);

        if (key == focusSub)
        {
            newFocusRow = reordered.size();
        }

        reordered.append(grouped.value(key));
    }

    d->settings->subdirOrder = newSubOrder;
    d->settings->saveSelectionState();

    d->imageList->listView()->clear();
    d->imageList->slotAddImages(reordered);

    if (newFocusRow >= 0 && newFocusRow < d->imageList->listView()->model()->rowCount())
    {
        const QModelIndex mi = d->imageList->listView()->model()->index(newFocusRow, 0);
        d->imageList->listView()->setCurrentIndex(mi);
        d->imageList->listView()->scrollTo(mi, QAbstractItemView::PositionAtTop);
    }

    if (!focusSub.isEmpty())
    {
        populateThumbGridForDir(focusSub);
    }

    d->orderAdjusted = true;
}

void VidSlideImagesPage::stopVideoPreview()
{
    d->videoPreviewTimer.stop();
    d->videoPreviewFrames.clear();
    d->videoPreviewIdx = 0;
}

void VidSlideImagesPage::slotVideoPreviewTick()
{
    if (d->videoPreviewFrames.isEmpty())
    {
        d->videoPreviewTimer.stop();
        return;
    }

    const QImage& frame  = d->videoPreviewFrames.at(d->videoPreviewIdx % d->videoPreviewFrames.size());
    const QSize targetSz = d->previewLabel->size().expandedTo(QSize(220, 170));
    d->previewLabel->setPixmap(QPixmap::fromImage(frame).scaled(targetSz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    d->videoPreviewIdx = (d->videoPreviewIdx + 1) % d->videoPreviewFrames.size();
}

void VidSlideImagesPage::slotThumbSelected(int row)
{
    stopVideoPreview();

    if (row < 0 || row >= d->thumbGrid->count())
    {
        d->currentFile.clear();
        d->currentBaseImg = QImage();
        d->previewLabel->setPixmap(QPixmap());
        d->previewLabel->setText(i18n("Select a photo to preview"));
        d->orientInfoLabel->clear();
        return;
    }

    const QString path = d->thumbGrid->item(row)->data(Qt::UserRole).toString();

    if (path.isEmpty())
    {
        return;
    }

    if (VidSlideSettings::isVideoFile(path))
    {
        d->currentFile    = path;
        d->currentBaseImg = QImage();
        d->orientInfoLabel->setText(QString::fromLatin1("[Video] %1").arg(QFileInfo(path).fileName()));

        const QVector<QImage> frames = extractVideoPreviewFrames(
            path, d->settings ? d->settings->ffmpegPath : QString(), 8, 560);

        if (!frames.isEmpty())
        {
            d->videoPreviewFrames = frames;
            d->videoPreviewIdx    = 0;
            slotVideoPreviewTick();

            if (frames.size() > 1)
            {
                d->videoPreviewTimer.start(450);
            }
        }
        else
        {
            d->previewLabel->setPixmap(QIcon::fromTheme(QLatin1String("video-x-generic")).pixmap(96, 96));
        }

        return;
    }

    if (d->currentFile != path || d->currentBaseImg.isNull())
    {
        d->currentBaseImg = loadPreviewBaseImage(path, 640);
        d->currentFile    = path;
    }

    if (d->currentBaseImg.isNull())
    {
        d->previewLabel->setPixmap(QPixmap());
        d->previewLabel->setText(i18n("Cannot load preview"));
        d->orientInfoLabel->clear();
        return;
    }

    bool isManual      = false;
    const int angle    = resolveEffectivePhotoAngle(path, d->settings, d->autoOrientCache, d->currentBaseImg, &isManual);
    d->currentAngle    = angle;
    const QImage shown = rotatePreviewByAngle(d->currentBaseImg, angle);

    const QSize targetSz = d->previewLabel->size().expandedTo(QSize(220, 170));
    d->previewLabel->setPixmap(QPixmap::fromImage(shown).scaled(targetSz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    d->orientInfoLabel->setText(isManual
        ? i18n("Manual orientation: %1° (Shift+Arrows)", angle)
        : i18n("Auto-orient: %1° (Shift+Arrows)", angle));
}

void VidSlideImagesPage::slotThumbCheckChanged(QListWidgetItem* item)
{
    if (d->populatingGrid || !item || !d->settings)
    {
        return;
    }

    const QString path = item->data(Qt::UserRole).toString();

    if (path.isEmpty())
    {
        return;
    }

    d->settings->setFileExcluded(path, item->checkState() != Qt::Checked);
    Q_EMIT completeChanged();
}

void VidSlideImagesPage::slotResetChecks()
{
    if (!d->settings)
    {
        return;
    }

    // Reset all check states only; keep all saved manual/auto orientations untouched
    d->settings->resetExcludedFiles();

    d->populatingGrid = true;
    d->thumbGrid->setUpdatesEnabled(false);

    for (int i = 0; i < d->thumbGrid->count(); ++i)
    {
        QListWidgetItem* const item = d->thumbGrid->item(i);

        if (item)
        {
            item->setCheckState(Qt::Checked);
        }
    }

    d->thumbGrid->setUpdatesEnabled(true);
    d->populatingGrid = false;
    Q_EMIT completeChanged();
}

void VidSlideImagesPage::setManualRotationAngle(int targetAngle)
{
    const int row = d->thumbGrid->currentRow();

    if (d->currentFile.isEmpty() || d->currentBaseImg.isNull() || !d->settings || row < 0)
    {
        return;
    }

    const int nextAngle = ((targetAngle % 360) + 360) % 360;
    d->settings->saveOrientation(d->currentFile, nextAngle, true);
    AutoOrient::learnFromManualCorrection(d->currentBaseImg, nextAngle);

    d->populatingGrid = true;
    const QImage thumb = rotatePreviewByAngle(loadPreviewBaseImage(d->currentFile, 192), nextAngle);
    d->thumbGrid->item(row)->setIcon(QIcon(QPixmap::fromImage(thumb)));
    d->populatingGrid = false;

    slotThumbSelected(row);
    refreshNonManualThumbnails();
}

void VidSlideImagesPage::applyManualRotationDelta(int deltaDeg)
{
    setManualRotationAngle(d->currentAngle + deltaDeg);
}

void VidSlideImagesPage::refreshNonManualThumbnails()
{
    d->autoOrientCache.clear();

    if (d->settings)
    {
        d->settings->autoOrientations.clear();
    }

    d->populatingGrid = true;
    d->thumbGrid->setUpdatesEnabled(false);

    for (int i = 0; i < d->thumbGrid->count(); ++i)
    {
        QListWidgetItem* const item = d->thumbGrid->item(i);
        const QString path          = item ? item->data(Qt::UserRole).toString() : QString();
        bool isManual               = false;

        if (path.isEmpty() || VidSlideSettings::isVideoFile(path) ||
            (d->settings && (d->settings->savedOrientationFor(path, &isManual) >= 0) && isManual))
        {
            continue;
        }

        const QImage baseThumb = loadPreviewBaseImage(path, 192);
        const int angle        = resolveEffectivePhotoAngle(path, d->settings, d->autoOrientCache, baseThumb);
        item->setIcon(QIcon(QPixmap::fromImage(rotatePreviewByAngle(baseThumb, angle))));
    }

    d->thumbGrid->setUpdatesEnabled(true);
    d->populatingGrid = false;
}

bool VidSlideImagesPage::eventFilter(QObject* obj, QEvent* event)
{
    if ((obj == d->thumbGrid || obj == d->imageList->listView()) && event &&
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
                        case Qt::Key_Up:    setManualRotationAngle(0);    break;
                        case Qt::Key_Right: applyManualRotationDelta(90); break;
                        case Qt::Key_Down:  applyManualRotationDelta(180);break;
                        case Qt::Key_Left:  applyManualRotationDelta(270);break;
                        default: break;
                    }
                }

                return true;
            }
        }
    }

    return DWizardPage::eventFilter(obj, event);
}

bool VidSlideImagesPage::validatePage()
{
    stopVideoPreview();
    const QList<QUrl> allUrls = d->imageList->imageUrls();
    QList<QUrl> kept;
    kept.reserve(allUrls.size());

    for (const QUrl& u : allUrls)
    {
        if (!d->settings || !d->settings->isFileExcluded(u.toLocalFile()))
        {
            kept.append(u);
        }
    }

    if (kept.isEmpty())
    {
        return false;
    }

    d->wizard->settings()->inputImages = kept;

    if (d->orderAdjusted)
    {
        d->wizard->settings()->preserveCustomItemOrder = true;
        const QString rootDir = d->wizard->settings()->detectRootDirectory();
        QStringList newSubOrder;
        QSet<QString> seen;

        for (const QUrl& url : std::as_const(kept))
        {
            const QString sub = d->wizard->settings()->subdirectoryForUrl(url, rootDir);

            if (!sub.isEmpty() && !seen.contains(sub))
            {
                seen.insert(sub);
                newSubOrder.append(sub);
            }
        }

        d->wizard->settings()->subdirOrder = newSubOrder;
        d->wizard->settings()->saveSelectionState();
    }

    return true;
}

bool VidSlideImagesPage::isComplete() const
{
    const QList<QUrl> urls = d->imageList->imageUrls();

    for (const QUrl& u : urls)
    {
        if (!d->settings || !d->settings->isFileExcluded(u.toLocalFile()))
        {
            return true;
        }
    }

    return false;
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslideimagespage.cpp"
