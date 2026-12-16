#include "core/AppLog.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace clipforge;

class AppLogTest final : public QObject {
    Q_OBJECT

private slots:
    void formatsALineWithTimeLevelAndThread() {
        const QDateTime time(QDate(2026, 12, 15), QTime(23, 35, 5, 123));
        QCOMPARE(AppLog::formatLine(QtWarningMsg, time, 0x1a2c, QStringLiteral("audio hung")),
                 QStringLiteral("2026-12-15 23:35:05.123 W [1a2c] audio hung"));
    }

    void writesQtMessagesToTheFile() {
        QTemporaryDir folder;
        QVERIFY(AppLog::install(folder.path()).isEmpty());
        qWarning("something failed: %d", 42);
        AppLog::uninstall();

        QFile file(folder.filePath(QLatin1String(AppLog::kFileName)));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll()).contains(QStringLiteral(" W [")));
        file.seek(0);
        QVERIFY(QString::fromUtf8(file.readAll()).contains(QStringLiteral("something failed: 42")));
    }

    void rotatesALargeFileOnOpen() {
        QTemporaryDir folder;
        QFile big(folder.filePath(QLatin1String(AppLog::kFileName)));
        QVERIFY(big.open(QIODevice::WriteOnly));
        big.write(QByteArray(AppLog::kMaxBytes + 10, 'x'));
        big.close();

        QVERIFY(AppLog::install(folder.path()).isEmpty());
        AppLog::write(QtInfoMsg, QStringLiteral("fresh"));
        AppLog::uninstall();

        QVERIFY(QFile::exists(folder.filePath(QLatin1String(AppLog::kPreviousFileName))));
        QVERIFY(QFileInfo(folder.filePath(QLatin1String(AppLog::kFileName))).size() < 200);
    }
};

QTEST_GUILESS_MAIN(AppLogTest)
#include "AppLog.test.moc"
