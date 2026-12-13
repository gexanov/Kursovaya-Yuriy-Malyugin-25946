/** @file app.hpp
 *  @brief Qt Widgets window for selecting a screening and booking seats.
 */
#pragma once

#include "cinema.hpp"
#include <QWidget>
#include <memory>

class QPushButton;
class QLabel;
namespace Ui { class App; }

/// Presents the seat plan and sends the operator's requests to the booking model.
class App final : public QWidget {
public:
    /// Build the Designer form using a model that outlives the window.
    explicit App(cinema::Cinema& model);
    /// Release the form wrapper. Qt owns the child widgets.
    ~App() override;
private:
    cinema::Cinema& model_;
    std::unique_ptr<Ui::App> form_;
    std::vector<QPushButton*> buttons_;
    std::vector<QLabel*> rowLabels_;
    std::vector<cinema::Seat> selected_;
    std::optional<int> inspected_;
    void loadScreenings();
    void refresh();
    void pick(cinema::Seat seat);
    void act();
    void clearSelection();
};
