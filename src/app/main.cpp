#include "automation/AutomationTools.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>

extern "C" {
#include <libavutil/log.h>
}

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Clipforge"));
    // Where QSettings keeps preferences such as snapping.
    QApplication::setOrganizationName(QStringLiteral("Clipforge"));
    QApplication::setApplicationVersion(QStringLiteral(CLIPFORGE_VERSION));

    // FFmpeg logs every probe to stderr by default; failures are reported through ProbeResult instead.
    av_log_set_level(AV_LOG_ERROR);

    clipforge::Theme::apply(application);
    QApplication::setWindowIcon(clipforge::Icons::appIcon());

    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Screen recording and video editing."));
    arguments.addHelpOption();
    arguments.addPositionalArgument(QStringLiteral("media"), QStringLiteral("Media files to import into the Clip Bin."),
                                    QStringLiteral("[media...]"));
    arguments.process(application);

    // Agents drive this window through clipforge-mcp over the user's automation pipe.
    clipforge::MainWindow window({.automationPipe = clipforge::AutomationTools::defaultPipeName()});
    window.show();
    window.importFiles(arguments.positionalArguments());
    return QApplication::exec();
}
