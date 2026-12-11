/*
 * RepoLift — vertical checklist of workflow steps (pending / running / done / failed).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QList>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace rl {

class StepList : public QWidget {
    Q_OBJECT
public:
    enum class State { Pending, Running, Done, Failed, Skipped };

    explicit StepList(QWidget* parent = nullptr);

    void setSteps(const QStringList& titles);
    void setState(int index, State state);
    void setStepTitle(int index, const QString& title);
    void resetStates();
    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }

protected:
    void changeEvent(QEvent* event) override;

private:
    struct Row {
        QLabel* glyph = nullptr;
        QLabel* text = nullptr;
        State state = State::Pending;
    };

    void paintRow(Row& row);
    void tickSpinner();

    QVBoxLayout* m_layout = nullptr;
    QList<Row> m_rows;
    QTimer m_spinner;
    int m_frame = 0;
};

} // namespace rl
