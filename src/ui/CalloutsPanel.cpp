#include "ui/CalloutsPanel.h"

#include "core/Callouts.h"
#include "core/TimelineEditor.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <functional>

namespace clipforge {

namespace {

// The canvas height assumed for showing font sizes before a video sets the editing dimensions.
constexpr int kFallbackCanvasHeight = 1080;
// Border width is shown in thousandths of the canvas's shorter side, strength in percent.
constexpr double kPerMille = 1000.0;
constexpr int kTextCommitDelayMs = 400;
constexpr std::int64_t kMicrosecondsPerSecond = 1'000'000;

IconKind iconFor(CalloutShape shape) {
    switch (shape) {
    case CalloutShape::Text:
        return IconKind::Text;
    case CalloutShape::Rectangle:
        return IconKind::ShapeRectangle;
    case CalloutShape::Ellipse:
        return IconKind::ShapeEllipse;
    case CalloutShape::Arrow:
        return IconKind::ShapeArrow;
    case CalloutShape::Highlight:
        return IconKind::Highlight;
    case CalloutShape::Spotlight:
        return IconKind::Spotlight;
    case CalloutShape::Blur:
        return IconKind::Blur;
    }
    return IconKind::Callouts;
}

QString describe(CalloutShape shape) {
    switch (shape) {
    case CalloutShape::Text:
        return QObject::tr("Text on a box (C)");
    case CalloutShape::Rectangle:
        return QObject::tr("Rectangle, with text if you like");
    case CalloutShape::Ellipse:
        return QObject::tr("Ellipse, with text if you like");
    case CalloutShape::Arrow:
        return QObject::tr("Arrow: drag its ends on the preview");
    case CalloutShape::Highlight:
        return QObject::tr("Highlight: a translucent marker over the video");
    case CalloutShape::Spotlight:
        return QObject::tr("Spotlight: darkens everything around it");
    case CalloutShape::Blur:
        return QObject::tr("Blur: hides what is under it (faces, passwords)");
    }
    return {};
}

QLabel* sectionLabel(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text.toUpper(), parent);
    label->setObjectName(QStringLiteral("section"));
    return label;
}

} // namespace

// A swatch that opens a colour dialog (with transparency).
class ColorButton final : public QToolButton {
public:
    explicit ColorButton(QWidget* parent) : QToolButton(parent) {
        setFixedSize(46, 26);
        setFocusPolicy(Qt::NoFocus);
        connect(this, &QToolButton::clicked, this, [this] {
            const QColor chosen = QColorDialog::getColor(m_color, this, toolTip(), QColorDialog::ShowAlphaChannel);
            if (chosen.isValid()) {
                setColor(chosen);
                if (onChanged) {
                    onChanged(chosen);
                }
            }
        });
    }

    void setColor(const QColor& color) {
        m_color = color;
        update();
    }

    std::function<void(const QColor&)> onChanged;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        // A checkerboard behind shows transparency.
        painter.setClipRect(box);
        for (int y = 0; y < height(); y += 6) {
            for (int x = 0; x < width(); x += 6) {
                painter.fillRect(x, y, 6, 6, ((x + y) / 6) % 2 == 0 ? Colors::hover : Colors::raised);
            }
        }
        painter.setClipping(false);
        painter.setPen(QPen(underMouse() ? Colors::accent : Colors::border, 1.5));
        painter.setBrush(m_color);
        painter.drawRoundedRect(box, 5, 5);
    }

private:
    QColor m_color;
};

