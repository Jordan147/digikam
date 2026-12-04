/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2015-04-13
 * Description : Generic process launcher with a capture of console output
 *
 * SPDX-FileCopyrightText: 2011-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "processlauncher.h"

// Qt includes

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QSharedPointer>
#include <QElapsedTimer>
#include <QProcessEnvironment>

// Local includes

#include "digikam_globals.h"
#include "digikam_debug.h"
#include "actionthreadbase.h"

namespace Digikam
{

class Q_DECL_HIDDEN ProcessLauncher::Private
{
public:

    Private() = default;

public:

    QSharedPointer<QProcess> process       = nullptr;
    QStringList              args;
    QString                  prog;
    QString                  dir;
    bool                     consoleTraces = true;
    bool                     successFlag   = false;
    int                      exitCode      = 0;
    int                      timeOut       = 30000;           ///< in milli-seconds;
    qint64                   elapsed       = 0;
    QString                  output;
    mutable QMutex           outputMutex;
};

ProcessLauncher::ProcessLauncher(QObject* const parent)
    : QThread(parent),
      d      (new Private)
{
}

ProcessLauncher::~ProcessLauncher()
{
    requestInterruption();

    if (isRunning())
    {
        wait(3000);
    }

    delete d;
}

void ProcessLauncher::setProgram(const QString& prog)
{
    d->prog = prog;
}

void ProcessLauncher::setArguments(const QStringList& args)
{
    d->args = args;
}

void ProcessLauncher::setWorkingDirectory(const QString& dir)
{
    d->dir = dir;
}

void ProcessLauncher::setTimeOut(int msecs)
{
    d->timeOut = msecs;
}

int ProcessLauncher::exitCode() const
{
    return d->exitCode;
}

QString ProcessLauncher::output() const
{
    QMutexLocker locker(&d->outputMutex);
    return d->output;
}

bool ProcessLauncher::success() const
{
    return d->successFlag;
}

qint64 ProcessLauncher::elapsedTime() const
{
    return d->elapsed;
}

void ProcessLauncher::setConsoleTraces(bool b)
{
    d->consoleTraces = b;
}

void ProcessLauncher::startProcess()
{
    start();
}

void ProcessLauncher::run()
{
    ActionThreadBase::setCurrentThreadName(QLatin1String("ProcessLauncher"));       // To customize thread name

    d->process.reset(new QProcess());
    d->process->setProcessChannelMode(QProcess::MergedChannels);
    d->process->setWorkingDirectory(d->dir);

    QProcessEnvironment env = adjustedEnvironmentForAppImage();
#ifdef Q_OS_MACOS
    if (!d->prog.isEmpty())
    {
        const QString libDir = QDir(QFileInfo(d->prog).absolutePath()).filePath(QLatin1String("../lib"));

        if (QFileInfo::exists(libDir))
        {
            const QString canonical = QDir(libDir).canonicalPath();
            const QString prev      = env.value(QLatin1String("DYLD_LIBRARY_PATH"));
            env.insert(QLatin1String("DYLD_LIBRARY_PATH"),
                       prev.isEmpty() ? canonical : (canonical + QLatin1Char(':') + prev));
        }
    }
#endif
    d->process->setProcessEnvironment(env);

    {
        QMutexLocker locker(&d->outputMutex);
        d->output.clear();
    }

    connect(d->process.data(), SIGNAL(readyRead()),
            this, SLOT(slotReadyRead()),
            Qt::DirectConnection);

    QElapsedTimer etimer;
    etimer.start();

    qCInfo(DIGIKAM_GENERAL_LOG) << "=== Starting process:" << d->prog << d->args;

    d->process->start(d->prog, d->args);

    if (d->process->waitForStarted(d->timeOut))
    {
        while (!d->process->waitForFinished(100))
        {
            if (isInterruptionRequested())
            {
                d->process->kill();
                d->process->waitForFinished(1000);
                break;
            }
        }

        slotReadyRead();

        d->successFlag = (d->process->exitStatus() == QProcess::NormalExit) && !isInterruptionRequested();
        d->elapsed     = etimer.elapsed();
        d->exitCode    = d->process->exitCode();

        qCInfo(DIGIKAM_GENERAL_LOG) << "=== Process execution is complete!";
        qCInfo(DIGIKAM_GENERAL_LOG) << "> Process exit code        :" << d->exitCode;
        qCInfo(DIGIKAM_GENERAL_LOG) << "> Process elapsed time (ms):" << d->elapsed;
    }
    else
    {
        qCWarning(DIGIKAM_GENERAL_LOG) << "=== Process execution failed!";
    }

    d->process.reset();

    Q_EMIT signalComplete(d->successFlag, d->exitCode);
}

void ProcessLauncher::slotReadyRead()
{
    if (d->process.isNull())
    {
        return;
    }

    QByteArray data = d->process->readAll();

    if (!data.isEmpty())
    {
        QString txt = QString::fromLocal8Bit(data.data(), data.size());

        {
            QMutexLocker locker(&d->outputMutex);
            d->output.append(txt);
        }

        Q_EMIT signalOutputChunk(txt);

        if (d->consoleTraces)
        {
            const auto list = txt.split(QLatin1Char('\n'));

            for (const QString& str : list)
            {
                if (!str.isEmpty())
                {
                    qCDebug(DIGIKAM_GENERAL_LOG).noquote() << str;
                }
            }
        }
    }
}

} // namespace Digikam

#include "moc_processlauncher.cpp"
