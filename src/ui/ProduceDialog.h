#pragma once

#include <QDialog>

class QComboBox;
class QLineEdit;

namespace clipforge {

// The Production Wizard's essentials: a preset, the production name and the folder; Finish produces.
class ProduceDialog final : public QDialog {
    Q_OBJECT

public:
    // The production is named after the project and goes to the Clipforge folder unless changed.
    explicit ProduceDialog(const QString& projectName, QWidget* parent = nullptr);

    QString outputPath() const;
    // The preset's limit for the shorter side of the video.
    int maxShorterSide() const;

private:
    QComboBox* m_preset = nullptr;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_folder = nullptr;
};

} // namespace clipforge
