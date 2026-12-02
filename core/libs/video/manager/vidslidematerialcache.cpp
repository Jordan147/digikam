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

#include "vidslidematerialcache.h"

// Qt includes

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// Local includes

#include "digikam_debug.h"

namespace Digikam
{

VidSlideMaterialCache::VidSlideMaterialCache(const QString& cacheRootDir)
    : m_cacheRootDir(cacheRootDir)
{
}

VidSlideMaterialCache::~VidSlideMaterialCache()
{
}

QString VidSlideMaterialCache::cacheRootDir() const
{
    return m_cacheRootDir;
}

QString VidSlideMaterialCache::entryDirPath(const QString& key) const
{
    return QDir(m_cacheRootDir).filePath(QLatin1String("mat_") + key);
}

QString VidSlideMaterialCache::transitionDirPath(const QString& transKey) const
{
    return QDir(m_cacheRootDir).filePath(QLatin1String("trans_") + transKey);
}

qint64 VidSlideMaterialCache::directoryBytes(const QString& dirPath) const
{
    qint64 total = 0;
    QDir dir(dirPath);

    if (!dir.exists())
    {
        return 0;
    }

    const QFileInfoList list = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);

    for (const QFileInfo& fi : list)
    {
        total += fi.size();
    }

    return total;
}

QString VidSlideMaterialCache::computeKey(const QString& kind,
                                          const QString& identifier,
                                          const QSize& outSize,
                                          int frames)
{
    const QString raw = QString::fromLatin1("%1|%2|%3x%4|%5")
                            .arg(kind)
                            .arg(identifier)
                            .arg(outSize.width())
                            .arg(outSize.height())
                            .arg(frames);

    return QString::fromLatin1(
        QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha1).toHex());
}

bool VidSlideMaterialCache::loadManifest()
{
    m_entries.clear();
    m_indexByKey.clear();

    if (m_cacheRootDir.isEmpty())
    {
        return false;
    }

    const QString manifestPath = QDir(m_cacheRootDir).filePath(QLatin1String("manifest.json"));
    QFile file(manifestPath);

    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!doc.isObject())
    {
        return false;
    }

    const QJsonArray arr = doc.object().value(QLatin1String("materials")).toArray();

    for (const QJsonValue& val : arr)
    {
        if (!val.isObject())
        {
            continue;
        }

        const QJsonObject obj = val.toObject();
        MaterialEntry entry;
        entry.key         = obj.value(QLatin1String("key")).toString();
        entry.kind        = obj.value(QLatin1String("kind")).toString();
        entry.label       = obj.value(QLatin1String("label")).toString();
        entry.sourcePath  = obj.value(QLatin1String("sourcePath")).toString();
        entry.sourceMtime = static_cast<qint64>(obj.value(QLatin1String("sourceMtime")).toDouble());
        entry.sourceSize  = static_cast<qint64>(obj.value(QLatin1String("sourceSize")).toDouble());
        entry.width       = obj.value(QLatin1String("width")).toInt();
        entry.height      = obj.value(QLatin1String("height")).toInt();
        entry.frameCount  = obj.value(QLatin1String("frameCount")).toInt();
        entry.cachedBytes = directoryBytes(entryDirPath(entry.key));

        if (!entry.key.isEmpty() && QDir(entryDirPath(entry.key)).exists())
        {
            m_indexByKey.insert(entry.key, m_entries.size());
            m_entries.append(entry);
        }
    }

    return true;
}

