/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2009-09-08
 * Description : global macros, variables and flags - Bundle functions.
 *
 * SPDX-FileCopyrightText: 2009-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ============================================================ */

#include "digikam_globals_p.h"

#include <QFileInfo>
#include <QLocale>

#ifdef Q_OS_MACOS
#   include <mach-o/dyld.h>
#endif

#ifdef Q_OS_WIN
#   include <windows.h>
#endif

namespace Digikam
{

bool isRunningInAppImageBundle()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    if (
        env.contains(QLatin1String("APPIMAGE_ORIGINAL_LD_LIBRARY_PATH")) &&
        env.contains(QLatin1String("APPIMAGE_ORIGINAL_QT_PLUGIN_PATH"))  &&
        env.contains(QLatin1String("APPIMAGE_ORIGINAL_XDG_DATA_DIRS"))   &&
        env.contains(QLatin1String("APPIMAGE_ORIGINAL_PATH"))
       )
    {
        return true;
    }

    return false;
}

bool isRunningOnNativeKDE()
{

#ifdef Q_OS_LINUX

    const QByteArray xdgCurrentDesktop = qgetenv("XDG_CURRENT_DESKTOP");

    return (!isRunningInAppImageBundle() && (xdgCurrentDesktop.toUpper() == "KDE"));

#else

    return false;

#endif

}

bool isRunningOnMacOS()
{

#ifdef Q_OS_MACOS

    return true;

#else

    return false;

#endif

}

