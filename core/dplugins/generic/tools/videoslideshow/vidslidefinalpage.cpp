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

#include "vidslidefinalpage.h"

// Qt includes

#include <QElapsedTimer>
#include <QIcon>
#include <QLabel>
#include <QSpacerItem>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QUrl>
#include <QApplication>
#include <QStyle>
#include <QTimer>
#include <QDir>
#include <QTextBrowser>

// KDE includes

#include <klocalizedstring.h>

// Local includes

#include "digikam_globals.h"
#include "vidslidewizard.h"
#include "dlayoutbox.h"
#include "digikam_debug.h"
#include "dprogresswdg.h"
#include "dhistoryview.h"
#include "vidslidethread.h"

#ifdef HAVE_MEDIAPLAYER

#   include "vidplayerdlg.h"

#endif

#ifdef HAVE_DBUS
#   include <QDBusConnection>
#   include <QDBusMessage>
#   include <QDBusReply>
#endif

#ifdef Q_OS_WIN
#   include "windows.h"
#endif

#ifdef Q_OS_MACOS
#   include <IOKit/pwr_mgt/IOPMLib.h>
#endif

namespace DigikamGenericVideoSlideShowPlugin
{

class Q_DECL_HIDDEN VidSlideFinalPage::Private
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

    DHistoryView*     progressView    = nullptr;
    DProgressWdg*     progressBar     = nullptr;
    QLabel*           timeInfoLabel   = nullptr;
    QTimer            uiTickTimer;
    QElapsedTimer     totalTimer;
    QElapsedTimer     stageTimer;
    bool              inEncodingStage = false;
    int               lastPct         = 0;
    bool              complete        = false;
    VidSlideThread*   encoder      = nullptr;
    VidSlideWizard*   wizard       = nullptr;
    VidSlideSettings* settings     = nullptr;
    QTextBrowser*     detailsText  = nullptr;

#ifdef Q_OS_MACOS
    IOPMAssertionID   powerAssertion = 0;
#elif defined HAVE_DBUS
    int               sleepCookie    = -1;
#endif

    void inhibitSystemSleep()
    {
#ifdef Q_OS_WIN

        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);

#elif defined HAVE_DBUS

        if (sleepCookie != -1)
        {
            return;
        }

        QDBusMessage message = QDBusMessage::createMethodCall(QLatin1String("org.freedesktop.PowerManagement.Inhibit"),
                                                              QLatin1String("/org/freedesktop/PowerManagement/Inhibit"),
                                                              QLatin1String("org.freedesktop.PowerManagement.Inhibit"),
                                                              QLatin1String("Inhibit"));
        message << QLatin1String("digiKam");
        message << i18n("Video slideshow encoding in progress");

        QDBusReply<uint> reply = QDBusConnection::sessionBus().call(message);

        if (reply.isValid())
        {
            sleepCookie = static_cast<int>(reply.value());
        }

#elif defined Q_OS_MACOS

        if (powerAssertion != 0)
        {
            return;
        }

        QString reason       = i18n("Video slideshow encoding in progress");
        CFStringRef cfReason = reason.toCFString();

        if (IOPMAssertionCreateWithName(
                                        kIOPMAssertionTypePreventUserIdleSystemSleep,
                                        kIOPMAssertionLevelOn,
                                        cfReason,
                                        &powerAssertion
                                       ) != kIOReturnSuccess)
        {
            powerAssertion = 0;
        }

        if (cfReason)
        {
            CFRelease(cfReason);
        }

#endif
    }

    void allowSystemSleep()
    {
#ifdef Q_OS_WIN

        SetThreadExecutionState(ES_CONTINUOUS);

#elif defined HAVE_DBUS

        if (sleepCookie != -1)
        {
            QDBusMessage message = QDBusMessage::createMethodCall(QLatin1String("org.freedesktop.PowerManagement.Inhibit"),
                                                                  QLatin1String("/org/freedesktop/PowerManagement/Inhibit"),
                                                                  QLatin1String("org.freedesktop.PowerManagement.Inhibit"),
                                                                  QLatin1String("UnInhibit"));
            message << static_cast<uint>(sleepCookie);
            QDBusConnection::sessionBus().send(message);
            sleepCookie = -1;
        }

#elif defined Q_OS_MACOS

        if (powerAssertion != 0)
        {
            IOPMAssertionRelease(powerAssertion);
            powerAssertion = 0;
        }

#endif
    }
};

