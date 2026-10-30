#include "ui/ProduceDialog.h"

#include "core/EditingDimensions.h"
#include "media/ProducePresets.h"
#include "ui/Workspace.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSpinBox>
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

ProduceDialog::ProduceDialog(const QString& projectName, QSize canvas, QWidget* parent)
    : QDialog(parent), m_preset(new QComboBox(this)), m_name(new QLineEdit(projectName.isEmpty() ? kDefaultName : projectName, this)),
      m_folder(new QLineEdit(QDir::toNativeSeparators(Workspace::folder()), this)), m_canvas(canvas) {
    setWindowTitle(tr("Production Wizard"));
    for (const ProducePreset preset : ProducePresets::all()) {
        QString name = ProducePresets::name(preset);
        if (preset == ProducePreset::EditingDimensions) {
            name = tr("%1 (%2 × %3)").arg(name).arg(canvas.width()).arg(canvas.height());
        }
        m_preset->addItem(name, static_cast<int>(preset));
    }

    // Custom size: width × height, by default in the canvas's shape.
    m_customRow = new QWidget(this);
    auto* customLayout = new QHBoxLayout(m_customRow);
    customLayout->setContentsMargins(0, 0, 0, 0);
    m_width = new QSpinBox(m_customRow);
    m_height = new QSpinBox(m_customRow);
    for (QSpinBox* side : {m_width, m_height}) {
        side->setRange(EditingDimensions::kMinSide, EditingDimensions::kMaxSide);
        side->setSingleStep(2);
        side->setSuffix(tr(" px"));
    }
    m_width->setValue(canvas.width());
    m_height->setValue(canvas.height());
    m_keepAspect = new QCheckBox(tr("Keep aspect ratio"), m_customRow);
    m_keepAspect->setChecked(true);
    customLayout->addWidget(m_width);
    customLayout->addWidget(new QLabel(QStringLiteral("×"), m_customRow));
    customLayout->addWidget(m_height);
    customLayout->addWidget(m_keepAspect);
    customLayout->addStretch();
    connect(m_width, &QSpinBox::valueChanged, this, [this](int width) {
        if (m_keepAspect->isChecked() && !m_height->signalsBlocked()) {
            const QSignalBlocker block(m_width);
            m_height->setValue(EditingDimensions::heightFor(width, m_canvas));
        }
    });
    connect(m_height, &QSpinBox::valueChanged, this, [this](int height) {
        if (m_keepAspect->isChecked() && !m_width->signalsBlocked()) {
            const QSignalBlocker block(m_height);
            m_width->setValue(EditingDimensions::widthFor(height, m_canvas));
        }
    });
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
    form->addRow(tr("Size"), m_customRow);
    const auto showCustom = [this, form] {
        const bool custom = preset() == ProducePreset::Custom;
        form->setRowVisible(m_customRow, custom);
    };
    connect(m_preset, &QComboBox::currentIndexChanged, this, showCustom);
    showCustom();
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

QSize ProduceDialog::customSize() const { return EditingDimensions::valid({m_width->value(), m_height->value()}); }

} // namespace clipforge
