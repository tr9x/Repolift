/*
 * RepoLift — layout that puts widgets next to each other and wraps them into further rows when
 * the available width is too small, so a row of buttons is never clipped or squeezed.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QLayout>
#include <QRect>
#include <QSize>

#include <memory>
#include <vector>

namespace rl {

class FlowLayout : public QLayout {
public:
    /// Layout that is installed on `parent`.
    explicit FlowLayout(QWidget* parent, int horizontalSpacing = 8, int verticalSpacing = 8);
    /// Layout to be added to another layout with addLayout().
    explicit FlowLayout(int horizontalSpacing = 8, int verticalSpacing = 8);
    ~FlowLayout() override;

    FlowLayout(const FlowLayout&) = delete;
    FlowLayout& operator=(const FlowLayout&) = delete;

    void addItem(QLayoutItem* item) override;
    [[nodiscard]] int count() const override;
    [[nodiscard]] QLayoutItem* itemAt(int index) const override;
    QLayoutItem* takeAt(int index) override;

    [[nodiscard]] Qt::Orientations expandingDirections() const override;
    [[nodiscard]] bool hasHeightForWidth() const override;
    [[nodiscard]] int heightForWidth(int width) const override;
    [[nodiscard]] QSize minimumSize() const override;
    [[nodiscard]] QSize sizeHint() const override;
    void setGeometry(const QRect& rect) override;

private:
    /// Places the items (or only measures them when `testOnly` is set); returns the height used.
    int doLayout(const QRect& rect, bool testOnly) const;

    std::vector<std::unique_ptr<QLayoutItem>> m_items;
    int m_horizontalSpacing;
    int m_verticalSpacing;
};

} // namespace rl
