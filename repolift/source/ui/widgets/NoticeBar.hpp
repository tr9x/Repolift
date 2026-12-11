/*
 * RepoLift — banner under the header: friendly messages with a one-click action.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/Notifier.hpp"

#include <QFrame>
#include <QTimer>

class QLabel;
class QPushButton;
class QToolButton;

namespace rl {

class NoticeBar : public QFrame {
    Q_OBJECT
public:
    explicit NoticeBar(QWidget* parent = nullptr);

    void showNotice(const Notice& notice);
    void dismiss();

protected:
    void changeEvent(QEvent* event) override;

private:
    void refreshIcon();
    void retranslateUi();
    void retranslateNotice();

    QLabel* m_icon = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_message = nullptr;
    QPushButton* m_action = nullptr;
    QToolButton* m_close = nullptr;
    QTimer m_autoHide;
    Notice m_current;
};

} // namespace rl
