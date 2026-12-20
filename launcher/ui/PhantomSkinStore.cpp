// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-13.
// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomSkinStore.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <utility>

bool PhantomSkinStore::readPng(const QString& path, Entry& entry)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Не удалось открыть файл.");
        return false;
    }

    // Bound input even if it grows while being read. Check dimensions before decoding.
    constexpr int maxSize = 8 * 1024 * 1024;
    entry.png = file.read(maxSize + 1);
    if (entry.png.size() > maxSize) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Файл больше 8 МБ.");
        return false;
    }
    QBuffer buffer(&entry.png);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "png");
    reader.setAutoDetectImageFormat(false);
    const auto size = reader.size();
    if ((size != QSize(64, 64) && size != QSize(64, 32)) ||
        !entry.png.endsWith(QByteArray::fromHex("0000000049454e44ae426082")) || !reader.read(&entry.image)) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Ожидается исправный PNG размером 64×64 или 64×32.");
        return false;
    }
    return true;
}

bool PhantomSkinStore::load()
{
    m_loaded = false;
    m_error.clear();
    QList<Entry> entries;
    int selected = -1;
    QFile file(manifest());
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) {
            m_error = file.errorString();
            return false;
        }
        const auto root = QJsonDocument::fromJson(file.readAll()).object();
        const auto skins = root["skins"].toArray();
        selected = root["selected"].toInt(-2);
        m_error = QCoreApplication::translate("PhantomSkinStore", "Повреждён список скинов.");
        if (!root["skins"].isArray() || (skins.isEmpty() ? selected != -1 : (selected < 0 || selected >= skins.size())))
            return false;

        QSet<QString> ids;
        for (const auto& value : skins) {
            const auto obj = value.toObject();
            Entry entry;
            entry.name = obj["name"].toString();
            entry.slim = obj["slim"].toBool();
            entry.id = obj["id"].toString();
            // Paths must be generated IDs, never user-supplied names.
            if (entry.name.trimmed().isEmpty() || !obj["slim"].isBool() || ids.contains(entry.id) ||
                QUuid(entry.id).toString(QUuid::WithoutBraces) != entry.id)
                return false;
            ids.insert(entry.id);
            if (!readPng(imagePath(entry), entry)) {
                m_error = entry.name + ": " + m_error;
                return false;
            }
            entries.append(entry);
        }
    }
    m_entries.swap(entries);
    m_selected = selected;
    m_loaded = true;
    m_error.clear();
    return true;
}

bool PhantomSkinStore::write(const QString& path, const QByteArray& data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        m_error = file.errorString();
        return false;
    }
    m_error.clear();
    return true;
}

bool PhantomSkinStore::save(const QList<Entry>& entries, int selected)
{
    QJsonArray skins;
    for (const auto& entry : entries)
        skins.append(QJsonObject{ { "name", entry.name }, { "id", entry.id }, { "slim", entry.slim } });
    const QJsonObject root{ { "skins", skins }, { "selected", selected } };
    if (!write(manifest(), QJsonDocument(root).toJson(QJsonDocument::Compact)))
        return false;
    m_entries = entries;
    m_selected = selected;
    return true;
}

bool PhantomSkinStore::validIndex(int index)
{
    if (!m_loaded)
        return false;
    if (index < 0 || index >= m_entries.size()) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Выберите скин.");
        return false;
    }
    m_error.clear();
    return true;
}

bool PhantomSkinStore::select(int index)
{
    return validIndex(index) && (index == m_selected || save(m_entries, index));
}

bool PhantomSkinStore::importFile(const QString& path)
{
    return importFiles({ path }).isEmpty();
}

QStringList PhantomSkinStore::importFiles(const QStringList& paths)
{
    if (!m_loaded)
        return { m_error };
    if (!m_directory.mkpath(".")) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Не удалось создать папку коллекции.");
        return { m_error };
    }

    QStringList errors;
    auto entries = m_entries;
    const int first = entries.size();
    for (const auto& path : paths) {
        Entry entry;
        const QFileInfo info(path);
        entry.name = info.completeBaseName().trimmed();
        if (entry.name.isEmpty())
            entry.name = QCoreApplication::translate("PhantomSkinStore", "Скин");
        entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!readPng(path, entry) || !write(imagePath(entry), entry.png)) {
            errors.append(info.fileName() + ": " + m_error);
            continue;
        }
        entries.append(entry);
    }
    if (entries.size() != first && !save(entries, first)) {
        for (auto i = first; i < entries.size(); ++i)
            QFile::remove(imagePath(entries.at(i)));
        errors.append(m_error);
    }
    return errors;
}

bool PhantomSkinStore::rename(int index, const QString& name)
{
    if (!validIndex(index))
        return false;
    if (name.trimmed().isEmpty()) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Введите название скина.");
        return false;
    }
    auto entries = m_entries;
    entries[index].name = name.trimmed();
    return save(entries, m_selected);
}

bool PhantomSkinStore::setSlim(int index, bool slim)
{
    if (!validIndex(index))
        return false;
    auto entries = m_entries;
    entries[index].slim = slim;
    return save(entries, m_selected);
}

bool PhantomSkinStore::remove(int index)
{
    if (!validIndex(index))
        return false;
    auto entries = m_entries;
    const auto removed = entries.takeAt(index);
    const int selected = index < m_selected || m_selected == entries.size() ? m_selected - 1 : m_selected;
    if (!save(entries, selected))
        return false;
    QFile::remove(imagePath(removed));
    return true;
}

bool PhantomSkinStore::exportFile(int index, const QString& path)
{
    if (!validIndex(index))
        return false;
    const QFileInfo target(path);
    if (target == QFileInfo(manifest()) || target.isSymLink()) {
        m_error = QCoreApplication::translate("PhantomSkinStore", "Выберите другой путь.");
        return false;
    }
    for (const auto& entry : std::as_const(m_entries)) {
        if (target == QFileInfo(imagePath(entry))) {
            m_error = QCoreApplication::translate("PhantomSkinStore", "Выберите путь вне коллекции.");
            return false;
        }
    }
    return write(path, m_entries.at(index).png);
}