VidSlideFinalPage::VidSlideFinalPage(QWizard* const dialog, const QString& title)
    : DWizardPage(dialog, title),
      d          (new Private(dialog))
{
    setObjectName(QLatin1String("FinalPage"));

    DVBox* const vbox = new DVBox(this);
    d->progressView   = new DHistoryView(vbox);
    d->detailsText    = new QTextBrowser(vbox);
    d->detailsText->setAutoFillBackground(true);
    QPalette detPal   = d->detailsText->palette();
    detPal.setColor(QPalette::Base, d->progressView->palette().color(QPalette::Base));
    detPal.setColor(QPalette::Text, d->progressView->palette().color(QPalette::Text));
    d->detailsText->setPalette(detPal);
    d->detailsText->hide();
    d->progressBar    = new DProgressWdg(vbox);
    d->timeInfoLabel  = new QLabel(vbox);
    d->timeInfoLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    d->timeInfoLabel->setText(i18n("Elapsed: 00:00 | Estimated remaining: --:--"));

    vbox->setStretchFactor(d->progressView, 10);
    vbox->setContentsMargins(QMargins());
    vbox->setSpacing(layoutSpacing());

    connect(&d->uiTickTimer, &QTimer::timeout,
            this, &VidSlideFinalPage::slotUpdateTimeLabel);

    setPageWidget(vbox);
    setLeftBottomPix(QIcon::fromTheme(QLatin1String("system-run")));
}

VidSlideFinalPage::~VidSlideFinalPage()
{
    d->allowSystemSleep();

    if (d->encoder)
    {
        d->encoder->disconnect(this);
        d->encoder->cancel();
        d->encoder->wait();
        delete d->encoder;
        d->encoder = nullptr;
    }

    delete d;
}

void VidSlideFinalPage::initializePage()
{
    d->complete = false;
    d->detailsText->hide();

    Q_EMIT completeChanged();

    QTimer::singleShot(0, this, SLOT(slotProcess()));
}

void VidSlideFinalPage::slotProcess()
{
    if (!d->wizard)
    {
        d->progressView->addEntry(i18n("Internal Error"),
                                  DHistoryView::ErrorEntry);
        return;
    }

    d->progressView->clear();
    d->progressBar->reset();

    d->progressView->addEntry(i18n("Starting to generate video slideshow..."),
                              DHistoryView::ProgressEntry);

    d->progressView->addEntry(i18n("%1 input images to process", d->settings->inputImages.count()),
                                  DHistoryView::ProgressEntry);

    d->progressBar->setMinimum(0);

    // NOTE: last stage is FFmpeg encoding.
    d->progressBar->setMaximum(d->settings->inputImages.count() + 1);

    if (d->encoder)
    {
        d->encoder->disconnect(this);
        d->encoder->cancel();
        d->encoder->wait();
        delete d->encoder;
        d->encoder = nullptr;
    }

    d->encoder = new VidSlideThread(this);

    d->inEncodingStage = false;
    d->lastPct         = 0;
    d->totalTimer.restart();
    d->stageTimer.restart();
    d->uiTickTimer.start(1000);
    slotUpdateTimeLabel();

    connect(d->encoder, SIGNAL(signalProgress(int)),
            this, SLOT(slotPrepareProgress(int)));

    connect(d->encoder, SIGNAL(signalEncodingProgress(int)),
            this, SLOT(slotEncodingProgress(int)));

    connect(d->encoder, SIGNAL(signalMessage(QString,bool)),
            this, SLOT(slotMessage(QString,bool)));

    connect(d->encoder, SIGNAL(signalComplete(bool)),
            this, SLOT(slotDone(bool)));

    d->inhibitSystemSleep();

    d->encoder->prepareFrames(d->settings);
    d->encoder->start();
}

void VidSlideFinalPage::cleanupPage()
{
    d->uiTickTimer.stop();
    d->allowSystemSleep();
    d->detailsText->clear();
    d->detailsText->hide();

    if (d->encoder)
    {
        d->encoder->disconnect(this);
        d->encoder->cancel();
        d->encoder->wait();
        delete d->encoder;
        d->encoder = nullptr;
    }
}

