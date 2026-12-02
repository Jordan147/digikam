/* ============================================================
 *
 * This file is a part of digiKam project
 * https://www.digikam.org
 *
 * Date        : 2026-12-01
 * Description : Material cache manager for video slideshow export.
 *
 * Copyright (C) 2017-2026 by Gilles Caulier <caulier dot gilles at gmail dot com>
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

#ifndef DIGIKAM_VIDSLIDE_MATERIAL_CACHE_H
#define DIGIKAM_VIDSLIDE_MATERIAL_CACHE_H

// Qt includes

#include <QHash>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

// Local includes

#include "digikam_export.h"

namespace Digikam
{

class DIGIKAM_EXPORT VidSlideMaterialCache
{
public:

    struct MaterialEntry
    {
        QString key;
        QString kind;        // "prologue", "preface", "photo", "video"
        QString label;       // Human-readable name (filename or title)
        QString sourcePath;
        qint64  sourceMtime = 0;
        qint64  sourceSize  = 0;
        int     width       = 0;
        int     height      = 0;
        int     frameCount  = 0;
        qint64  cachedBytes = 0;
    };

public:

    explicit VidSlideMaterialCache(const QString& cacheRootDir);
    ~VidSlideMaterialCache();

    QString cacheRootDir() const;

    bool loadManifest();
    bool saveManifest() const;

    QList<MaterialEntry> entries() const;
    bool contains(const QString& key) const;
    void removeEntry(const QString& key);
    void pruneDiscarded(const QStringList& discardedKeys);

    static QString computeKey(const QString& kind,
                              const QString& identifier,
                              const QSize& outSize,
                              int frames);

    bool   hasValidPhoto(const QString& key,
                         const QString& sourcePath,
                         const QSize& outSize) const;
    QString photoJpegPath(const QString& key) const;
    QImage loadPhoto(const QString& key) const;
    bool   savePhoto(const QString& key,
                     const QString& kind,
                     const QString& label,
                     const QString& sourcePath,
                     const QSize& outSize,
                     int frames,
                     const QImage& img);

    bool    hasValidVideoClip(const QString& key,
                              const QString& sourcePath,
                              const QSize& outSize,
                              int frames) const;
    QString videoClipFile(const QString& key) const;
    QStringList videoFramePaths(const QString& key, int frames) const;
    QImage  videoFirstFrame(const QString& key) const;
    QImage  videoLastFrame(const QString& key) const;
    bool    saveVideoFrames(const QString& key,
                            const QString& label,
                            const QString& sourcePath,
                            const QSize& outSize,
                            const QVector<QImage>& frames);
    bool    saveVideoClipMeta(const QString& key,
                              const QString& label,
                              const QString& sourcePath,
                              const QSize& outSize,
                              int frames,
                              const QImage& firstFrame,
                              const QImage& lastFrame);

    bool        hasValidTransition(const QString& transKey) const;
    QStringList transitionFramePaths(const QString& transKey) const;
    bool        saveTransitionFrames(const QString& transKey, const QVector<QImage>& frames);

private:

    QString entryDirPath(const QString& key) const;
    QString transitionDirPath(const QString& transKey) const;
    qint64  directoryBytes(const QString& dirPath) const;
    void    upsertEntry(const MaterialEntry& entry);

private:

    QString              m_cacheRootDir;
    QList<MaterialEntry> m_entries;
    QHash<QString, int>  m_indexByKey;
};

} // namespace Digikam

#endif // DIGIKAM_VIDSLIDE_MATERIAL_CACHE_H
