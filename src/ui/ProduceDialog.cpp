#include "ui/ProduceDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>

namespace clipforge {

namespace {

const QString kDefaultName = QStringLiteral("Untitled Project");

// A name that does not overwrite an earlier production: "Name", "Name (2)", ...
QString freePath(const QString& folder, const QString& name) {
    QString path = QDir(folder).filePath(name + QStringLiteral(".mp4"));
    for (int n = 2; QFileInfo::exists(path); ++n) {
        path = QDir(folder).filePath(QStringLiteral("%1 (%2).mp4").arg(name).arg(n));
    }
    return path;
}

} // namespace

ProduceDialog::ProduceDialog(QWidget* parent)
    : QDialog(parent), m_preset(new QComboBox(this)), m_name(new QLineEdit(kDefaultName, this)),
      m_folder(new QLineEdit(QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation))
                                 .filePath(QStringLiteral("Clipforge")),
                             this)) {
    setWindowTitle(tr("Production Wizard"));
    m_preset->addItem(tr("MP4 only (up to 1080p)"), 1080);
    m_preset->addItem(tr("MP4 only (up to 720p)"), 720);
    m_preset->addItem(tr("MP4 only (up to 480p)"), 480);

    auto* browse = new QPushButton(tr("..."), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Folder"), m_folder->text());
        if (!folder.isEmpty()) {
            m_folder->setText(QDir::toNativeSeparators(folder));
        }
    });
    auto* folderRow = new QHBoxLayout;
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton* finish = buttons->addButton(tr("Finish"), QDialogButtonBox::AcceptRole);
    finish->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* form = new QFormLayout(this);
    form->addRow(tr("Preset"), m_preset);
    form->addRow(tr("Production name"), m_name);
    form->addRow(tr("Folder"), folderRow);
    form->addRow(buttons);
    resize(560, sizeHint().height());
}

QString ProduceDialog::outputPath() const {
    QDir().mkpath(m_folder->text());
    return freePath(m_folder->text(), m_name->text().trimmed().isEmpty() ? kDefaultName : m_name->text().trimmed());
}

int ProduceDialog::maxShorterSide() const { return m_preset->currentData().toInt(); }

} // namespace clipforge