void VidSlideFinalPage::slotMessage(const QString& mess, bool err)
{
    d->progressView->addEntry(mess, err ? DHistoryView::ErrorEntry
                                        : DHistoryView::ProgressEntry);
}

namespace
{

QString formatDurationSec(qint64 totalSec)
{
    if (totalSec < 0)
    {
        return QLatin1String("--:--");
    }

    const qint64 hrs  = totalSec / 3600;
    const qint64 mins = (totalSec % 3600) / 60;
    const qint64 secs = totalSec % 60;

    if (hrs > 0)
    {
        return QString::fromLatin1("%1:%2:%3")
            .arg(hrs, 2, 10, QLatin1Char('0'))
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }

    return QString::fromLatin1("%1:%2")
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

} // anonymous namespace

void VidSlideFinalPage::slotPrepareProgress(int value)
{
    d->progressBar->setValue(value);
    const int maxVal = qMax(1, d->progressBar->maximum());
    d->lastPct       = qBound(0, (value * 100) / maxVal, 100);
    d->progressBar->setFormat(i18n("Preparing frames: %p%"));
    slotUpdateTimeLabel();
}

void VidSlideFinalPage::slotEncodingProgress(int percent)
{
    if (!d->inEncodingStage)
    {
        d->inEncodingStage = true;
        d->stageTimer.restart();
    }

    if (d->progressBar->maximum() != 100)
    {
        d->progressBar->setRange(0, 100);
    }

    d->lastPct = qBound(0, percent, 100);
    d->progressBar->setValue(d->lastPct);
    d->progressBar->setFormat(i18n("Final video encoding: %p%"));
    slotUpdateTimeLabel();
}

void VidSlideFinalPage::slotUpdateTimeLabel()
{
    if (!d->totalTimer.isValid())
    {
        return;
    }

    const qint64 totalSec = d->totalTimer.elapsed() / 1000;
    const qint64 stageSec = d->stageTimer.isValid() ? (d->stageTimer.elapsed() / 1000) : totalSec;
    qint64 etaSec         = -1;

    if (d->lastPct >= 2 && d->lastPct < 100 && stageSec >= 2)
    {
        etaSec = qRound((static_cast<double>(stageSec) * (100.0 - d->lastPct)) / d->lastPct);
    }

    d->timeInfoLabel->setText(i18n("Elapsed: %1 | Estimated remaining: %2",
                                   formatDurationSec(totalSec),
                                   formatDurationSec(etaSec)));
}

void VidSlideFinalPage::slotDone(bool completed)
{
    d->uiTickTimer.stop();
    d->allowSystemSleep();
    d->progressBar->setValue(d->progressBar->maximum());
    d->progressBar->progressCompleted();
    d->complete = completed;

    if (d->totalTimer.isValid())
    {
        d->timeInfoLabel->setText(i18n("Elapsed: %1 | Estimated remaining: 00:00",
                                       formatDurationSec(d->totalTimer.elapsed() / 1000)));
    }

    if (!d->complete)
    {
        d->progressView->addEntry(i18n("Video Slideshow is not completed"),
                                  DHistoryView::WarningEntry);

        d->detailsText->show();
        d->detailsText->setText(d->encoder->encodingTraces());
        d->progressView->addEntry(i18n("See the video encoding trace below"),
                                  DHistoryView::WarningEntry);
    }
    else
    {
        d->progressView->addEntry(i18n("Video Slideshow completed."),
                                  DHistoryView::ProgressEntry);

        if (d->settings->outputPlayer != VidSlideSettings::NOPLAYER)
        {
            d->progressView->addEntry(i18n("Opening video stream in player..."),
                                      DHistoryView::ProgressEntry);

#ifdef HAVE_MEDIAPLAYER

            if (d->settings->outputPlayer == VidSlideSettings::INTERNAL)
            {


                VidPlayerDlg* const player = new VidPlayerDlg(d->settings->outputFile, this);
                player->show();
                player->resize(800, 600);


            }
            else

#endif
            {
                QDesktopServices::openUrl(QUrl::fromLocalFile(d->settings->outputFile));
            }
        }
    }

    Q_EMIT completeChanged();
}

bool VidSlideFinalPage::isComplete() const
{
    return d->complete;
}

} // namespace DigikamGenericVideoSlideShowPlugin

#include "moc_vidslidefinalpage.cpp"
