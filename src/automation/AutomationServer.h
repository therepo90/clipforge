#pragma once

#include "automation/AutomationModels.h"

#include <QHash>
#include <QObject>

#include <functional>

class QLocalServer;
class QLocalSocket;

namespace clipforge {

// The app's end of the automation pipe: a local server (a named pipe on Windows, a socket elsewhere) that only
// the same user can open. Reads one JSON request per line, runs it through the handler on this object's thread
// (the GUI thread in the app) and writes one JSON response per line (AutomationModels.h).
class AutomationServer final : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<AutomationResult(const QString& tool, const QJsonObject& arguments)>;

    explicit AutomationServer(Handler handler, QObject* parent = nullptr);
    ~AutomationServer() override;

    // Returns an error, empty on success. Fails when another app already listens on the name.
    QString listen(const QString& name);
    // The response line for a request line (without the newline); public for tests.
    QByteArray respond(const QByteArray& line) const;

private:
    void accept();
    void read(QLocalSocket* socket);

    Handler m_handler;
    QLocalServer* m_server = nullptr;
    QHash<QLocalSocket*, QByteArray> m_buffers;
};

} // namespace clipforge
