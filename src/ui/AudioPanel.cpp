#include "ui/AudioPanel.h"

#include "core/AudioEnvelope.h"
#include "core/TimelineEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

constexpr int kSensitivitySteps = 100;
constexpr int kButtonIconSize = 22;

QLabel* sectionLabel(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text.toUpper(), parent);
    label->setObjectName(QStringLiteral("section"));
    return label;
}

QLabel* hint(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("hint"));
    label->setWordWrap(true);
    return label;
}

} // namespace

AudioPanel::AudioPanel(TimelineEditor& editor, QWidget* parent) : QWidget(parent), m_editor(editor) {
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(10);

    // Editing audio: the five edits of the reference editor.
    layout->addWidget(sectionLabel(tr("Editing audio"), content));
    m_target = hint(QString(), content);
    layout->addWidget(m_target);
    auto* edits = new QGridLayout;
    edits->setSpacing(6);
    const struct {
        QString text;
        IconKind icon;
        QString toolTip;
        std::function<bool(TimelineEditor&, const QSet<ClipId>&, TimeRange)> apply;
    } buttons[] = {
        {tr("Volume up"), IconKind::VolumeUp, tr("Louder by 25 %"),
         [](TimelineEditor& e, const QSet<ClipId>& c, TimeRange r) { return e.changeVolume(c, r, AudioEnvelope::kVolumeUpFactor); }},
        {tr("Volume down"), IconKind::VolumeDown, tr("Quieter by 20 %"),
         [](TimelineEditor& e, const QSet<ClipId>& c, TimeRange r) { return e.changeVolume(c, r, AudioEnvelope::kVolumeDownFactor); }},
        {tr("Fade in"), IconKind::FadeIn, tr("From silence up to full volume (the first second of a whole clip)"),
         [](TimelineEditor& e, const QSet<ClipId>& c, TimeRange r) { return e.fadeAudio(c, r, true); }},
        {tr("Fade out"), IconKind::FadeOut, tr("From full volume down to silence (the last second of a whole clip)"),
         [](TimelineEditor& e, const QSet<ClipId>& c, TimeRange r) { return e.fadeAudio(c, r, false); }},
        {tr("Silence"), IconKind::Silence, tr("Mutes the sound"),
         [](TimelineEditor& e, const QSet<ClipId>& c, TimeRange r) { return e.silenceAudio(c, r); }},
    };
    int index = 0;
    for (const auto& entry : buttons) {
        QToolButton* button = actionButton(entry.text, entry.icon, entry.toolTip);
        connect(button, &QToolButton::clicked, this, [this, apply = entry.apply] {
            apply(m_editor, m_editor.selection(), m_editor.range());
        });
        edits->addWidget(button, index / 3, index % 3);
        m_edits.append(button);
        ++index;
    }
    edits->setColumnStretch(3, 1);
    layout->addLayout(edits);

    // Audio points: the volume line on the timeline.
    layout->addWidget(sectionLabel(tr("Audio points"), content));
    layout->addWidget(hint(tr("While this tab is open the timeline shows each clip's volume line. Double-click the line "
                              "to add an audio point, drag points up or down to change the volume, right-click a point "
                              "to remove it."),
                           content));
    m_removePoints = actionButton(tr("Remove all audio points"), IconKind::Speaker, tr("Back to full volume on the selected clips"));
    m_removePoints->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_removePoints->setFixedHeight(32);
    m_removePoints->setMinimumWidth(0);
    m_removePoints->setMaximumWidth(QWIDGETSIZE_MAX);
    connect(m_removePoints, &QToolButton::clicked, this, [this] { m_editor.removeAudioPoints(m_editor.selection()); });
    layout->addWidget(m_removePoints);

    // Enhancements of the selected clips.
    layout->addWidget(sectionLabel(tr("Audio enhancements"), content));
    m_leveling = new QCheckBox(tr("Enable volume leveling"), content);
    m_leveling->setToolTip(tr("Evens out loud and quiet parts"));
    m_levelingStrength = new QComboBox(content);
    for (const auto& [leveling, name] : {std::pair{VolumeLeveling::Low, tr("Low volume variation")},
                                         std::pair{VolumeLeveling::Medium, tr("Medium volume variation")},
                                         std::pair{VolumeLeveling::High, tr("High volume variation")}}) {
        m_levelingStrength->addItem(name, static_cast<int>(leveling));
    }
    m_levelingStrength->setCurrentIndex(1);
    m_levelingStrength->setToolTip(tr("How much the loudness varies in the recording: High evens it out most"));
    layout->addWidget(m_leveling);
    layout->addWidget(m_levelingStrength);
    const auto applyLeveling = [this] {
        if (!m_updating) {
            m_editor.setVolumeLeveling(m_editor.selection(), m_leveling->isChecked()
                                                                 ? static_cast<VolumeLeveling>(m_levelingStrength->currentData().toInt())
                                                                 : VolumeLeveling::Off);
        }
    };
    connect(m_leveling, &QCheckBox::toggled, this, applyLeveling);
    connect(m_levelingStrength, &QComboBox::currentIndexChanged, this, applyLeveling);

    m_noise = new QCheckBox(tr("Enable noise removal"), content);
    m_noise->setToolTip(tr("Turns hiss and hum down in the pauses and cuts rumble under the voice"));
    m_sensitivity = new QSlider(Qt::Horizontal, content);
    m_sensitivity->setRange(0, kSensitivitySteps);
    m_sensitivity->setValue(kSensitivitySteps / 2);
    m_sensitivity->setToolTip(tr("Sensitivity: higher treats louder sound as noise"));
    auto* sensitivityRow = new QHBoxLayout;
    sensitivityRow->addWidget(hint(tr("Sensitivity"), content));
    sensitivityRow->addWidget(m_sensitivity, 1);
    layout->addWidget(m_noise);
    layout->addLayout(sensitivityRow);
    const auto applyNoise = [this] {
        if (!m_updating) {
            m_editor.setNoiseRemoval(m_editor.selection(), m_noise->isChecked(),
                                     static_cast<double>(m_sensitivity->value()) / kSensitivitySteps);
        }
    };
    connect(m_noise, &QCheckBox::toggled, this, applyNoise);
    connect(m_sensitivity, &QSlider::sliderReleased, this, applyNoise);

    // Export.
    layout->addWidget(sectionLabel(tr("Export"), content));
    auto* exportButton = actionButton(tr("Export audio as..."), IconKind::Produce, tr("The timeline's sound as .m4a or .wav (Ctrl+D)"));
    exportButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    exportButton->setFixedHeight(32);
    exportButton->setMinimumWidth(0);
    exportButton->setMaximumWidth(QWIDGETSIZE_MAX);
    connect(exportButton, &QToolButton::clicked, this, &AudioPanel::exportAudioRequested);
    layout->addWidget(exportButton);
    layout->addStretch();

    auto* scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    connect(&m_editor, &TimelineEditor::changed, this, &AudioPanel::refresh);
    refresh();
}

