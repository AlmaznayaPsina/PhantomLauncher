// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-20.
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "minecraft/auth/AccountList.h"
#include "minecraft/auth/MinecraftAccount.h"

namespace {
bool writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}  // namespace

class AccountStorageTest : public QObject {
    Q_OBJECT

   private slots:
    void damagedFile_data()
    {
        QTest::addColumn<QByteArray>("contents");
        QTest::newRow("invalid JSON") << QByteArray("{");
        QTest::newRow("unknown version") << QByteArray(R"({"formatVersion":42,"accounts":[]})");
        QTest::newRow("missing array") << QByteArray(R"({"formatVersion":3})");
        QTest::newRow("invalid row") << QByteArray(R"({"formatVersion":3,"accounts":[{"type":"Offline"},{}]})");
    }

    void damagedFile()
    {
        QFETCH(QByteArray, contents);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = root.filePath("accounts.json");
        QVERIFY(writeFile(path, contents));
        AccountList accounts;
        QSignalSpy errors(&accounts, &AccountList::storageError);
        accounts.setListFilePath(path, true);
        QVERIFY(!accounts.loadList());
        QCOMPARE(errors.size(), 1);
        accounts.addAccount(MinecraftAccount::createOffline("SessionOnly"));
        QVERIFY(!accounts.saveList());
        QCOMPARE(readFile(path), contents);
    }

    void directoryConflict()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = root.filePath("accounts.json");
        QVERIFY(QDir().mkpath(path));
        const auto sentinel = QDir(path).filePath("existing-world.dat");
        QVERIFY(writeFile(sentinel, "keep"));
        AccountList accounts;
        accounts.setListFilePath(path, true);
        QVERIFY(!accounts.loadList());
        accounts.addAccount(MinecraftAccount::createOffline("SessionOnly"));
        QVERIFY(!accounts.saveList());
        QCOMPARE(readFile(sentinel), QByteArray("keep"));
    }

    void failedSaveAndBackupRecovery()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = root.filePath("accounts.json");
        const auto backup = path + ".bak";
        QByteArray existing;
        {
            AccountList accounts;
            accounts.setListFilePath(path, true);
            QVERIFY(accounts.loadList());
            const auto existingAccount = MinecraftAccount::createOffline("Existing");
            accounts.addAccount(existingAccount);
            accounts.setDefaultAccount(existingAccount);
            existing = readFile(path);
            QVERIFY(!existing.isEmpty());
            accounts.addAccount(MinecraftAccount::createOffline("Second"));
            QCOMPARE(readFile(backup), existing);
            QVERIFY(writeFile(path, "external change"));
            QSignalSpy errors(&accounts, &AccountList::storageError);
            accounts.addAccount(MinecraftAccount::createOffline("SessionOnly"));
            QCOMPARE(errors.size(), 1);
            QVERIFY(!accounts.saveList());
            QCOMPARE(readFile(path), QByteArray("external change"));
            QCOMPARE(readFile(backup), existing);
        }

        QVERIFY(QFile::remove(path));
        AccountList recovered;
        recovered.setListFilePath(path, true);
        QVERIFY(!recovered.loadList());
        QVERIFY(!recovered.saveList());
        QVERIFY(!QFile::exists(path));
        QVERIFY(QFile::copy(backup, path));
        QVERIFY(recovered.loadList());
        QCOMPARE(recovered.count(), 1);
        QVERIFY(recovered.defaultAccount());
        QCOMPARE(recovered.defaultAccount()->displayName(), QStringLiteral("Existing"));
        QVERIFY(recovered.saveList());
    }

    void backupWriteFailure()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = root.filePath("accounts.json");
        AccountList accounts;
        accounts.setListFilePath(path, true);
        QVERIFY(accounts.loadList());
        accounts.addAccount(MinecraftAccount::createOffline("Existing"));
        const auto existing = readFile(path);
        QVERIFY(!existing.isEmpty());
        QVERIFY(QDir().mkpath(path + ".bak"));
        QSignalSpy errors(&accounts, &AccountList::storageError);
        accounts.addAccount(MinecraftAccount::createOffline("Second"));
        QCOMPARE(errors.size(), 1);
        QCOMPARE(readFile(path), existing);
    }
};

QTEST_MAIN(AccountStorageTest)
#include "AccountStorage_test.moc"
