#include "app.hpp"
#include "dialogs.hpp"
#include "ui_app.h"
#include <QMessageBox>
#include <QSignalBlocker>
#include <QStyle>
#include <algorithm>
#include <exception>
#include <utility>

namespace {
QString position(cinema::Seat seat) {
    return QString("%1–%2").arg(seat.row).arg(seat.number);
}
}

App::App(cinema::Cinema& model) : model_(model), form_(new Ui::App) {
    form_->setupUi(this);
    for (int row = 1; row <= cinema::maxRows; ++row) {
        QLabel* label = new QLabel(QString("Ряд %1").arg(row), this);
        rowLabels_.push_back(label);
        form_->seats->addWidget(label, row - 1, 0);
        for (int number = 1; number <= cinema::maxSeatsPerRow; ++number) {
            const cinema::Seat seat{row, number};
            QPushButton* button = new QPushButton(QString::number(number), this);
            button->setObjectName(QString("seat_%1_%2").arg(row).arg(number));
            button->setMinimumSize(38, 34);
            buttons_.push_back(button);
            form_->seats->addWidget(button, row - 1, number);
            connect(button, &QPushButton::clicked, this, [this, seat] { pick(seat); });
        }
    }
    connect(form_->shows, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { clearSelection(); refresh(); });
    connect(form_->halls, &QPushButton::clicked, this, [this] {
        ui::manageHalls(this, model_);
        loadScreenings();
    });
    connect(form_->screenings, &QPushButton::clicked, this, [this] {
        ui::manageScreenings(this, model_);
        loadScreenings();
    });
    connect(form_->tickets, &QPushButton::clicked, this, [this] {
        ui::manageTickets(this, model_);
        loadScreenings();
    });
    connect(form_->action, &QPushButton::clicked, this, &App::act);
    connect(form_->secondary, &QPushButton::clicked, this, [this] {
        if (inspected_) ui::manageTickets(this, model_, *inspected_);
        clearSelection();
        refresh();
    });
    loadScreenings();
}

App::~App() = default;

void App::clearSelection() {
    selected_.clear();
    inspected_.reset();
    form_->status->clear();
}

void App::loadScreenings() {
    const int previous = form_->shows->currentData().toInt();
    const QSignalBlocker blocker(form_->shows);
    form_->shows->clear();
    std::vector<cinema::Screening> shows = model_.screenings();
    std::stable_sort(shows.begin(), shows.end(), [](const cinema::Screening& a, const cinema::Screening& b) {
        return a.start < b.start;
    });
    for (const cinema::Screening& show : shows) {
        form_->shows->addItem(QString("%1   ·   %2   ·   %3")
            .arg(QString::fromStdString(show.start), QString::fromStdString(show.title),
                 QString::fromStdString(model_.hall(show.hallId).name)), show.id);
    }
    const int index = form_->shows->findData(previous);
    if (index >= 0) form_->shows->setCurrentIndex(index);
    clearSelection();
    refresh();
}

void App::pick(cinema::Seat seat) {
    const int show = form_->shows->currentData().toInt();
    const std::optional<int> booking = model_.bookingAt(show, seat);
    form_->status->clear();
    inspected_ = booking;
    if (booking) selected_.clear();
    else {
        const std::vector<cinema::Seat>::iterator found = std::find(selected_.begin(), selected_.end(), seat);
        if (found != selected_.end()) selected_.erase(found);
        else selected_.push_back(seat);
        std::sort(selected_.begin(), selected_.end());
    }
    refresh();
}

void App::act() {
    const int show = form_->shows->currentData().toInt();
    try {
        if (inspected_) {
            if (QMessageBox::question(this, "Отмена брони", QString("Освободить все места брони № %1?").arg(*inspected_),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
            model_.cancel(*inspected_);
            clearSelection();
            form_->status->setText("Бронь отменена.");
        } else if (!selected_.empty()) {
            std::optional<std::vector<cinema::PassengerSeat>> names = ui::passengerNames(this, selected_);
            if (!names) return;
            inspected_ = model_.book(show, std::move(*names));
            selected_.clear();
            form_->status->setText("Именные билеты оформлены.");
        }
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Бронирование", QString::fromUtf8(error.what()));
    }
    refresh();
}

void App::refresh() {
    const int show = form_->shows->currentData().toInt();
    const cinema::Hall* hall = show ? &model_.hall(model_.screening(show).hallId) : nullptr;
    for (int row = 1; row <= cinema::maxRows; ++row) {
        rowLabels_[row - 1]->setVisible(hall && row <= hall->rows);
        for (int number = 1; number <= cinema::maxSeatsPerRow; ++number) {
            QPushButton* button = buttons_[(row - 1) * cinema::maxSeatsPerRow + number - 1];
            const bool visible = hall && row <= hall->rows && number <= hall->seatsPerRow;
            button->setVisible(visible);
            if (!visible) continue;
            const cinema::Seat seat{row, number};
            const bool enabled = model_.seatEnabled(hall->id, seat);
            QString state = "free";
            if (!enabled) state = "closed";
            else if (model_.bookingAt(show, seat)) state = "booked";
            else if (std::find(selected_.begin(), selected_.end(), seat) != selected_.end()) state = "chosen";
            button->setText(enabled ? QString::number(number) : QStringLiteral("×"));
            button->setEnabled(enabled);
            button->setProperty("seatState", state);
            button->style()->unpolish(button);
            button->style()->polish(button);
            button->update();
        }
    }
    QString detail;
    if (hall) {
        const int capacity = hall->rows * hall->seatsPerRow - static_cast<int>(hall->disabled.size());
        form_->availability->setText(QString("Свободно %1 из %2").arg(capacity - model_.bookedCount(show)).arg(capacity));
        if (inspected_) {
            const cinema::Booking& booking = model_.booking(*inspected_);
            detail = QString("Бронь № %1\nБилетов: %2").arg(booking.id).arg(booking.tickets.size());
            long long total = 0;
            bool priced = true;
            for (const cinema::Ticket& ticket : booking.tickets) {
                if (ticket.fare == cinema::Fare::Legacy) priced = false;
                total += ticket.price;
            }
            if (priced) detail += QString(" · %1 ₽").arg(total);
            const std::size_t previewSize = std::min<std::size_t>(4, booking.tickets.size());
            for (std::size_t index = 0; index < previewSize; ++index) {
                const cinema::Ticket& ticket = booking.tickets[index];
                detail += QString("\n%1 · билет № %2").arg(position(ticket.seat)).arg(ticket.id);
                if (ticket.fare != cinema::Fare::Legacy) {
                    detail += QString(" · %1 ₽").arg(ticket.price);
                }
            }
            if (booking.tickets.size() > previewSize) detail += "\nВсе места — в списке билетов.";
        } else if (!selected_.empty()) {
            QStringList places;
            for (cinema::Seat seat : selected_) places.append(position(seat));
            detail = "Выбранные места\n" + places.join(", ");
        } else detail = "Выберите свободные места или нажмите на занятое для просмотра брони.";
    } else {
        form_->availability->clear();
        detail = "Добавьте зал и сеанс.";
    }
    form_->summary->setText(detail);
    form_->action->setText(inspected_ ? "Отменить бронь" : "Забронировать");
    form_->secondary->setText(inspected_ ? "Билеты брони" : "Сбросить выбор");
    form_->action->setEnabled(inspected_ || !selected_.empty());
    form_->secondary->setEnabled(form_->action->isEnabled());
}
