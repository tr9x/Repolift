/*
 * RepoLift — left navigation rail with four page buttons.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/Notifier.hpp"

#include <QAbstractButton>
#include <QFrame>
#include <QList>
#include <QString>

class QButtonGroup;
class QLabel;

namespace rl {

/// Flat navigation entry: icon + text, accent bar and tint when selected. Colours come from the palette.
class NavButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit NavButton(const QString& iconName, QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_iconName;
};

class NavigationRail : public QFrame {
    Q_OBJECT
public:
    explicit NavigationRail(QWidget* parent = nullptr);

    void setCurrent(Page page);

signals:
    void pageRequested(rl::Page page);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();

    QButtonGroup* m_group = nullptr;
    QList<NavButton*> m_buttons;
    QLabel* m_brandIcon = nullptr;
    QLabel* m_brandName = nullptr;
    QLabel* m_footer = nullptr;
};

} // namespace rl
