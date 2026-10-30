#include "ui/Theme.h"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace clipforge {

namespace {

// Widgets are told apart by object name (setObjectName) where one class plays several roles.
const char* kStyleSheet = R"(
* { outline: none; }
QMainWindow, QDialog { background: %window%; }
QToolTip { background: %deep%; color: %text%; border: 1px solid %border%; padding: 5px 8px; border-radius: 4px; }

QMenuBar { background: %window%; color: %text%; padding: 2px 4px; }
QMenuBar::item { padding: 4px 10px; border-radius: 4px; }
QMenuBar::item:selected { background: %hover%; }
QMenu { background: %panel%; color: %text%; border: 1px solid %border%; padding: 4px; }
QMenu::item { padding: 6px 28px 6px 24px; border-radius: 4px; }
QMenu::item:selected { background: %accent%; color: white; }
QMenu::item:disabled { color: %textDim%; }
QMenu::separator { height: 1px; background: %border%; margin: 4px 8px; }

QToolBar#mainToolBar { background: qlineargradient(y1:0, y2:1, stop:0 %raised%, stop:1 %window%);
                       border: none; border-bottom: 1px solid %shadow%; padding: 4px 8px; spacing: 6px; }
QToolBar#mainToolBar QToolButton { color: %text%; padding: 5px 12px; border-radius: 6px; font-weight: 600; }
QToolBar#mainToolBar QToolButton:hover { background: %hover%; }
QToolBar#mainToolBar QToolButton:disabled { color: %textDim%; }
QToolBar#mainToolBar QToolButton#produceButton { background: %produce%; color: white; }
QToolBar#mainToolBar QToolButton#produceButton:hover { background: #38c98b; }

QSplitter::handle { background: %shadow%; }
QSplitter::handle:horizontal { width: 3px; }
QSplitter::handle:vertical { height: 3px; }

QWidget#toolPages, QListWidget#clipBin { background: %panel%; border: none; }
QWidget#toolTabs { background: qlineargradient(y1:0, y2:1, stop:0 %raised%, stop:1 %window%); border-top: 1px solid %shadow%; }
QToolButton#toolTab { color: %textMuted%; border: none; border-radius: 6px; padding: 4px 6px; font-size: 11px; }
QToolButton#toolTab:hover { background: %hover%; color: %text%; }
QToolButton#toolTab:checked { background: %deep%; color: white; border-bottom: 2px solid %accent%; }
QToolButton#toolTab:disabled { color: %textDim%; }

QListWidget#clipBin { color: %text%; padding: 6px; }
QWidget#clipBinPage, QScrollArea#clipBinScroll { background: %panel%; }
QToolButton#groupHeader { background: %raised%; color: %text%; border: none; border-radius: 6px; padding: 6px 10px; font-weight: 600; text-align: left; }
QToolButton#groupHeader:hover { background: %hover%; }
QToolButton#groupHeader:!checked { color: %textMuted%; }
QToolButton#newGroupZone { background: transparent; color: %textMuted%; border: 1px dashed %border%; border-radius: 6px; padding: 10px; }
QToolButton#newGroupZone:hover { color: %text%; border-color: %accent%; }
QToolButton#groupHeader[dropHover="true"], QToolButton#newGroupZone[dropHover="true"] { background: %accent%; color: white; border-color: %accent%; }
QListWidget#clipBin::item { border-radius: 6px; padding: 4px; color: %text%; }
QListWidget#clipBin::item:hover { background: %raised%; }
QListWidget#clipBin::item:selected { background: %accent%; color: white; }

QWidget#previewHeader, QWidget#timelineToolbar { background: %window%; border-bottom: 1px solid %shadow%; }
QLabel#previewTitle { color: %text%; font-weight: 600; }
QToolButton#previewInfo { color: %textMuted%; background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 2px 8px; }
QToolButton#previewInfo:hover { color: %text%; border-color: %border%; background: %hover%; }
QWidget#transport { background: qlineargradient(y1:0, y2:1, stop:0 %raised%, stop:1 %window%); border-top: 1px solid %shadow%; }
QToolButton#transportButton { border: none; border-radius: 15px; padding: 4px; }
QToolButton#transportButton:hover { background: %hover%; }
QToolButton#playButton { border: none; border-radius: 20px; background: %accent%; padding: 6px; }
QToolButton#playButton:hover { background: %accentLight%; }
QLabel#timeDisplay { background: %deep%; color: %text%; border: 1px solid %border%; border-radius: 6px;
                     padding: 4px 10px; font-family: Consolas, "Cascadia Mono", monospace; font-size: 13px; }

QToolButton#editButton { border: none; border-radius: 5px; padding: 5px; }
QToolButton#editButton:hover { background: %hover%; }
QToolButton#editButton:disabled { background: transparent; }
QToolButton#editButton:checked { background: %deep%; border: 1px solid %accent%; }
QToolButton#addTrackButton { background: %raised%; border: 1px solid %border%; border-radius: 5px; color: %text%; font-weight: bold; }
QToolButton#addTrackButton:hover { background: %accent%; color: white; }

