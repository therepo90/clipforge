// sillyclipforge-mcp: the MCP server an agent (e.g. Claude Code) starts over stdio. It passes tool calls to the
// SillyClipforge window on the user's automation pipe and starts SillyClipforge when it is not running.
//   claude mcp add sillyclipforge -- <build>\Release\sillyclipforge-mcp.exe

#include "automation/AutomationTools.h"
#include "automation/McpServer.h"
#include "automation/PipeConnection.h"

#include <QCoreApplication>
#include <QDir>

#include <cstdio>
#include <iostream>
#include <string>

#if defined(Q_OS_WIN)
#include <fcntl.h>
#include <io.h>
#endif

int main(int argc, char* argv[]) {
    QCoreApplication application(argc, argv);
#if defined(Q_OS_WIN)
    // Messages end with "\n", not "\r\n".
    _setmode(_fileno(stdout), _O_BINARY);
#endif
#if defined(Q_OS_MACOS)
    const QString app = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("SillyClipforge"));
#elif defined(Q_OS_WIN)
    const QString app = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("SillyClipforge.exe"));
#else
    const QString app = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("SillyClipforge"));
#endif
    clipforge::PipeConnection connection(clipforge::AutomationTools::defaultPipeName(), app);
    clipforge::McpServer server(connection);

    // stdout carries only protocol messages; anything else goes to stderr.
    std::string line;
    while (std::getline(std::cin, line)) {
        const QByteArray message = QByteArray::fromStdString(line).trimmed();
        if (message.isEmpty()) {
            continue;
        }
        if (const auto reply = server.handleLine(message)) {
            std::cout.write(reply->constData(), reply->size());
            std::cout << '\n' << std::flush;
        }
    }
    return 0;
}