QProcessEnvironment adjustedEnvironmentForAppImage()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    // If we are running into AppImage bundle, switch env var to the right values.

    if (isRunningInAppImageBundle())
    {
        qCDebug(DIGIKAM_GENERAL_LOG) << "Adjusting environment variables for AppImage bundle";

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_LD_LIBRARY_PATH")).isEmpty())
        {
            env.insert(QLatin1String("LD_LIBRARY_PATH"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_LD_LIBRARY_PATH")));
        }
        else
        {
            env.remove(QLatin1String("LD_LIBRARY_PATH"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_QT_PLUGIN_PATH")).isEmpty())
        {
            env.insert(QLatin1String("QT_PLUGIN_PATH"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_QT_PLUGIN_PATH")));
        }
        else
        {
            env.remove(QLatin1String("QT_PLUGIN_PATH"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_DATA_DIRS")).isEmpty())
        {
            env.insert(QLatin1String("XDG_DATA_DIRS"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_DATA_DIRS")));
        }
        else
        {
            env.remove(QLatin1String("XDG_DATA_DIRS"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_LD_PRELOAD")).isEmpty())
        {
            env.insert(QLatin1String("LD_PRELOAD"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_LD_PRELOAD")));
        }
        else
        {
            env.remove(QLatin1String("LD_PRELOAD"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_PATH")).isEmpty())
        {
            env.insert(QLatin1String("PATH"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_PATH")));
        }
        else
        {
            env.remove(QLatin1String("PATH"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_KDE_FULL_SESSION")).isEmpty())
        {
            env.insert(QLatin1String("KDE_FULL_SESSION"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_KDE_FULL_SESSION")));
        }
        else
        {
            env.remove(QLatin1String("KDE_FULL_SESSION"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_DESKTOP_SESSION")).isEmpty())
        {
            env.insert(QLatin1String("DESKTOP_SESSION"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_DESKTOP_SESSION")));
        }
        else
        {
            env.remove(QLatin1String("DESKTOP_SESSION"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_CURRENT_DESKTOP")).isEmpty())
        {
            env.insert(QLatin1String("XDG_CURRENT_DESKTOP"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_CURRENT_DESKTOP")));
        }
        else
        {
            env.remove(QLatin1String("XDG_CURRENT_DESKTOP"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_SESSION_DESKTOP")).isEmpty())
        {
            env.insert(QLatin1String("XDG_SESSION_DESKTOP"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_XDG_SESSION_DESKTOP")));
        }
        else
        {
            env.remove(QLatin1String("XDG_SESSION_DESKTOP"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_MAGICK_CODER_MODULE_PATH")).isEmpty())
        {
            env.insert(QLatin1String("MAGICK_CODER_MODULE_PATH"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_MAGICK_CODER_MODULE_PATH")));
        }
        else
        {
            env.remove(QLatin1String("MAGICK_CODER_MODULE_PATH"));
        }

        if (!env.value(QLatin1String("APPIMAGE_ORIGINAL_MAGICK_CODER_FILTER_PATH")).isEmpty())
        {
            env.insert(QLatin1String("MAGICK_CODER_FILTER_PATH"),
                       env.value(QLatin1String("APPIMAGE_ORIGINAL_MAGICK_CODER_FILTER_PATH")));
        }
        else
        {
            env.remove(QLatin1String("MAGICK_CODER_FILTER_PATH"));
        }
    }
    else
    {
        // cppcheck-suppress knownConditionTrueFalse
        if (isRunningOnMacOS())
        {

#ifdef DK_APPLE_PACKAGE_HOMEBREW

                env.insert(QLatin1String("DK_MARIADB_DIR"),
                    macOSBundlePrefix() + QString::fromUtf8("lib/mariadb", -1));
                env.insert(QLatin1String("PATH"),
                    macOSBundlePrefix() + QString::fromUtf8("lib/mariadb/bin:", -1) + QString::fromLocal8Bit(qgetenv("PATH")));

#endif

        }
    }

    return env;
}

QString macOSBundlePrefix()
{

#ifdef DK_APPLE_PACKAGE_HOMEBREW

    return QCoreApplication::applicationDirPath() + QString::fromUtf8("/../");

#else

    return QString::fromUtf8("/Applications/digiKam.org/digikam.app/Contents/");

#endif

}

void unloadQtTranslationFiles(QApplication& app)
{
    // HACK: We try to remove all the translators installed by ECMQmLoader.
    // The reason is that it always load translations for the system locale
    // which interferes with our effort to handle override languages. Since
    // `en_US` (or `en`) strings are defined in code, the QTranslator doesn't
    // actually handle translations for them, so even if we try to install
    // a QTranslator loaded from `en`, the strings always get translated by
    // the system language QTranslator that ECMQmLoader installed instead
    // of the English one.

    // ECMQmLoader creates all QTranslator's parented to the active QApplication instance.

    QStringList list;
    QList<QTranslator*> translators = app.findChildren<QTranslator*>(QString(), Qt::FindDirectChildrenOnly);

    for (const auto& translator : std::as_const(translators))
    {
        app.removeTranslator(translator);
        list.append(QFileInfo(translator->filePath()).fileName());
    }

    qCDebug(DIGIKAM_GENERAL_LOG) << "Qt standard translations removed:" << translators.size()
                                 << ":" << list.join(QLatin1Char(' '));
}

void loadStdQtTranslationFiles(QApplication& app)
{
    QString transPath = QStandardPaths::locate(QStandardPaths::AppLocalDataLocation,
                                               QLatin1String("translations"),
                                               QStandardPaths::LocateDirectory);

    if (!transPath.isEmpty())
    {
        QString languagePath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                               QLatin1Char('/')                                                        +
                               QLatin1String("klanguageoverridesrc");

        qCDebug(DIGIKAM_GENERAL_LOG) << "Qt standard translations path:" << transPath;

        QLocale locale;

        if (!languagePath.isEmpty())
        {
            QSettings settings(languagePath, QSettings::IniFormat);
            settings.beginGroup(QLatin1String("Language"));
            QString language = settings.value(qApp->applicationName(), QString()).toString();
            settings.endGroup();

            if (!language.isEmpty())
            {
                QString languageName = language.split(QLatin1Char(':')).first();

                qCDebug(DIGIKAM_GENERAL_LOG) << "Language set to:" << languageName;

                locale = QLocale(languageName);
            }
        }

        const QStringList qtCatalogs =
        {
            QLatin1String("qt"),
            QLatin1String("qtbase"),
            QLatin1String("qt_help"),
            QLatin1String("qtdeclarative"),
            QLatin1String("qtquickcontrols"),
            QLatin1String("qtquickcontrols2"),
            QLatin1String("qtmultimedia"),
            QLatin1String("qtwebengine"),
        };

        for (const QString& catalog : std::as_const(qtCatalogs))
        {
            QTranslator* const translator = new QTranslator(&app);

            if (translator->load(locale, catalog, QLatin1String("_"), transPath))
            {
                qCDebug(DIGIKAM_GENERAL_LOG) << "Loaded Qt standard translations"
                                             << locale.name()
                                             << "from catalog"
                                             << catalog;

                app.installTranslator(translator);
            }
            else
            {
                delete translator;
            }
        }
    }
}

void loadEcmQtTranslationFiles(QApplication& app)
{
    // Load translations created by the ECMPoQmTools module.
    // This function is based on the code in:
    // https://invent.kde.org/frameworks/extra-cmake-modules/-/blob/master/modules/ECMQmLoader.cpp.in

    /**
     * Translation files have been verified with the DE i18n set located at:
     *
     * macOS:    /Applications/digikam.org/digikam.app/Contents/Resources/locale/de/LC_MESSAGES
     * AppImage: squashfs-root/usr/share/locale/de/LC_MESSAGES
     * Windows:  C:\Program Files\digiKam\data\locale\de\LC_MESSAGES
     *
     * Bundle:                                          macOS      AppImage    Windows
     *                                                  A  I        A  I        A  I
     * Legend:
     *    A = available (check with DE i18n set)
     *    I = included
     *    x = do not exists
     *    ? = to check
     */
    const QStringList ecmCatalogs =
    {
        QLatin1String("karchive6_qt"),          //      A  I        A  I        A  I
        QLatin1String("kauth6_qt"),             //      A  I        A  I        x
        QLatin1String("kbookmarks6_qt"),        //      A  I        A  I        A  I
        QLatin1String("kcodecs6_qt"),           //      A  I        A  I        A  I
        QLatin1String("kcompletion6_qt"),       //      A  I        A  I        A  I
        QLatin1String("kconfig6_qt"),           //      A  I        A  I        A  I
        QLatin1String("kcoreaddons6_qt"),       //      A  I        A  I        A  I
        QLatin1String("kdbusaddons6_qt"),       //      A  I        A  I        A  I
        QLatin1String("kglobalaccel6_qt"),      //      x           A  I        x
        QLatin1String("kitemviews6_qt"),        //      A  I        A  I        A  I
        QLatin1String("kjobwidgets6_qt"),       //      A  I        A  I        A  I
        QLatin1String("knotifications6_qt"),    //      A  I        A  I        A  I
        QLatin1String("kwidgetsaddons6_qt"),    //      A  I        A  I        A  I
        QLatin1String("kwindowsystem6_qt"),     //      A  I        A  I        A  I
        QLatin1String("solid6_qt"),             //      A  I        A  I        A  I
        QLatin1String("sonnet6_qt"),            //      A  I        A  I        A  I
    };

    /**
     * NOTE: these files handled by this function are .qm Qt formatted translation catalogs (Qt Compiled Translation Source File).
     * At the same place in the bundles, the .mo translations catalogs (Machine Objects)
     * are also present and do not need a special rules to be loaded in memory at run time
     * as it's done automatically in another place by the KDE framework.
     *
     * Typically list of .mo files present in the DE i18n catalog of the Qt6 AppImage bundle is listed below:
     *
     * breeze_kwin_deco.mo
     * digikam.mo
     * kconfigwidgets6.mo
     * kiconthemes6.mo
     * knotifyconfig6.mo
     * kservice6.mo
     * kxmlgui6.mo
     * breeze_style_config.mo
     * exiv2.mo
     * ki18n6.mo
     * kio6.mo
     * ksanecore.mo
     * ktextwidgets6.mo
     * libksane.mo
     */

    QStringList ecmLangs = KLocalizedString::languages();
    const QString langEn = QLatin1String("en");

    // Replace "en_US" with "en" because that's what we have in the locale dir.

    int indexOfEnUs      = ecmLangs.indexOf(QLatin1String("en_US"));

    if (indexOfEnUs != -1)
    {
        ecmLangs[indexOfEnUs] = langEn;
    }

    // We need to have "en" to the end of the list, because we explicitly
    // removed the "en" translators added by ECMQmLoader.
    // If "en" is already on the list, we truncate the ones after, because
    // "en" is the catch-all fallback that has the strings in code.

    int indexOfEn = ecmLangs.indexOf(langEn);

    if (indexOfEn != -1)
    {
        for (int i = (ecmLangs.size() - indexOfEn - 1) ; i > 0 ; i--)
        {
            ecmLangs.removeLast();
        }
    }
    else
    {
        ecmLangs.append(langEn);
    }

    // The last added one has the highest precedence, so we iterate the list backwards.

    QStringListIterator it(ecmLangs);
    it.toBack();

    while (it.hasPrevious())
    {
        const QString& localeDirName = it.previous();

        for (const auto& catalog : std::as_const(ecmCatalogs))
        {
            QString subPath    = QLatin1String("locale/")       +
                                 localeDirName                  +
                                 QLatin1String("/LC_MESSAGES/") +
                                 catalog                        +
                                 QLatin1String(".qm");

            const QString root = QLibraryInfo::path(QLibraryInfo::PrefixPath);

            // For AppImage transalotion files uses AppDataLocation.

            QString fullPath   = QStandardPaths::locate(QStandardPaths::AppDataLocation, subPath);

            if (fullPath.isEmpty())
            {
                // For distro builds probably still use GenericDataLocation, so check that too.

                fullPath = QStandardPaths::locate(QStandardPaths::GenericDataLocation, subPath);
            }

            if (fullPath.isEmpty())
            {
                // And, failing all, use the deps install folder

                fullPath = root + QLatin1String("/share/") + subPath;
            }

            if (!QFile::exists(fullPath))
            {
                continue;
            }

            QTranslator* const translator = new QTranslator(&app);

            if (translator->load(fullPath))
            {
                qCDebug(DIGIKAM_GENERAL_LOG) << "Loaded Qt ECM translations"
                                             << localeDirName
                                             << "from catalog"
                                             << catalog;

                translator->setObjectName(QString::fromUtf8("QTranslator.%1.%2").arg(localeDirName, catalog));
                app.installTranslator(translator);
            }
            else
            {
                delete translator;
            }
        }
    }
}

void installQtTranslationFiles(QApplication& app)
{

#if defined Q_OS_WIN || defined Q_OS_MACOS

    bool installTranslations = true;

#else

    bool installTranslations = isRunningInAppImageBundle();

#endif

    if (installTranslations)
    {
        unloadQtTranslationFiles(app);
        loadStdQtTranslationFiles(app);
        loadEcmQtTranslationFiles(app);
    }
}

void setupLocaleEnvironmentPreApp(const char* const appName, const char* const argv0)
{
    auto isCLocale = [](const QByteArray& val) -> bool
    {
        return (val == "C" || val == "C.UTF-8" || val == "C.utf8" || val == "POSIX");
    };

    if (isCLocale(qgetenv("LC_ALL")))
    {
        qunsetenv("LC_ALL");
    }

    if (isCLocale(qgetenv("LC_MESSAGES")))
    {
        qunsetenv("LC_MESSAGES");
    }

    if (isCLocale(qgetenv("LANG")))
    {
        qunsetenv("LANG");
    }

    if (isCLocale(qgetenv("LC_CTYPE")))
    {
        qunsetenv("LC_CTYPE");
    }

    QString exeDir;

#ifdef Q_OS_MACOS

    char exeBuf[4096] = { 0 };
    uint32_t bufSize  = sizeof(exeBuf);

    if (_NSGetExecutablePath(exeBuf, &bufSize) == 0)
    {
        exeDir = QFileInfo(QFile::decodeName(exeBuf)).absolutePath();
    }

#elif defined(Q_OS_WIN)

    wchar_t exeBuf[4096] = { 0 };
    const DWORD len      = GetModuleFileNameW(nullptr, exeBuf, 4096);

    if ((len > 0) && (len < 4096))
    {
        exeDir = QFileInfo(QString::fromWCharArray(exeBuf, static_cast<int>(len))).absolutePath();
    }

#else

    const QString procExe = QFileInfo(QLatin1String("/proc/self/exe")).symLinkTarget();

    if (!procExe.isEmpty())
    {
        exeDir = QFileInfo(procExe).absolutePath();
    }

#endif

    if (exeDir.isEmpty() && argv0 && *argv0)
    {
        exeDir = QFileInfo(QFile::decodeName(argv0)).absolutePath();
    }

    if (!exeDir.isEmpty())
    {
        const QStringList shareCandidates =
        {
            QDir::cleanPath(exeDir + QLatin1String("/../Resources")),
            QDir::cleanPath(exeDir + QLatin1String("/../share")),
            QDir::cleanPath(exeDir + QLatin1String("/../../../share")),
            QDir::cleanPath(exeDir + QLatin1String("/share")),
            exeDir
        };

        QStringList dataDirs;
        const QByteArray curXdg = qgetenv("XDG_DATA_DIRS");

        if (!curXdg.isEmpty())
        {
            dataDirs = QString::fromUtf8(curXdg).split(QLatin1Char(':'), Qt::SkipEmptyParts);
        }

        for (const QString& candidate : shareCandidates)
        {
            if (QDir(candidate + QLatin1String("/locale")).exists() && !dataDirs.contains(candidate))
            {
                dataDirs.prepend(candidate);
            }
        }

        if (!dataDirs.isEmpty())
        {
            qputenv("XDG_DATA_DIRS", dataDirs.join(QLatin1Char(':')).toUtf8());
        }
    }

    const QStringList cfgCandidates =
    {
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/klanguageoverridesrc"),
        QDir::homePath() + QLatin1String("/.config/klanguageoverridesrc")
    };

    const QString appKey = (appName && *appName) ? QString::fromLatin1(appName) : QLatin1String("digikam");

    for (const QString& cfgPath : cfgCandidates)
    {
        if (QFileInfo::exists(cfgPath))
        {
            QSettings langCfg(cfgPath, QSettings::IniFormat);
            langCfg.beginGroup(QLatin1String("Language"));
            QString langVal = langCfg.value(appKey, QString()).toString();

            if (langVal.isEmpty() && (appKey != QLatin1String("digikam")))
            {
                langVal = langCfg.value(QLatin1String("digikam"), QString()).toString();
            }

            langCfg.endGroup();

            if (!langVal.isEmpty())
            {
                const QStringList langs = langVal.split(QLatin1Char(':'), Qt::SkipEmptyParts);

                if (!langs.isEmpty())
                {
                    qputenv("LANGUAGE", langs.join(QLatin1Char(':')).toUtf8());
                    KLocalizedString::setLanguages(langs);
                    QLocale::setDefault(QLocale(langs.constFirst()));
                }

                break;
            }
        }
    }

    if (qgetenv("LANGUAGE").isEmpty())
    {
        QStringList mappedLangs;
        const QStringList uiLangs = QLocale::system().uiLanguages();

        for (QString lang : uiLangs)
        {
            if (lang.startsWith(QLatin1String("zh-Hant"), Qt::CaseInsensitive) ||
                lang.compare(QLatin1String("zh-TW"), Qt::CaseInsensitive) == 0 ||
                lang.compare(QLatin1String("zh-HK"), Qt::CaseInsensitive) == 0)
            {
                lang = QLatin1String("zh_TW");
            }
            else if (lang.startsWith(QLatin1String("zh-Hans"), Qt::CaseInsensitive) ||
                     lang.compare(QLatin1String("zh-CN"), Qt::CaseInsensitive) == 0)
            {
                lang = QLatin1String("zh_CN");
            }
            else
            {
                lang.replace(QLatin1Char('-'), QLatin1Char('_'));
            }

            if (!lang.isEmpty() && !mappedLangs.contains(lang))
            {
                mappedLangs.append(lang);
            }
        }

        if (!mappedLangs.isEmpty())
        {
            qputenv("LANGUAGE", mappedLangs.join(QLatin1Char(':')).toUtf8());
            KLocalizedString::setLanguages(mappedLangs);
            QLocale::setDefault(QLocale(mappedLangs.constFirst()));
        }
    }

    if (qgetenv("LANG").isEmpty())
    {
        const QByteArray envLang = qgetenv("LANGUAGE");
        QString sysLocale        = QLocale::system().name();

        if (envLang.startsWith("zh_TW") || sysLocale.startsWith(QLatin1String("zh_Hant"), Qt::CaseInsensitive))
        {
            sysLocale = QLatin1String("zh_TW");
        }
        else if (envLang.startsWith("zh_CN") || sysLocale.startsWith(QLatin1String("zh_Hans"), Qt::CaseInsensitive))
        {
            sysLocale = QLatin1String("zh_CN");
        }
        else if (sysLocale != QLatin1String("zh_TW") && sysLocale != QLatin1String("zh_CN"))
        {
            sysLocale = QLatin1String("en_US");
        }

        qputenv("LANG", (sysLocale + QLatin1String(".UTF-8")).toUtf8());
    }

#ifdef Q_OS_MACOS

    if (qgetenv("LC_CTYPE").isEmpty())
    {
        qputenv("LC_CTYPE", "UTF-8");
    }

#endif
}

void setupKdeDomainLocaleDirs()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList localeCandidates =
    {
        QDir::cleanPath(appDir + QLatin1String("/../Resources/locale")),
        QDir::cleanPath(appDir + QLatin1String("/../share/locale")),
        QDir::cleanPath(appDir + QLatin1String("/../../../share/locale")),
        QDir::cleanPath(appDir + QLatin1String("/locale"))
    };

    QString localeDir;

    for (const QString& candidate : localeCandidates)
    {
        if (QDir(candidate).exists())
        {
            localeDir = candidate;
            break;
        }
    }

    if (!localeDir.isEmpty())
    {
        static const char* const domains[] =
        {
            "digikam",
            "kxmlgui6",
            "kconfigwidgets6",
            "kio6",
            "ktextwidgets6",
            "kiconthemes6",
            "ki18n6",
            "kservice6",
            "kparts6",
            "kcmutils6",
            "knotifyconfig6",
            "kcolorscheme6",
            "libkpackage6"
        };

        for (const char* const dom : domains)
        {
            KLocalizedString::addDomainLocaleDir(QByteArray(dom), localeDir);
        }
    }

    const QByteArray curLang = qgetenv("LANGUAGE");

    if (!curLang.isEmpty())
    {
        const QStringList langs = QString::fromUtf8(curLang).split(QLatin1Char(':'), Qt::SkipEmptyParts);

        if (!langs.isEmpty())
        {
            KLocalizedString::setLanguages(langs);
        }
    }
}

void setMacOSEnvironment()
{
    // Safety check

    // cppcheck-suppress knownConditionTrueFalse
    if (isRunningOnMacOS())
    {

#ifdef DK_APPLE_PACKAGE_HOMEBREW

        qputenv("MAGICK_CODER_MODULE_PATH", (macOSBundlePrefix() + QString::fromUtf8("lib/ImageMagick/modules-Q16HDRI/coders", -1)).toUtf8());
        qputenv("MAGICK_CODER_FILTER_PATH", (macOSBundlePrefix() + QString::fromUtf8("lib/ImageMagick/modules-Q16HDRI/filters", -1)).toUtf8());
        qputenv("PATH", (macOSBundlePrefix() + QString::fromUtf8("bin:", -1) + QString::fromLocal8Bit(qgetenv("PATH"))).toUtf8());

#else // Macports

        // Libgphoto2 drivers
        qputenv("CAMLIBS", (macOSBundlePrefix() + QString::fromUtf8(("/lib/libgphoto2"),      -1)).toUtf8());
        qputenv("IOLIBS",  (macOSBundlePrefix() + QString::fromUtf8(("/lib/libgphoto2_port"), -1)).toUtf8());

#endif

    }
}

void setWindowsEnvironment(QApplication& app)
{
    qputenv("MAGICK_CODER_MODULE_PATH", app.applicationDirPath().toUtf8());
    qputenv("MAGICK_CODER_FILTER_PATH", app.applicationDirPath().toUtf8());

}

void setAudioBackendEnvironment()
{

#if defined Q_OS_LINUX

    if (!qEnvironmentVariableIsSet("QT_AUDIO_BACKEND"))
    {
        // On PipeWire systems Qt >= 6.10 defaults to its native PipeWire
        // audio backend, whose asynchronous format enumeration can fail
        // for sinks owned by other PipeWire clients (for example
        // module-filter-chain effect sinks): the affected outputs then
        // never appear in QMediaDevices::audioOutputs(), so they are
        // missing from the audio output selection of the media player
        // (QTBUG-143570). The PulseAudio backend enumerates the same
        // devices through pipewire-pulse without this defect, so prefer
        // it until the Qt issue is fixed.

        qputenv("QT_AUDIO_BACKEND", "pulseaudio");
    }

#endif

}

void delayForRemoteDebuging(int delaySecs)
{
    const QByteArray remoteDebug = qgetenv("DIGIKAM_REMOTE_DEBUG");

    if (remoteDebug.toUpper() == "ON")
    {
        qDebug() << "Waiting" << delaySecs << "seconds for remote debugging...";
        qDebug() << "Current process ID         :" << qApp->applicationPid();
        qDebug() << "Current process binary path:" << qApp->applicationFilePath();

#ifndef Q_OS_WIN

        QString appImageGDBOpt1;
        QString appImageGDBOpt2;

        if (isRunningInAppImageBundle())
        {
            appImageGDBOpt1 = QString::fromUtf8("-ex \"set sysroot %1/../..\"").arg(qApp->applicationDirPath());
            appImageGDBOpt2 = QString::fromUtf8("-ex \"set solib-search-path %1/../lib\"").arg(qApp->applicationDirPath());
        }

        qDebug() << "Command line to attach GDB :"
                 << "sudo gdb" << qApp->applicationFilePath()                   // Absolute path to the binary.
                               << "-p"<< qApp->applicationPid()                 // Process PID.
                               << "-ex \"catch throw\""                         // Handle the C++ exceptions.
                               << appImageGDBOpt1.toUtf8().constData()          // Extra option for AppImage: sandboxed area root path.
                               << appImageGDBOpt2.toUtf8().constData()          // Extra option for AppImage: internal path to shared libs.
                               << "-ex c"                                       // Continue the execution.
        ;

#endif

        QTime dwellTime = QTime::currentTime().addSecs(delaySecs);
        int diff        = 0;
        QElapsedTimer etimer;
        etimer.start();

        do
        {
            diff = QTime::currentTime().secsTo(dwellTime);

            if (etimer.elapsed() > 1000)
            {
                printf("Countdown: %i  \r", diff);
                fflush(stdout);
                QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                etimer.restart();
            }
        }
        while (diff > 0);
    }
}

bool detectKDEDesktopIsRunning()
{
    const QByteArray xdgCurrentDesktop = qgetenv("XDG_CURRENT_DESKTOP");

    if (!xdgCurrentDesktop.isEmpty())
    {
        return (xdgCurrentDesktop.toUpper() == "KDE");
    }

    // Classic fallbacks

    if (!qEnvironmentVariableIsEmpty("KDE_FULL_SESSION"))
    {
        return true;
    }

    return false;
}

} // namespace Digikam