QToolButton* AudioPanel::actionButton(const QString& text, IconKind icon, const QString& toolTip) {
    auto* button = new QToolButton(this);
    button->setObjectName(QStringLiteral("galleryButton"));
    button->setText(text);
    button->setIcon(Icons::icon(icon));
    button->setIconSize(QSize(kButtonIconSize, kButtonIconSize));
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setToolTip(toolTip);
    button->setFixedSize(112, 64);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

void AudioPanel::refresh() {
    const QSet<ClipId> selection = m_editor.selection();
    const TimeRange range = m_editor.range();
    const QVector<ClipId> targets = m_editor.audioTargets(selection, range);
    for (QToolButton* button : m_edits) {
        button->setEnabled(!targets.isEmpty());
    }
    if (targets.isEmpty()) {
        m_target->setText(tr("Select clips with sound, or drag the green and red handles over the part to change."));
    } else if (!range.isEmpty()) {
        m_target->setText(tr("Works on the selection between the green and red handles (%n clip(s)).", nullptr,
                             static_cast<int>(targets.size())));
    } else {
        m_target->setText(tr("Works on the whole selected clip(s) (%n).", nullptr, static_cast<int>(targets.size())));
    }

    // The enhancements show the first selected clip with sound.
    const QVector<ClipId> withSound = m_editor.audioTargets(selection, {});
    const Clip* shown = withSound.isEmpty() ? nullptr : m_editor.timeline().clip(withSound.first());
    m_updating = true;
    for (QWidget* control : std::initializer_list<QWidget*>{m_removePoints, m_leveling, m_levelingStrength, m_noise, m_sensitivity}) {
        control->setEnabled(shown != nullptr);
    }
    if (shown != nullptr) {
        m_leveling->setChecked(shown->audio.leveling != VolumeLeveling::Off);
        if (shown->audio.leveling != VolumeLeveling::Off) {
            m_levelingStrength->setCurrentIndex(m_levelingStrength->findData(static_cast<int>(shown->audio.leveling)));
        }
        m_noise->setChecked(shown->audio.noiseRemoval);
        m_sensitivity->setValue(qRound(shown->audio.noiseSensitivity * kSensitivitySteps));
    }
    m_updating = false;
}

} // namespace clipforge
