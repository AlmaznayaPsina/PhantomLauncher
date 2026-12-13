// Modified by Phantom Launcher on 2026-12-13.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDir>
#include <QImage>
#include <QList>
#include <QStringList>

class PhantomSkinStore {
   public:
    struct Entry {
        QString name;
        QImage image;
        QByteArray png;
        bool slim = false;
        QString id;
    };

    explicit PhantomSkinStore(const QString& directory) : m_directory(directory) {}
    bool load();
    const QList<Entry>& entries() const { return m_entries; }
    int selected() const { return m_selected; }
    QString error() const { return m_error; }

    bool select(int index);
    bool importFile(const QString& path);
    QStringList importFiles(const QStringList& paths);
    bool rename(int index, const QString& name);
    bool setSlim(int index, bool slim);
    bool remove(int index);
    bool exportFile(int index, const QString& path);

   private:
    bool validIndex(int index);
    bool readPng(const QString& path, Entry& entry);
    bool write(const QString& path, const QByteArray& data);
    bool save(const QList<Entry>& entries, int selected);
    QString imagePath(const Entry& entry) const { return m_directory.filePath(entry.id + ".png"); }
    QString manifest() const { return m_directory.filePath("collection.json"); }

    QDir m_directory;
    QList<Entry> m_entries;
    int m_selected = -1;
    QString m_error;
    bool m_loaded = false;
};