CalloutsPanel::CalloutsPanel(TimelineEditor& editor, QWidget* parent)
    : QWidget(parent), m_editor(editor), m_textCommit(new QTimer(this)) {
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(10);

    // The gallery.
    layout->addWidget(sectionLabel(tr("Add a callout at the playhead"), content));
    auto* gallery = new QGridLayout;
    gallery->setSpacing(6);
    const QList<CalloutShape> shapes = Callouts::all();
    for (int index = 0; index < shapes.size(); ++index) {
        const CalloutShape shape = shapes.at(index);
        auto* button = new QToolButton(content);
        button->setObjectName(QStringLiteral("galleryButton"));
        button->setText(Callouts::name(shape));
        button->setIcon(Icons::icon(iconFor(shape)));
        button->setIconSize(QSize(28, 28));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setToolTip(describe(shape));
        button->setFixedSize(88, 70);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QToolButton::clicked, this, [this, shape] { addCallout(shape); });
        gallery->addWidget(button, index / 4, index % 4);
    }
    gallery->setColumnStretch(4, 1);
    layout->addLayout(gallery);

    // The properties of the selected callout.
    m_hint = new QLabel(tr("Select a callout on the timeline or click it on the preview to change it."), content);
    m_hint->setObjectName(QStringLiteral("hint"));
    m_hint->setWordWrap(true);
    layout->addWidget(m_hint);

    m_properties = new QWidget(content);
    auto* properties = new QVBoxLayout(m_properties);
    properties->setContentsMargins(0, 0, 0, 0);
    properties->setSpacing(8);
    m_title = sectionLabel(QString(), m_properties);
    properties->addWidget(m_title);

    m_textGroup = new QWidget(m_properties);
    auto* textLayout = new QVBoxLayout(m_textGroup);
    textLayout->setContentsMargins(0, 0, 0, 0);
    m_text = new QPlainTextEdit(m_textGroup);
    m_text->setPlaceholderText(tr("Your text here"));
    m_text->setFixedHeight(64);
    textLayout->addWidget(m_text);
    auto* fontRow = new QHBoxLayout;
    m_font = new QFontComboBox(m_textGroup);
    m_fontSize = new QSpinBox(m_textGroup);
    m_fontSize->setRange(6, 600);
    m_fontSize->setSuffix(tr(" px"));
    m_fontSize->setToolTip(tr("Text height in pixels of the produced video"));
    m_bold = new QToolButton(m_textGroup);
    m_bold->setText(tr("B"));
    m_bold->setCheckable(true);
    m_bold->setToolTip(tr("Bold"));
    m_italic = new QToolButton(m_textGroup);
    m_italic->setText(tr("I"));
    m_italic->setCheckable(true);
    m_italic->setToolTip(tr("Italic"));
    for (QToolButton* button : {m_bold, m_italic}) {
        button->setObjectName(QStringLiteral("styleToggle"));
        button->setFixedSize(30, 30);
        button->setFocusPolicy(Qt::NoFocus);
    }
    QFont italicFont = m_italic->font();
    italicFont.setItalic(true);
    m_italic->setFont(italicFont);
    QFont boldFont = m_bold->font();
    boldFont.setBold(true);
    m_bold->setFont(boldFont);
    fontRow->addWidget(m_font, 1);
    fontRow->addWidget(m_fontSize);
    fontRow->addWidget(m_bold);
    fontRow->addWidget(m_italic);
    textLayout->addLayout(fontRow);
    properties->addWidget(m_textGroup);

    auto* form = m_form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    form->setHorizontalSpacing(12);
    m_textColor = new ColorButton(m_properties);
    m_textColor->setToolTip(tr("Text colour"));
    m_fillColor = new ColorButton(m_properties);
    m_fillColor->setToolTip(tr("Fill colour"));
    m_borderColor = new ColorButton(m_properties);
    m_borderColor->setToolTip(tr("Border colour"));
    auto* colours = new QWidget(m_properties);
    auto* colourRow = new QHBoxLayout(colours);
    colourRow->setContentsMargins(0, 0, 0, 0);
    for (const auto& [label, button] : {std::pair{tr("Text"), m_textColor}, std::pair{tr("Fill"), m_fillColor},
                                        std::pair{tr("Border"), m_borderColor}}) {
        auto* caption = new QLabel(label, colours);
        caption->setObjectName(QStringLiteral("hint"));
        colourRow->addWidget(caption);
        colourRow->addWidget(button);
        colourRow->addSpacing(8);
    }
    colourRow->addStretch();
    form->addRow(tr("Colours"), colours);

    m_borderWidth = new QSlider(Qt::Horizontal, m_properties);
    m_borderWidth->setRange(0, 40);
    m_borderWidth->setToolTip(tr("Border (or arrow) thickness"));
    form->addRow(tr("Thickness"), m_borderWidth);
    m_strength = new QSlider(Qt::Horizontal, m_properties);
    m_strength->setObjectName(QStringLiteral("strength"));
    m_strength->setRange(0, 100);
    m_strength->setToolTip(tr("How strongly Blur blurs or Spotlight darkens"));
    form->addRow(tr("Strength"), m_strength);

    auto* fades = new QWidget(m_properties);
    auto* fadeRow = new QHBoxLayout(fades);
    fadeRow->setContentsMargins(0, 0, 0, 0);
    m_fadeIn = new QDoubleSpinBox(fades);
    m_fadeOut = new QDoubleSpinBox(fades);
    for (QDoubleSpinBox* spin : {m_fadeIn, m_fadeOut}) {
        spin->setRange(0.0, 5.0);
        spin->setSingleStep(0.1);
        spin->setDecimals(1);
        spin->setSuffix(tr(" s"));
    }
    fadeRow->addWidget(new QLabel(tr("in"), fades));
    fadeRow->addWidget(m_fadeIn);
    fadeRow->addWidget(new QLabel(tr("out"), fades));
    fadeRow->addWidget(m_fadeOut);
    fadeRow->addStretch();
    form->addRow(tr("Fade"), fades);
    properties->addLayout(form);
    auto* tip = new QLabel(tr("Drag the callout on the preview to move it; drag its handles to resize."), m_properties);
    tip->setObjectName(QStringLiteral("hint"));
    tip->setWordWrap(true);
    properties->addWidget(tip);
    layout->addWidget(m_properties);
    layout->addStretch();

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("calloutsScroll"));
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    // Every control changes the selected callout; signals from filling the controls are ignored (m_updating).
    m_textCommit->setSingleShot(true);
    m_textCommit->setInterval(kTextCommitDelayMs);
    connect(m_text, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_updating) {
            m_textCommit->start();
        }
    });
    connect(m_textCommit, &QTimer::timeout, this, [this] {
        if (const Clip* callout = selectedCallout()) {
            m_editor.setCalloutText(callout->id, m_text->toPlainText());
        }
    });
    connect(m_font, &QFontComboBox::currentFontChanged, this,
            [this](const QFont& font) { changeStyle([&](CalloutStyle& s) { s.fontFamily = font.family(); }); });
    connect(m_fontSize, &QSpinBox::valueChanged, this, [this](int pixels) {
        const QSize canvas = m_editor.timeline().canvasSize();
        const int height = canvas.isEmpty() ? kFallbackCanvasHeight : canvas.height();
        changeStyle([&](CalloutStyle& s) { s.fontSize = static_cast<double>(pixels) / height; });
    });
    connect(m_bold, &QToolButton::toggled, this, [this](bool on) { changeStyle([&](CalloutStyle& s) { s.bold = on; }); });
    connect(m_italic, &QToolButton::toggled, this, [this](bool on) { changeStyle([&](CalloutStyle& s) { s.italic = on; }); });
    m_textColor->onChanged = [this](const QColor& c) { changeStyle([&](CalloutStyle& s) { s.textColor = c; }); };
    m_fillColor->onChanged = [this](const QColor& c) { changeStyle([&](CalloutStyle& s) { s.fillColor = c; }); };
    m_borderColor->onChanged = [this](const QColor& c) {
        changeStyle([&](CalloutStyle& s) {
            s.borderColor = c;
            // Picking a border colour for a borderless callout gives it a border to see.
            if (s.borderWidth <= 0) {
                s.borderWidth = 0.004;
            }
        });
    };
    // Sliders change the callout when let go, so one drag is one undo step.
    connect(m_borderWidth, &QSlider::sliderReleased, this, [this] {
        changeStyle([&](CalloutStyle& s) { s.borderWidth = m_borderWidth->value() / kPerMille; });
    });
    connect(m_strength, &QSlider::sliderReleased, this,
            [this] { changeStyle([&](CalloutStyle& s) { s.strength = m_strength->value() / 100.0; }); });
    for (QSlider* slider : {m_borderWidth, m_strength}) {
        connect(slider, &QSlider::actionTriggered, this, [slider](int action) {
            // Clicks on the groove (not drags) apply at once.
            if (action != QAbstractSlider::SliderMove && !slider->isSliderDown()) {
                QTimer::singleShot(0, slider, [slider] { emit slider->sliderReleased(); });
            }
        });
    }
    connect(m_fadeIn, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
        changeStyle([&](CalloutStyle& s) { s.fadeInUs = static_cast<std::int64_t>(std::lround(seconds * kMicrosecondsPerSecond)); });
    });
    connect(m_fadeOut, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
        changeStyle([&](CalloutStyle& s) { s.fadeOutUs = static_cast<std::int64_t>(std::lround(seconds * kMicrosecondsPerSecond)); });
    });
    connect(&m_editor, &TimelineEditor::changed, this, &CalloutsPanel::onEditorChanged);
    onEditorChanged();
}

