/*
 * RepoLift — base class of the four main pages (shared services + retranslateUi() plumbing).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"
#include "core/Notifier.hpp"

#include <QEvent>
#include <QWidget>

namespace rl {

/// Every page keeps the services it needs and re-translates itself when the language changes.
class PageBase : public QWidget {
    Q_OBJECT
public:
    explicit PageBase(const AppContext& context, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_ctx(context)
    {
        setObjectName(QStringLiteral("PageRoot"));
    }

    /// Called by the main window every time the page becomes the visible one.
    virtual void onActivated() {}

    /// F5: reload whatever the page shows.
    virtual void refresh() {}

protected:
    void changeEvent(QEvent* event) override
    {
        if (event->type() == QEvent::LanguageChange) {
            retranslateUi();
        }
        QWidget::changeEvent(event);
    }

    /// Sets every visible string again (called once at the end of the constructor and on LanguageChange).
    virtual void retranslateUi() = 0;

    AppContext m_ctx;
};

} // namespace rl
