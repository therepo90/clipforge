#include "automation/AutomationServer.h"

#include "automation/PipeConnection.h"

#include <QJsonDocument>
#include <QTest>
#include <QThread>
#include <QUuid>

using namespace clipforge;

namespace {

// A pipe name of its own per test, so tests never meet a running Clipforge or each other.
QString uniquePipe() { return QStringLiteral("clipforge-test-%1").arg(QUuid::createUuid().toString(QUuid::Id128)); }

AutomationResult echo(const QString& tool, const QJsonObject& arguments) {
    if (tool == QLatin1String("fail")) {
        return AutomationResult::failure(QStringLiteral("It failed"));
    }
    return {{{"tool", tool}, {"arguments", arguments}}, {}};
}

} // namespace

class AutomationServerTest : public QObject {
    Q_OBJECT

private slots:
    void answersARequestWithItsResult() {
        AutomationServer server(echo);

        const QJsonObject reply = QJsonDocument::fromJson(server.respond(R"({"id":4,"tool":"split","arguments":{"seconds":2}})")).object();

        QCOMPARE(reply["id"].toInt(), 4);
        QCOMPARE(reply["result"].toObject()["tool"].toString(), QStringLiteral("split"));
        QCOMPARE(reply["result"].toObject()["arguments"].toObject()["seconds"].toInt(), 2);
    }

    void answersAFailureWithItsError() {
        AutomationServer server(echo);

        const QJsonObject reply = QJsonDocument::fromJson(server.respond(R"({"id":5,"tool":"fail"})")).object();

        QCOMPARE(reply["error"].toString(), QStringLiteral("It failed"));
        QVERIFY(!reply.contains("result"));
    }

    void answersBrokenJsonWithAnError() {
        AutomationServer server(echo);

        QVERIFY(QJsonDocument::fromJson(server.respond("nonsense")).object().contains("error"));
    }

    void refusesAPipeAnotherAppListensOn() {
        const QString pipe = uniquePipe();
        AutomationServer first(echo);
        AutomationServer second(echo);

        QCOMPARE(first.listen(pipe), QString());
        QVERIFY(!second.listen(pipe).isEmpty());
    }

    // The bridge's blocking client against the app's server on a real pipe; the server runs on its own thread
    // with an event loop, as it does on the app's GUI thread.
    void carriesCallsOverThePipe() {
        const QString pipe = uniquePipe();
        QThread thread;
        auto* server = new AutomationServer(echo);
        server->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished, server, &QObject::deleteLater);
        thread.start();
        QString listenError = QStringLiteral("not run");
        QMetaObject::invokeMethod(server, [&] { listenError = server->listen(pipe); }, Qt::BlockingQueuedConnection);
        QCOMPARE(listenError, QString());

        PipeConnection connection(pipe, {});
        const AutomationResult first = connection.call(QStringLiteral("get_state"), {});
        const AutomationResult second = connection.call(QStringLiteral("fail"), {});

        thread.quit();
        thread.wait();
        QVERIFY2(first.ok(), qPrintable(first.error));
        QCOMPARE(first.value["tool"].toString(), QStringLiteral("get_state"));
        QCOMPARE(second.error, QStringLiteral("It failed"));
    }

    void reportsWhenNoAppIsThereToStart() {
        PipeConnection connection(uniquePipe(), {}, PipeConnection::Timeouts{.connectMs = 50});

        const AutomationResult result = connection.call(QStringLiteral("get_state"), {});

        QVERIFY(!result.ok());
        QVERIFY(result.error.contains(QStringLiteral("not running")));
    }
};

QTEST_GUILESS_MAIN(AutomationServerTest)
#include "AutomationServer.test.moc"
