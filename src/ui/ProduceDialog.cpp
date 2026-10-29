#include "ui/ProduceDialog.h"

#include "media/ProducePresets.h"
#include "ui/Workspace.h"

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

ProduceDialog::ProduceDialog(const QString& projectName, QWidget* parent)
    : QDialog(parent), m_preset(new QComboBox(this)), m_name(new QLineEdit(projectName.isEmpty() ? kDefaultName : projectName, this)),
      m_folder(new QLineEdit(QDir::toNativeSeparators(Workspace::folder()), this)) {
    setWindowTitle(tr("Production Wizard"));
    for (const ProducePreset preset : ProducePresets::all()) {
        m_preset->addItem(ProducePresets::name(preset), static_cast<int>(preset));
    }
    m_preset->setToolTip(tr("YouTube presets make a fixed frame; a project of another shape is fitted in it over a "
                            "blurred copy of itself"));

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

ProducePreset ProduceDialog::preset() const { return static_cast<ProducePreset>(m_preset->currentData().toInt()); }

} // namespace clipforge