bool VidSlideMaterialCache::saveManifest() const
{
    if (m_cacheRootDir.isEmpty())
    {
        return false;
    }

    QDir root(m_cacheRootDir);

    if (!root.exists() && !root.mkpath(QLatin1String(".")))
    {
        return false;
    }

    QJsonArray arr;

    for (const MaterialEntry& entry : m_entries)
    {
        QJsonObject obj;
        obj.insert(QLatin1String("key"),         entry.key);
        obj.insert(QLatin1String("kind"),        entry.kind);
        obj.insert(QLatin1String("label"),       entry.label);
        obj.insert(QLatin1String("sourcePath"),  entry.sourcePath);
        obj.insert(QLatin1String("sourceMtime"), static_cast<double>(entry.sourceMtime));
        obj.insert(QLatin1String("sourceSize"),  static_cast<double>(entry.sourceSize));
        obj.insert(QLatin1String("width"),       entry.width);
        obj.insert(QLatin1String("height"),      entry.height);
        obj.insert(QLatin1String("frameCount"),  entry.frameCount);
        arr.append(obj);
    }

    QJsonObject rootObj;
    rootObj.insert(QLatin1String("version"),   1);
    rootObj.insert(QLatin1String("materials"), arr);

    QFile file(root.filePath(QLatin1String("manifest.json")));

    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }

    file.write(QJsonDocument(rootObj).toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

QList<VidSlideMaterialCache::MaterialEntry> VidSlideMaterialCache::entries() const
{
    return m_entries;
}

bool VidSlideMaterialCache::contains(const QString& key) const
{
    return m_indexByKey.contains(key);
}

void VidSlideMaterialCache::removeEntry(const QString& key)
{
    QDir(entryDirPath(key)).removeRecursively();

    if (!m_indexByKey.contains(key))
    {
        return;
    }

    const int idx = m_indexByKey.take(key);
    m_entries.removeAt(idx);

    for (int i = idx; i < m_entries.size(); ++i)
    {
        m_indexByKey[m_entries.at(i).key] = i;
    }
}

void VidSlideMaterialCache::pruneDiscarded(const QStringList& discardedKeys)
{
    for (const QString& key : discardedKeys)
    {
        removeEntry(key);
    }
}

bool VidSlideMaterialCache::hasValidPhoto(const QString& key,
                                          const QString& sourcePath,
                                          const QSize& outSize) const
{
    const int idx = m_indexByKey.value(key, -1);

    if (idx < 0 || idx >= m_entries.size())
    {
        return false;
    }

    const MaterialEntry& entry = m_entries.at(idx);

    if (entry.width != outSize.width() || entry.height != outSize.height())
    {
        return false;
    }

    if (!sourcePath.isEmpty())
    {
        const QFileInfo fi(sourcePath);

        if (!fi.exists() ||
            qAbs(fi.lastModified().toMSecsSinceEpoch() - entry.sourceMtime) > 2000 ||
            fi.size() != entry.sourceSize)
        {
            return false;
        }
    }

    const QDir dir(entryDirPath(key));
    const QString pngPath = dir.filePath(QLatin1String("framed.png"));
    const QString jpgPath = dir.filePath(QLatin1String("framed.jpg"));

    if (!QFileInfo::exists(pngPath))
    {
        return false;
    }

    if (!QFileInfo::exists(jpgPath))
    {
        const QImage img(pngPath);
        if (img.isNull() || !img.save(jpgPath, "JPEG"))
        {
            return false;
        }
    }

    return true;
}

QString VidSlideMaterialCache::photoJpegPath(const QString& key) const
{
    return QDir(entryDirPath(key)).filePath(QLatin1String("framed.jpg"));
}

QImage VidSlideMaterialCache::loadPhoto(const QString& key) const
{
    const QString imgPath = QDir(entryDirPath(key)).filePath(QLatin1String("framed.png"));
    return QImage(imgPath);
}

bool VidSlideMaterialCache::savePhoto(const QString& key,
                                      const QString& kind,
                                      const QString& label,
                                      const QString& sourcePath,
                                      const QSize& outSize,
                                      int frames,
                                      const QImage& img)
{
    if (m_cacheRootDir.isEmpty() || img.isNull())
    {
        return false;
    }

    const QString dirPath = entryDirPath(key);
    QDir dir(dirPath);

    if (!dir.exists() && !dir.mkpath(QLatin1String(".")))
    {
        return false;
    }

    const QString imgPath = dir.filePath(QLatin1String("framed.png"));
    const QString jpgPath = dir.filePath(QLatin1String("framed.jpg"));

    if (!img.save(imgPath, "PNG") || !img.save(jpgPath, "JPEG"))
    {
        return false;
    }

    MaterialEntry entry;
    entry.key        = key;
    entry.kind       = kind;
    entry.label      = label;
    entry.sourcePath = sourcePath;
    entry.width      = outSize.width();
    entry.height     = outSize.height();
    entry.frameCount = frames;

    if (!sourcePath.isEmpty())
    {
        const QFileInfo fi(sourcePath);
        entry.sourceMtime = fi.lastModified().toMSecsSinceEpoch();
        entry.sourceSize  = fi.size();
    }

    entry.cachedBytes = directoryBytes(dirPath);
    upsertEntry(entry);
    return true;
}

void VidSlideMaterialCache::upsertEntry(const MaterialEntry& entry)
{
    const int idx = m_indexByKey.value(entry.key, -1);

    if (idx >= 0 && idx < m_entries.size())
    {
        m_entries[idx] = entry;
        return;
    }

    m_indexByKey.insert(entry.key, m_entries.size());
    m_entries.append(entry);
}

bool VidSlideMaterialCache::hasValidVideoClip(const QString& key,
                                              const QString& sourcePath,
                                              const QSize& outSize,
                                              int frames) const
{
    const int idx = m_indexByKey.value(key, -1);

    if (idx < 0 || idx >= m_entries.size())
    {
        return false;
    }

    const MaterialEntry& entry = m_entries.at(idx);

    if (entry.width != outSize.width() ||
        entry.height != outSize.height() ||
        entry.frameCount != frames)
    {
        return false;
    }

    if (!sourcePath.isEmpty())
    {
        const QFileInfo fi(sourcePath);

        if (!fi.exists() ||
            qAbs(fi.lastModified().toMSecsSinceEpoch() - entry.sourceMtime) > 2000 ||
            fi.size() != entry.sourceSize)
        {
            return false;
        }
    }

    const QDir dir(entryDirPath(key));
    const bool hasFrames = QFileInfo::exists(dir.filePath(QLatin1String("frame_00000.jpg")));
    const bool hasMkv    = QFileInfo::exists(dir.filePath(QLatin1String("clip.mkv")));
    return (hasFrames || hasMkv) &&
           QFileInfo::exists(dir.filePath(QLatin1String("first.png"))) &&
           QFileInfo::exists(dir.filePath(QLatin1String("last.png")));
}

QString VidSlideMaterialCache::videoClipFile(const QString& key) const
{
    return QDir(entryDirPath(key)).filePath(QLatin1String("clip.mkv"));
}

QStringList VidSlideMaterialCache::videoFramePaths(const QString& key, int frames) const
{
    QStringList paths;
    const QDir dir(entryDirPath(key));

    for (int i = 0; i < frames; ++i)
    {
        const QString p = dir.filePath(QString::fromLatin1("frame_%1.jpg").arg(i, 5, 10, QLatin1Char('0')));

        if (QFileInfo::exists(p))
        {
            paths.append(p);
        }
    }

    return paths;
}

bool VidSlideMaterialCache::saveVideoFrames(const QString& key,
                                            const QString& label,
                                            const QString& sourcePath,
                                            const QSize& outSize,
                                            const QVector<QImage>& frames)
{
    if (m_cacheRootDir.isEmpty() || frames.isEmpty())
    {
        return false;
    }

    const QString dirPath = entryDirPath(key);
    QDir dir(dirPath);

    if (!dir.exists() && !dir.mkpath(QLatin1String(".")))
    {
        return false;
    }

    for (int i = 0; i < frames.size(); ++i)
    {
        const QString p = dir.filePath(QString::fromLatin1("frame_%1.jpg").arg(i, 5, 10, QLatin1Char('0')));

        if (!frames.at(i).save(p, "JPEG"))
        {
            return false;
        }
    }

    return saveVideoClipMeta(key, label, sourcePath, outSize, frames.size(),
                             frames.first(), frames.last());
}

QImage VidSlideMaterialCache::videoFirstFrame(const QString& key) const
{
    return QImage(QDir(entryDirPath(key)).filePath(QLatin1String("first.png")));
}

QImage VidSlideMaterialCache::videoLastFrame(const QString& key) const
{
    return QImage(QDir(entryDirPath(key)).filePath(QLatin1String("last.png")));
}

bool VidSlideMaterialCache::saveVideoClipMeta(const QString& key,
                                              const QString& label,
                                              const QString& sourcePath,
                                              const QSize& outSize,
                                              int frames,
                                              const QImage& firstFrame,
                                              const QImage& lastFrame)
{
    if (m_cacheRootDir.isEmpty())
    {
        return false;
    }

    const QString dirPath = entryDirPath(key);
    QDir dir(dirPath);

    if (!dir.exists() && !dir.mkpath(QLatin1String(".")))
    {
        return false;
    }

    if (!firstFrame.isNull() && !firstFrame.save(dir.filePath(QLatin1String("first.png")), "PNG"))
    {
        return false;
    }

    if (!lastFrame.isNull() && !lastFrame.save(dir.filePath(QLatin1String("last.png")), "PNG"))
    {
        return false;
    }

    MaterialEntry entry;
    entry.key        = key;
    entry.kind       = QLatin1String("video");
    entry.label      = label;
    entry.sourcePath = sourcePath;
    entry.width      = outSize.width();
    entry.height     = outSize.height();
    entry.frameCount = frames;

    if (!sourcePath.isEmpty())
    {
        const QFileInfo fi(sourcePath);
        entry.sourceMtime = fi.lastModified().toMSecsSinceEpoch();
        entry.sourceSize  = fi.size();
    }

    entry.cachedBytes = directoryBytes(dirPath);
    upsertEntry(entry);
    return true;
}

bool VidSlideMaterialCache::hasValidTransition(const QString& transKey) const
{
    const QDir dir(transitionDirPath(transKey));
    return dir.exists() && QFileInfo::exists(dir.filePath(QLatin1String("done.flag")));
}

QStringList VidSlideMaterialCache::transitionFramePaths(const QString& transKey) const
{
    QStringList paths;
    const QDir dir(transitionDirPath(transKey));

    if (!dir.exists())
    {
        return paths;
    }

    const QStringList files = dir.entryList(QStringList() << QLatin1String("t_*.jpg"),
                                            QDir::Files, QDir::Name);
    paths.reserve(files.size());

    for (const QString& f : files)
    {
        paths.append(dir.filePath(f));
    }

    return paths;
}

bool VidSlideMaterialCache::saveTransitionFrames(const QString& transKey,
                                                 const QVector<QImage>& frames)
{
    if (m_cacheRootDir.isEmpty() || frames.isEmpty())
    {
        return false;
    }

    const QString dirPath = transitionDirPath(transKey);
    QDir dir(dirPath);

    if (!dir.exists() && !dir.mkpath(QLatin1String(".")))
    {
        return false;
    }

    for (int i = 0; i < frames.size(); ++i)
    {
        const QString p = dir.filePath(QString::fromLatin1("t_%1.jpg").arg(i, 5, 10, QLatin1Char('0')));

        if (!frames.at(i).save(p, "JPEG"))
        {
            return false;
        }
    }

    QFile flag(dir.filePath(QLatin1String("done.flag")));

    if (flag.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        flag.write("1");
        flag.close();
    }

    return true;
}

} // namespace Digikam
