#include "ui/EditingDimensionsDialog.h"

#include "core/EditingDimensions.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QToolButton>

namespace clipforge {

namespace {

// The combo box entry for a size of one's own.
const QString kCustomId = QStringLiteral("custom");

} // namespace

EditingDimensionsDialog::EditingDimensionsDialog(QSize current, const QColor& background, QSize recording, QWidget* parent)
    : QDialog(parent), m_preset(new QComboBox(this)), m_width(new QSpinBox(this)), m_height(new QSpinBox(this)),
      m_keepAspect(new QCheckBox(tr("Keep aspect ratio"), this)), m_colorButton(new QToolButton(this)), m_recording(recording),
      m_background(background.isValid() ? background : QColor(Qt::black)) {
    setWindowTitle(tr("Editing dimensions"));
    for (const DimensionsPreset& preset : EditingDimensions::presets()) {
        const QString name = preset.isRecordingDimensions() && !recording.isEmpty()
                                 ? tr("%1 (%2 × %3)").arg(preset.name).arg(recording.width()).arg(recording.height())
                                 : preset.name;
        m_preset->addItem(name, preset.id);
        if (preset.isRecordingDimensions() && recording.isEmpty()) {
            // No video yet: nothing to take the size from.
            qobject_cast<QStandardItemModel*>(m_preset->model())->item(m_preset->count() - 1)->setEnabled(false);
        }
    }
    m_preset->addItem(tr("Custom"), kCustomId);
    for (QSpinBox* side : {m_width, m_height}) {
        side->setRange(EditingDimensions::kMinSide, EditingDimensions::kMaxSide);
        side->setSingleStep(2);
        side->setSuffix(tr(" px"));
    }
    const QSize start = current.isEmpty() ? (recording.isEmpty() ? QSize(1920, 1080) : recording) : current;
    m_width->setValue(start.width());
    m_height->setValue(start.height());
    m_keepAspect->setChecked(true);
    m_colorButton->setFixedSize(46, 26);
    m_colorButton->setToolTip(tr("Background: what shows around a video of another shape"));
    showBackground();

    connect(m_preset, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating) {
            return;
        }
        const QString id = m_preset->currentData().toString();
        QSize size;
        if (id == QLatin1String(EditingDimensions::kRecordingDimensionsId)) {
            size = m_recording;
        } else if (const auto preset = EditingDimensions::fromId(id)) {
            size = preset->size;
        }
        if (!size.isEmpty()) {
            m_updating = true;
            m_width->setValue(size.width());
            m_height->setValue(size.height());
            m_updating = false;
            m_shape = size;
        }
    });
    // With Keep aspect ratio, one side follows the other.
    connect(m_width, &QSpinBox::valueChanged, this, [this](int width) {
        if (m_updating) {
            return;
        }
        if (m_keepAspect->isChecked()) {
            m_updating = true;
            m_height->setValue(EditingDimensions::heightFor(width, m_shape));
            m_updating = false;
        }
        syncPreset();
    });
    connect(m_height, &QSpinBox::valueChanged, this, [this](int height) {
        if (m_updating) {
            return;
        }
        if (m_keepAspect->isChecked()) {
            m_updating = true;
            m_width->setValue(EditingDimensions::widthFor(height, m_shape));
            m_updating = false;
        }
        syncPreset();
    });
    connect(m_colorButton, &QToolButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_background, this, tr("Background"));
        if (chosen.isValid()) {
            m_background = chosen;
            showBackground();
        }
    });

    auto* sizeRow = new QHBoxLayout;
    sizeRow->addWidget(m_width);
    sizeRow->addWidget(new QLabel(QStringLiteral("×"), this));
    sizeRow->addWidget(m_height);
    sizeRow->addWidget(m_keepAspect);
    sizeRow->addStretch();
    auto* hint = new QLabel(tr("Videos of another shape are fitted in the canvas over the background colour. Callouts move "
                               "and scale with the picture, so they stay where they were on it."),
                            this);
    hint->setObjectName(QStringLiteral("hint"));
    hint->setWordWrap(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* form = new QFormLayout(this);
    form->addRow(tr("Dimensions"), m_preset);
    form->addRow(tr("Size"), sizeRow);
    form->addRow(tr("Background"), m_colorButton);
    form->addRow(hint);
    form->addRow(buttons);
    resize(520, sizeHint().height());
    syncPreset();
}

QSize EditingDimensionsDialog::dimensions() const { return EditingDimensions::valid({m_width->value(), m_height->value()}); }

void EditingDimensionsDialog::syncPreset() {
    const QSize size(m_width->value(), m_height->value());
    // The shape Keep aspect ratio holds is the one last set.
    m_shape = size;
    QString id = kCustomId;
    if (!m_recording.isEmpty() && size == m_recording) {
        id = QString::fromLatin1(EditingDimensions::kRecordingDimensionsId);
    } else if (const auto preset = EditingDimensions::forSize(size)) {
        id = preset->id;
    }
    m_updating = true;
    m_preset->setCurrentIndex(m_preset->findData(id));
    m_updating = false;
}

void EditingDimensionsDialog::showBackground() {
    QPixmap swatch(36, 18);
    swatch.fill(m_background);
    QPainter painter(&swatch);
    painter.setPen(QColor(255, 255, 255, 90));
    painter.drawRect(swatch.rect().adjusted(0, 0, -1, -1));
    painter.end();
    m_colorButton->setIcon(QIcon(swatch));
    m_colorButton->setIconSize(swatch.size());
}

} // namespace clipforge