void CalloutsPanel::addCallout() { addCallout(CalloutShape::Text); }

void CalloutsPanel::addCallout(CalloutShape shape) {
    const QString text = Callouts::hasText(shape) && shape == CalloutShape::Text ? tr("Your text here") : QString();
    m_editor.addCallout(Callouts::defaults(shape), text);
}

const Clip* CalloutsPanel::selectedCallout() const {
    if (m_editor.selection().size() != 1) {
        return nullptr;
    }
    const Clip* clip = m_editor.timeline().clip(*m_editor.selection().begin());
    return clip != nullptr && clip->kind == ClipKind::Callout ? clip : nullptr;
}

void CalloutsPanel::onEditorChanged() {
    const Clip* callout = selectedCallout();
    m_properties->setVisible(callout != nullptr);
    m_hint->setVisible(callout == nullptr);
    if (callout != nullptr) {
        showProperties(*callout);
    }
}

void CalloutsPanel::showProperties(const Clip& callout) {
    m_updating = true;
    const CalloutStyle& style = callout.callout;
    const bool text = Callouts::hasText(style.shape);
    m_title->setText(tr("%1 properties").arg(Callouts::name(style.shape)).toUpper());
    m_textGroup->setVisible(text);
    if (!m_text->hasFocus() || callout.id != m_shown) {
        m_text->setPlainText(callout.text);
    }
    m_font->setCurrentFont(QFont(style.fontFamily));
    const QSize canvas = m_editor.timeline().canvasSize();
    m_fontSize->setValue(static_cast<int>(std::lround(style.fontSize * (canvas.isEmpty() ? kFallbackCanvasHeight : canvas.height()))));
    m_bold->setChecked(style.bold);
    m_italic->setChecked(style.italic);
    m_textColor->setColor(style.textColor);
    m_fillColor->setColor(style.fillColor);
    m_borderColor->setColor(style.borderColor);
    m_textColor->setEnabled(text);
    const bool fill = style.shape != CalloutShape::Spotlight && style.shape != CalloutShape::Blur;
    m_fillColor->setEnabled(fill);
    const bool border = style.shape == CalloutShape::Text || style.shape == CalloutShape::Rectangle ||
                        style.shape == CalloutShape::Ellipse;
    m_borderColor->setEnabled(border);
    m_borderWidth->setEnabled(border || style.shape == CalloutShape::Arrow);
    m_borderWidth->setValue(static_cast<int>(std::lround(style.borderWidth * kPerMille)));
    // Only the effects have a strength; elsewhere the slider would look like it does something.
    m_form->setRowVisible(m_strength, style.shape == CalloutShape::Spotlight || style.shape == CalloutShape::Blur);
    m_strength->setValue(static_cast<int>(std::lround(style.strength * 100)));
    m_fadeIn->setValue(static_cast<double>(style.fadeInUs) / kMicrosecondsPerSecond);
    m_fadeOut->setValue(static_cast<double>(style.fadeOutUs) / kMicrosecondsPerSecond);
    m_shown = callout.id;
    m_updating = false;
}

void CalloutsPanel::changeStyle(const std::function<void(CalloutStyle&)>& change) {
    const Clip* callout = selectedCallout();
    if (m_updating || callout == nullptr) {
        return;
    }
    CalloutStyle style = callout->callout;
    change(style);
    m_editor.setCalloutStyle(callout->id, style);
}

} // namespace clipforge
