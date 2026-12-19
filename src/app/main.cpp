#include "app/CrashGuard.h"
#include "automation/AutomationTools.h"
#include "core/AppLog.h"
#include "media/FfmpegLog.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/Workspace.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QSettings>
#include <QSysInfo>

namespace {

// Before the rename to SillyClipforge (ADR 0018) preferences and recent projects were kept under "Clipforge";
// copy them once so the user finds them again.
void takeOverLegacySettings() {
    QSettings settings;
    if (!settings.allKeys().isEmpty()) {
        return;
    }
    const QSettings legacy(QStringLiteral("Clipforge"), QStringLiteral("Clipforge"));
    for (const QString& key : legacy.allKeys()) {
        settings.setValue(key, legacy.value(key));
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SillyClipforge"));
    // Where QSettings keeps preferences such as snapping.
    QApplication::setOrganizationName(QStringLiteral("SillyClipforge"));
    QApplication::setApplicationVersion(QStringLiteral(CLIPFORGE_VERSION));
    takeOverLegacySettings();

    // Everything that goes wrong lands in ~/SillyClipforge/logs: the log, crash and hang dumps.
    const QString logFolder = QDir(clipforge::Workspace::folder()).filePath(QStringLiteral("logs"));
    clipforge::AppLog::install(logFolder);
    clipforge::CrashGuard crashGuard(logFolder);
    // FFmpeg logs every probe to stderr by default; only its errors go to the log.
    clipforge::FfmpegLog::install();
    qInfo("SillyClipforge %s started (Qt %s, %s, %s)", CLIPFORGE_VERSION, qVersion(),
          qPrintable(QSysInfo::prettyProductName()),
          qPrintable(QSysInfo::currentCpuArchitecture()));

    clipforge::Theme::apply(application);
    QApplication::setWindowIcon(clipforge::Icons::appIcon());

    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Screen recording and video editing."));
    arguments.addHelpOption();
    arguments.addPositionalArgument(QStringLiteral("media"), QStringLiteral("Media files to import into the Clip Bin."),
                                    QStringLiteral("[media...]"));
    arguments.process(application);

    // Agents drive this window through sillyclipforge-mcp over the user's automation pipe.
    clipforge::MainWindow window({.automationPipe = clipforge::AutomationTools::defaultPipeName()});
    window.show();
    window.importFiles(arguments.positionalArguments());
    const int code = QApplication::exec();
    qInfo("SillyClipforge exits with code %d", code);
    return code;
}
