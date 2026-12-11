/*
 * RepoLift — "About" dialog (wraps the About / Support content).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QDialog>

class QPushButton;

namespace rl {

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();

    QPushButton* m_close = nullptr;
};

} // namespace rl
