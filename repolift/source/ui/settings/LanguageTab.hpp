/*
 * RepoLift — settings tab: interface language (PL / EN) and appearance information.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"
#include "core/LanguageManager.hpp"

#include <QWidget>

class QLabel;
class QRadioButton;

namespace rl {

class LanguageTab : public QWidget {
    Q_OBJECT
public:
    LanguageTab(const AppContext& context, QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void syncSelection();

    AppContext m_ctx;
    QLabel* m_languageTitle = nullptr;
    QLabel* m_languageHint = nullptr;
    QRadioButton* m_polish = nullptr;
    QRadioButton* m_english = nullptr;
    QLabel* m_appearanceTitle = nullptr;
    QLabel* m_appearanceText = nullptr;
    QLabel* m_appearanceBadge = nullptr;
};

} // namespace rl
