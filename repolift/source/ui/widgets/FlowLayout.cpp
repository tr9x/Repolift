/*
 * RepoLift — wrapping row layout implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/FlowLayout.hpp"

#include <QMargins>
#include <QWidget>

#include <algorithm>

namespace rl {

FlowLayout::FlowLayout(QWidget* parent, int horizontalSpacing, int verticalSpacing)
    : QLayout(parent)
    , m_horizontalSpacing(horizontalSpacing)
    , m_verticalSpacing(verticalSpacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::FlowLayout(int horizontalSpacing, int verticalSpacing)
    : m_horizontalSpacing(horizontalSpacing)
    , m_verticalSpacing(verticalSpacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout() = default;

void FlowLayout::addItem(QLayoutItem* item)
{
    m_items.emplace_back(item);   // the layout owns the item (QLayout contract)
}

int FlowLayout::count() const
{
    return static_cast<int>(m_items.size());
}

QLayoutItem* FlowLayout::itemAt(int index) const
{
    if (index < 0 || index >= count()) {
        return nullptr;
    }
    return m_items[static_cast<std::size_t>(index)].get();
}

QLayoutItem* FlowLayout::takeAt(int index)
{
    if (index < 0 || index >= count()) {
        return nullptr;
    }
    const auto position = m_items.begin() + index;
    QLayoutItem* item = position->release();   // ownership goes back to the caller
    m_items.erase(position);
    return item;
}

Qt::Orientations FlowLayout::expandingDirections() const
{
    return {};
}

bool FlowLayout::hasHeightForWidth() const
{
    return true;
}

int FlowLayout::heightForWidth(int width) const
{
    return doLayout(QRect(0, 0, width, 0), true);
}

QSize FlowLayout::minimumSize() const
{
    // The narrowest this layout can get is one row with a single widget: the widest one.
    QSize size;
    for (const auto& item : m_items) {
        if (!item->isEmpty()) {
            size = size.expandedTo(item->minimumSize());
        }
    }
    const QMargins margins = contentsMargins();
    return size + QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
}

QSize FlowLayout::sizeHint() const
{
    // The preferred shape is everything in a single row.
    int width = 0;
    int height = 0;
    int visible = 0;
    for (const auto& item : m_items) {
        if (item->isEmpty()) {
            continue;
        }
        const QSize hint = item->sizeHint();
        width += hint.width();
        height = std::max(height, hint.height());
        ++visible;
    }
    if (visible > 1) {
        width += (visible - 1) * std::max(0, m_horizontalSpacing);
    }
    const QMargins margins = contentsMargins();
    return QSize(width, height) + QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
}

void FlowLayout::setGeometry(const QRect& rect)
{
    QLayout::setGeometry(rect);
    doLayout(rect, false);
}

int FlowLayout::doLayout(const QRect& rect, bool testOnly) const
{
    const QMargins margins = contentsMargins();
    const QRect area = rect.adjusted(margins.left(), margins.top(), -margins.right(), -margins.bottom());
    const int horizontalGap = std::max(0, m_horizontalSpacing);
    const int verticalGap = std::max(0, m_verticalSpacing);
    const int availableWidth = std::max(1, area.width());

    struct Placed {
        QLayoutItem* item;
        QSize size;
        int x;
    };
    std::vector<Placed> row;
    int x = area.x();
    int y = area.y();
    int rowHeight = 0;

    // Gives the items of the finished row their geometry; shorter items are centred vertically.
    const auto flushRow = [&] {
        if (!testOnly) {
            for (const Placed& placed : row) {
                const int top = y + (rowHeight - placed.size.height()) / 2;
                placed.item->setGeometry(QRect(QPoint(placed.x, top), placed.size));
            }
        }
        row.clear();
    };

    for (const auto& owned : m_items) {
        QLayoutItem* item = owned.get();
        if (item->isEmpty()) {
            continue;   // hidden widgets take no room
        }
        const QSize hint = item->sizeHint();
        // An item wider than the whole row is shrunk to the row (but never below its minimum).
        const int width = std::max(item->minimumSize().width(), std::min(hint.width(), availableWidth));
        if (!row.empty() && x + width > area.x() + availableWidth) {
            flushRow();
            y += rowHeight + verticalGap;
            x = area.x();
            rowHeight = 0;
        }
        row.push_back({item, QSize(width, hint.height()), x});
        x += width + horizontalGap;
        rowHeight = std::max(rowHeight, hint.height());
    }
    flushRow();

    return y + rowHeight - rect.y() + margins.bottom();
}

} // namespace rl
