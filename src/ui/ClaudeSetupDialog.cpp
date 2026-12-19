#include "ui/ClaudeSetupDialog.h"

#include "automation/ClaudeDesktopConfig.h"
#include "ui/Theme.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

namespace clipforge {

namespace {

// What one can ask for, as a user would write it (any language works).
const char* const kExamples[] = {
    "Import C:\\Users\\me\\Videos\\demo.mp4 and put it on the timeline.",
    "Cut out everything between 1:20 and 1:45 and close the gap.",
    "Split the clip at 3:10 and delete the part before it.",
    "Add a yellow arrow callout pointing at the top right corner from 0:30 for 4 seconds.",
    "Add a title \"How to set up the app\" at the start, white text with a shadow.",
    "Fade the music in over 2 seconds and lower it to 30 % under my voice.",
    "Show me what the frame at 2:05 looks like.",
    "Make the project vertical for a YouTube Short and produce it.",
    "Save the project and produce a 1080p MP4 for YouTube.",
};

} // namespace

ClaudeSetupDialog::ClaudeSetupDialog(const QString& mcpPath, const QStringList& configPaths, QWidget* parent)
    : QDialog(parent), m_mcpPath(QDir::toNativeSeparators(mcpPath)), m_configPaths(configPaths) {
    setWindowTitle(tr("Edit with Claude (MCP)"));

    QStringList examples;
    for (const char* example : kExamples) {
        examples.append(QStringLiteral("<li>%1</li>").arg(QString::fromUtf8(example).toHtmlEscaped()));
    }
    auto* guide = new QLabel(this);
    guide->setObjectName(QStringLiteral("claudeGuide"));
    guide->setWordWrap(true);
    guide->setTextFormat(Qt::RichText);
    guide->setTextInteractionFlags(Qt::TextBrowserInteraction);
    guide->setOpenExternalLinks(true);
    guide->setText(tr("<h3>Edit your video by writing to Claude</h3>"
                      "<p>SillyClipforge comes with an MCP server, <b>sillyclipforge-mcp</b>. Once Claude Desktop knows about it, you "
                      "can ask Claude in plain words to import media, cut, move clips, add callouts, change the sound, "
                      "take snapshots and produce. Every change shows here live, and Ctrl+Z undoes it.</p>"
                      "<h4>Set it up once</h4>"
                      "<ol>"
                      "<li>Click <b>Add SillyClipforge to Claude Desktop</b> below.</li>"
                      "<li>Quit Claude Desktop completely (right-click its tray icon › Quit) and start it again.</li>"
                      "<li>In a new chat, the tools button (sliders icon) lists <b>sillyclipforge</b>. Claude asks before it "
                      "uses a tool the first time: allow it.</li>"
                      "</ol>"
                      "<h4>Then just write, for example</h4><ul>%1</ul>"
                      "<h4>Good to know</h4>"
                      "<ul>"
                      "<li>Claude starts SillyClipforge if it is not open, and works on the project that is open.</li>"
                      "<li>Times are on the timeline (minutes:seconds). Claude can call <i>get_state</i> to see the clips and "
                      "<i>snapshot</i> to look at a frame before it changes things.</li>"
                      "<li>Playback is not a tool: Claude never plays sound. Produce writes to ~/SillyClipforge unless you name a "
                      "file.</li>"
                      "<li>Claude Code: <code>claude mcp add sillyclipforge -- \"%2\"</code> (button below).</li>"
                      "</ul>")
                       .arg(examples.join(QString()), m_mcpPath.toHtmlEscaped()));

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->addWidget(guide);
    pageLayout->addStretch();
    scroll->setWidget(page);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("claudeStatus"));
    m_status->setWordWrap(true);

    m_add = new QPushButton(tr("Add SillyClipforge to Claude Desktop"), this);
    m_add->setObjectName(QStringLiteral("addToClaude"));
    connect(m_add, &QPushButton::clicked, this, [this] {
        const QString error = addToClaudeDesktop();
        if (!error.isEmpty()) {
            QMessageBox::warning(this, windowTitle(), error);
        } else {
            QMessageBox::information(this, windowTitle(),
                                     tr("Done. Quit Claude Desktop completely (tray icon › Quit) and start it again; then "
                                        "SillyClipforge's tools are there in a new chat."));
        }
    });
    auto* copyConfig = new QPushButton(tr("Copy configuration"), this);
    copyConfig->setToolTip(tr("The JSON to paste into claude_desktop_config.json by hand"));
    connect(copyConfig, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(ClaudeDesktopConfig::snippet(QLatin1String(ClaudeDesktopConfig::kServerName), m_mcpPath));
    });
    auto* copyCommand = new QPushButton(tr("Copy Claude Code command"), this);
    connect(copyCommand, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(QStringLiteral("claude mcp add sillyclipforge -- \"%1\"").arg(m_mcpPath));
    });

    auto* actions = new QHBoxLayout;
    actions->addWidget(m_add);
    actions->addWidget(copyConfig);
    actions->addWidget(copyCommand);
    actions->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(scroll, 1);
    layout->addWidget(m_status);
    layout->addLayout(actions);
    layout->addWidget(buttons);
    resize(720, 640);
    updateStatus();
}

QString ClaudeSetupDialog::addToClaudeDesktop() {
    if (!QFileInfo::exists(m_mcpPath)) {
        return tr("sillyclipforge-mcp was not found at %1. Build the app again.").arg(m_mcpPath);
    }
    QStringList errors;
    for (const QString& path : m_configPaths) {
        const QString error = ClaudeDesktopConfig::addServer(path, QLatin1String(ClaudeDesktopConfig::kServerName), m_mcpPath);
        if (!error.isEmpty()) {
            errors.append(error);
        } else {
            qInfo("claude: added sillyclipforge-mcp to %s", qPrintable(path));
        }
    }
    updateStatus();
    return errors.join(QLatin1Char('\n'));
}

bool ClaudeSetupDialog::isSetUp() const {
    return !m_configPaths.isEmpty() && std::all_of(m_configPaths.begin(), m_configPaths.end(), [this](const QString& path) {
        return ClaudeDesktopConfig::hasServer(path, QLatin1String(ClaudeDesktopConfig::kServerName), m_mcpPath);
    });
}

void ClaudeSetupDialog::updateStatus() {
    const QString file = m_configPaths.isEmpty() ? QString() : QDir::toNativeSeparators(m_configPaths.first());
    if (isSetUp()) {
        m_status->setText(tr("<span style='color:%1'>✔ Claude Desktop is set up</span> (%2). Restart Claude Desktop if "
                             "you have not since.")
                              .arg(Colors::accentLight.name(), file.toHtmlEscaped()));
        m_add->setText(tr("Set up again"));
    } else {
        m_status->setText(tr("Not set up in Claude Desktop yet (%1).").arg(file.toHtmlEscaped()));
    }
}

} // namespace clipforge