QPushButton { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 6px; padding: 6px 14px; }
QPushButton:hover { background: %hover%; }
QPushButton:default, QPushButton#primary { background: %accent%; border-color: %accent%; color: white; }
QPushButton:default:hover, QPushButton#primary:hover { background: %accentLight%; }
QLineEdit, QComboBox { background: %deep%; color: %text%; border: 1px solid %border%; border-radius: 6px; padding: 6px 8px;
                       selection-background-color: %accent%; }
QLineEdit:focus, QComboBox:focus { border-color: %accent%; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox QAbstractItemView { background: %panel%; color: %text%; selection-background-color: %accent%; border: 1px solid %border%; }
QTreeWidget { background: %panel%; color: %text%; border: 1px solid %border%; border-radius: 6px; alternate-background-color: %window%; }
QHeaderView::section { background: %raised%; color: %textMuted%; border: none; padding: 6px; }

QSlider::groove:horizontal { height: 4px; background: %deep%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %accent%; border-radius: 2px; }
QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: %text%; }
QSlider::handle:horizontal:hover { background: white; }

QScrollBar:horizontal { height: 10px; background: %deep%; margin: 0; }
QScrollBar:vertical { width: 10px; background: %deep%; margin: 0; }
QScrollBar::handle { background: %hover%; border-radius: 4px; margin: 2px; min-width: 30px; min-height: 30px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }

QStatusBar { background: %window%; color: %textMuted%; border-top: 1px solid %shadow%; }
QProgressBar { background: %deep%; border: 1px solid %border%; border-radius: 6px; text-align: center; color: %text%; height: 18px; }
QProgressBar::chunk { background: %accent%; border-radius: 5px; }
QLabel { color: %text%; }
QLabel#hint { color: %textMuted%; }
QLabel#section { color: %textDim%; font-size: 11px; font-weight: 700; letter-spacing: 1px; }
QToolButton#galleryButton { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 8px; padding: 4px; font-size: 11px; }
QToolButton#galleryButton:hover { background: %hover%; border-color: %accent%; }
QToolButton#galleryButton:pressed { background: %accent%; color: white; }
QToolButton#styleToggle { background: %deep%; color: %text%; border: 1px solid %border%; border-radius: 6px; }
QToolButton#styleToggle:checked { background: %accent%; border-color: %accent%; color: white; }
QScrollArea#calloutsScroll, QScrollArea#calloutsScroll > QWidget > QWidget { background: %panel%; }
QPlainTextEdit, QSpinBox, QDoubleSpinBox { background: %deep%; color: %text%; border: 1px solid %border%; border-radius: 6px; padding: 4px 6px; selection-background-color: %accent%; }
QPlainTextEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border-color: %accent%; }
)";

QString styleSheet() {
    QString sheet = QString::fromLatin1(kStyleSheet);
    const std::pair<const char*, QColor> tokens[] = {
        {"%deep%", Colors::deep},       {"%panel%", Colors::panel},         {"%window%", Colors::window},
        {"%raised%", Colors::raised},   {"%hover%", Colors::hover},         {"%border%", Colors::border},
        {"%shadow%", Colors::shadow},   {"%textMuted%", Colors::textMuted}, {"%textDim%", Colors::textDim},
        {"%text%", Colors::text},       {"%accentLight%", Colors::accentLight},
        {"%accent%", Colors::accent},   {"%produce%", Colors::produce},
    };
    for (const auto& [token, color] : tokens) {
        sheet.replace(QLatin1String(token), color.name());
    }
    return sheet;
}

} // namespace

void Theme::apply(QApplication& application) {
    application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QPalette palette;
    palette.setColor(QPalette::Window, Colors::window);
    palette.setColor(QPalette::WindowText, Colors::text);
    palette.setColor(QPalette::Base, Colors::deep);
    palette.setColor(QPalette::AlternateBase, Colors::panel);
    palette.setColor(QPalette::Text, Colors::text);
    palette.setColor(QPalette::Button, Colors::raised);
    palette.setColor(QPalette::ButtonText, Colors::text);
    palette.setColor(QPalette::Highlight, Colors::accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::ToolTipBase, Colors::deep);
    palette.setColor(QPalette::ToolTipText, Colors::text);
    palette.setColor(QPalette::PlaceholderText, Colors::textDim);
    for (const auto role : {QPalette::Text, QPalette::ButtonText, QPalette::WindowText}) {
        palette.setColor(QPalette::Disabled, role, Colors::textDim);
    }
    application.setPalette(palette);

    QFont font = application.font();
    font.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Inter"), QStringLiteral("Helvetica Neue")});
    application.setFont(font);
    application.setStyleSheet(styleSheet());
}

} // namespace clipforge
