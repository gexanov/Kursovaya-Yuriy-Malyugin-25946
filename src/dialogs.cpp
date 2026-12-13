/** @file dialogs.cpp
 *  @brief Qt Widgets implementation of hall, screening and ticket management.
 */
#include "dialogs.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <exception>
#include <functional>

namespace ui {
namespace {

/// Format a seat coordinate for staff and screen readers.
QString seatLabel(cinema::Seat seat) {
    return QStringLiteral("Ряд %1, место %2").arg(seat.row).arg(seat.number);
}

/// Report model or storage errors while preserving the operator's current input.
bool attempt(QWidget* parent, const std::function<void()>& operation) {
    try {
        operation();
        return true;
    } catch (const std::exception& error) {
        QMessageBox::warning(parent, QStringLiteral("Не удалось сохранить изменение"),
                             QString::fromUtf8(error.what()));
        return false;
    }
}

/// Obtain explicit confirmation with cancellation as the default.
bool confirmed(QWidget* parent, const QString& question) {
    QMessageBox box(QMessageBox::Question, QStringLiteral("Подтверждение"), question,
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("Да"));
    box.button(QMessageBox::No)->setText(QStringLiteral("Нет"));
    box.setDefaultButton(QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

/// Add localized buttons for a modal editing form.
void addEditorButtons(QDialog& dialog, QVBoxLayout& layout, const QString& caption,
                      const std::function<bool()>& save) {
    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(caption);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Назад"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, save] {
        if (save()) dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(buttons);
}

/// Append a localized close button for a dialog with immediately committed changes.
void addCloseButton(QDialog& dialog, QVBoxLayout& layout) {
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Готово"));
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    layout.addWidget(buttons);
}

/// Read-only catalogue table that associates each row with stable model identifiers.
class Catalogue final : public QDialog {
public:
    /// Create a modal catalogue with the specified column headings.
    Catalogue(QWidget* parent, const QString& title, const QStringList& headings);
    /// Remove all rows before reloading the catalogue.
    void clearRows();
    /// Append display values and identifiers for the record and its optional booking.
    void append(const QStringList& values, int id, int bookingId = 0);
    /// Select a record after a reload or fall back to the first available row.
    void selectId(int id);
    /// Return the record identifier of the current selection, or zero.
    int currentId() const;
    /// Return the booking identifier of the current selection, or zero.
    int currentBookingId() const;
    /// Add a command and optionally enable it only when a row is selected.
    void addAction(const QString& caption, bool needsRow, const std::function<void()>& action);
    /// Show guidance when the catalogue has no entries.
    void setEmptyMessage(const QString& text);

private:
    QTableWidget table_;
    QLabel empty_;
    QHBoxLayout* actions_;
};

Catalogue::Catalogue(QWidget* parent, const QString& title, const QStringList& headings)
    : QDialog(parent), table_(this), empty_(this), actions_(new QHBoxLayout) {
    setWindowTitle(title);
    resize(760, 420);
    QVBoxLayout* layout = new QVBoxLayout(this);
    table_.setColumnCount(static_cast<int>(headings.size()));
    table_.setHorizontalHeaderLabels(headings);
    table_.verticalHeader()->hide();
    table_.setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_.setSelectionBehavior(QAbstractItemView::SelectRows);
    table_.setSelectionMode(QAbstractItemView::SingleSelection);
    table_.horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_.horizontalHeader()->setStretchLastSection(true);
    table_.setAccessibleName(title);
    layout->addWidget(&table_);
    layout->addWidget(&empty_);
    layout->addLayout(actions_);
    addCloseButton(*this, *layout);
}

void Catalogue::clearRows() {
    table_.setRowCount(0);
}

void Catalogue::append(const QStringList& values, int id, int bookingId) {
    const int row = table_.rowCount();
    table_.insertRow(row);
    for (int column = 0; column < values.size(); ++column) {
        QTableWidgetItem* item = new QTableWidgetItem(values.at(column));
        item->setToolTip(values.at(column));
        table_.setItem(row, column, item);
    }
    table_.item(row, 0)->setData(Qt::UserRole, id);
    table_.item(row, 0)->setData(Qt::UserRole + 1, bookingId);
}

void Catalogue::selectId(int id) {
    empty_.setVisible(table_.rowCount() == 0);
    if (table_.rowCount() == 0) return;
    int selection = 0;
    for (int row = 0; row < table_.rowCount(); ++row) {
        if (table_.item(row, 0)->data(Qt::UserRole).toInt() == id) {
            selection = row;
            break;
        }
    }
    table_.setCurrentCell(selection, 0);
}

int Catalogue::currentId() const {
    const QTableWidgetItem* item = table_.item(table_.currentRow(), 0);
    return item ? item->data(Qt::UserRole).toInt() : 0;
}

int Catalogue::currentBookingId() const {
    const QTableWidgetItem* item = table_.item(table_.currentRow(), 0);
    return item ? item->data(Qt::UserRole + 1).toInt() : 0;
}

void Catalogue::addAction(const QString& caption, bool needsRow,
                          const std::function<void()>& action) {
    QPushButton* button = new QPushButton(caption, this);
    actions_->addWidget(button);
    if (needsRow) {
        button->setEnabled(currentId() != 0);
        connect(&table_, &QTableWidget::itemSelectionChanged, button, [this, button] {
            button->setEnabled(!table_.selectedItems().isEmpty());
        });
    }
    connect(button, &QPushButton::clicked, this, [this, action] { attempt(this, action); });
}

void Catalogue::setEmptyMessage(const QString& text) {
    empty_.setText(text);
}

/// Edit hall metadata, returning the saved identifier or zero on cancellation.
int editHall(QWidget* parent, cinema::Cinema& model, int id) {
    QDialog dialog(parent);
    dialog.setWindowTitle(id ? QStringLiteral("Изменить зал") : QStringLiteral("Добавить зал"));
    QVBoxLayout layout(&dialog);
    QFormLayout form;
    layout.addLayout(&form);
    QLineEdit name;
    QSpinBox rows;
    QSpinBox seats;
    rows.setRange(1, cinema::maxRows);
    seats.setRange(1, cinema::maxSeatsPerRow);
    rows.setValue(cinema::maxRows);
    seats.setValue(cinema::maxSeatsPerRow);
    if (id) {
        const cinema::Hall& hall = model.hall(id);
        name.setText(QString::fromStdString(hall.name));
        rows.setValue(hall.rows);
        seats.setValue(hall.seatsPerRow);
    }
    form.addRow(QStringLiteral("Название зала"), &name);
    form.addRow(QStringLiteral("Рядов"), &rows);
    form.addRow(QStringLiteral("Мест в ряду"), &seats);
    int saved = 0;
    addEditorButtons(dialog, layout, QStringLiteral("Сохранить"), [&] {
        return attempt(&dialog, [&] {
            saved = model.saveHall(id, name.text().toStdString(), rows.value(), seats.value());
        });
    });
    dialog.exec();
    return saved;
}

/// Edit the availability of individual seats in a hall across its screenings.
void editSeats(QWidget* parent, cinema::Cinema& model, int hallId) {
    QDialog dialog(parent);
    const cinema::Hall& hall = model.hall(hallId);
    dialog.setWindowTitle(QStringLiteral("Места · %1").arg(QString::fromStdString(hall.name)));
    QVBoxLayout layout(&dialog);
    QLabel legend(QStringLiteral("Отмеченные места открыты для бронирования."));
    layout.addWidget(&legend);
    QGridLayout grid;
    layout.addLayout(&grid);
    for (int row = 1; row <= hall.rows; ++row) {
        grid.addWidget(new QLabel(QStringLiteral("Ряд %1").arg(row), &dialog), row, 0);
        for (int column = 1; column <= hall.seatsPerRow; ++column) {
            const cinema::Seat seat{row, column};
            QCheckBox* box = new QCheckBox(QString::number(column), &dialog);
            box->setAccessibleName(seatLabel(seat));
            box->setChecked(model.seatEnabled(hallId, seat));
            grid.addWidget(box, row, column);
            QObject::connect(box, &QCheckBox::toggled, &dialog,
                             [&dialog, &model, hallId, seat, box](bool enabled) {
                if (!attempt(&dialog, [&] { model.setSeatEnabled(hallId, seat, enabled); })) {
                    const QSignalBlocker blocker(box);
                    box->setChecked(model.seatEnabled(hallId, seat));
                }
            });
        }
    }
    addCloseButton(dialog, layout);
    dialog.exec();
}

/// Edit a screening, returning the committed identifier or zero on cancellation.
int editScreening(QWidget* parent, cinema::Cinema& model, int id) {
    if (model.halls().empty()) {
        QMessageBox::information(parent, QStringLiteral("Сеансы"), QStringLiteral("Сначала добавьте зал."));
        return 0;
    }
    QDialog dialog(parent);
    dialog.setWindowTitle(id ? QStringLiteral("Изменить сеанс") : QStringLiteral("Добавить сеанс"));
    QVBoxLayout layout(&dialog);
    QFormLayout form;
    layout.addLayout(&form);
    QLineEdit title;
    QLineEdit start;
    start.setPlaceholderText(QStringLiteral("ГГГГ-ММ-ДД ЧЧ:ММ"));
    QSpinBox duration;
    duration.setRange(1, 480);
    duration.setValue(90);
    QComboBox halls;
    for (const cinema::Hall& hall : model.halls()) {
        halls.addItem(QString::fromStdString(hall.name), hall.id);
    }
    if (id) {
        const cinema::Screening& screening = model.screening(id);
        title.setText(QString::fromStdString(screening.title));
        start.setText(QString::fromStdString(screening.start));
        duration.setValue(screening.duration);
        halls.setCurrentIndex(halls.findData(screening.hallId));
    }
    form.addRow(QStringLiteral("Фильм"), &title);
    form.addRow(QStringLiteral("Начало"), &start);
    form.addRow(QStringLiteral("Длительность, мин"), &duration);
    form.addRow(QStringLiteral("Зал"), &halls);
    int saved = 0;
    addEditorButtons(dialog, layout, QStringLiteral("Сохранить"), [&] {
        return attempt(&dialog, [&] {
            saved = model.saveScreening(id, title.text().toStdString(), start.text().toStdString(),
                                        duration.value(), halls.currentData().toInt());
        });
    });
    dialog.exec();
    return saved;
}

/// Edit the owner of the selected ticket without losing input after a validation error.
void editOwner(QWidget* parent, cinema::Cinema& model, int bookingId, int ticketId) {
    const cinema::Booking& booking = model.booking(bookingId);
    const std::vector<cinema::Ticket>::const_iterator ticket = std::find_if(
        booking.tickets.begin(), booking.tickets.end(),
        [ticketId](const cinema::Ticket& item) { return item.id == ticketId; });
    if (ticket == booking.tickets.end()) return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("Билет № %1").arg(ticketId));
    QVBoxLayout layout(&dialog);
    QFormLayout form;
    layout.addLayout(&form);
    QLineEdit owner(QString::fromStdString(ticket->owner));
    form.addRow(QStringLiteral("ФИО владельца"), &owner);
    addEditorButtons(dialog, layout, QStringLiteral("Сохранить"), [&] {
        return attempt(&dialog, [&] {
            model.updateTicketOwner(bookingId, ticketId, owner.text().toStdString());
        });
    });
    dialog.exec();
}

} // namespace

void manageHalls(QWidget* parent, cinema::Cinema& model) {
    Catalogue dialog(parent, QStringLiteral("Залы и места"),
                     {QStringLiteral("Зал"), QStringLiteral("Рядов"),
                      QStringLiteral("Мест в ряду"), QStringLiteral("Закрытых мест")});
    dialog.setEmptyMessage(QStringLiteral("Залов пока нет."));
    const std::function<void(int)> refresh = [&](int id) {
        dialog.clearRows();
        for (const cinema::Hall& hall : model.halls()) {
            dialog.append({QString::fromStdString(hall.name), QString::number(hall.rows),
                           QString::number(hall.seatsPerRow),
                           QString::number(static_cast<int>(hall.disabled.size()))}, hall.id);
        }
        dialog.selectId(id);
    };
    const std::function<void(int)> edit = [&](int id) {
        const int saved = editHall(&dialog, model, id);
        if (saved) refresh(saved);
    };
    dialog.addAction(QStringLiteral("Добавить зал"), false, [&] { edit(0); });
    dialog.addAction(QStringLiteral("Изменить"), true, [&] { edit(dialog.currentId()); });
    dialog.addAction(QStringLiteral("Места"), true, [&] {
        const int id = dialog.currentId();
        editSeats(&dialog, model, id);
        refresh(id);
    });
    dialog.addAction(QStringLiteral("Удалить"), true, [&] {
        const int id = dialog.currentId();
        const QString name = QString::fromStdString(model.hall(id).name);
        if (confirmed(&dialog, QStringLiteral("Удалить зал «%1»?").arg(name))) {
            model.removeHall(id);
            refresh(0);
        }
    });
    refresh(0);
    dialog.exec();
}

void manageScreenings(QWidget* parent, cinema::Cinema& model) {
    Catalogue dialog(parent, QStringLiteral("Сеансы"),
                     {QStringLiteral("Начало"), QStringLiteral("Фильм"), QStringLiteral("Зал"),
                      QStringLiteral("Минут"), QStringLiteral("Билетов")});
    dialog.setEmptyMessage(model.halls().empty() ? QStringLiteral("Сначала добавьте зал.")
                                                 : QStringLiteral("В расписании пока нет сеансов."));
    const std::function<void(int)> refresh = [&](int id) {
        dialog.clearRows();
        for (const cinema::Screening& item : model.screenings()) {
            dialog.append({QString::fromStdString(item.start), QString::fromStdString(item.title),
                           QString::fromStdString(model.hall(item.hallId).name),
                           QString::number(item.duration), QString::number(model.bookedCount(item.id))},
                          item.id);
        }
        dialog.selectId(id);
    };
    const std::function<void(int)> edit = [&](int id) {
        const int saved = editScreening(&dialog, model, id);
        if (saved) refresh(saved);
    };
    dialog.addAction(QStringLiteral("Добавить сеанс"), false, [&] { edit(0); });
    dialog.addAction(QStringLiteral("Изменить"), true, [&] { edit(dialog.currentId()); });
    dialog.addAction(QStringLiteral("Удалить"), true, [&] {
        const int id = dialog.currentId();
        const cinema::Screening& item = model.screening(id);
        if (confirmed(&dialog, QStringLiteral("Удалить сеанс «%1» (%2)?")
                      .arg(QString::fromStdString(item.title), QString::fromStdString(item.start)))) {
            model.removeScreening(id);
            refresh(0);
        }
    });
    refresh(0);
    dialog.exec();
}

void manageTickets(QWidget* parent, cinema::Cinema& model, int bookingId) {
    Catalogue dialog(parent, bookingId ? QStringLiteral("Билеты · бронь № %1").arg(bookingId)
                                       : QStringLiteral("Именные билеты"),
                     {QStringLiteral("Билет №"), QStringLiteral("Бронь №"), QStringLiteral("Фильм"),
                      QStringLiteral("Начало"), QStringLiteral("Зал"), QStringLiteral("Место"),
                      QStringLiteral("ФИО владельца")});
    dialog.setEmptyMessage(QStringLiteral("Действующих билетов нет."));
    const std::function<void(int)> refresh = [&](int id) {
        dialog.clearRows();
        for (const cinema::Booking& booking : model.bookings()) {
            if (bookingId && booking.id != bookingId) continue;
            const cinema::Screening& screening = model.screening(booking.screeningId);
            const QString hall = QString::fromStdString(model.hall(screening.hallId).name);
            for (const cinema::Ticket& ticket : booking.tickets) {
                const QString owner = ticket.owner.empty() ? QStringLiteral("Без имени")
                                                           : QString::fromStdString(ticket.owner);
                dialog.append({QString::number(ticket.id), QString::number(booking.id),
                               QString::fromStdString(screening.title), QString::fromStdString(screening.start),
                               hall, seatLabel(ticket.seat), owner}, ticket.id, booking.id);
            }
        }
        dialog.selectId(id);
    };
    dialog.addAction(QStringLiteral("Изменить ФИО"), true, [&] {
        const int id = dialog.currentId();
        editOwner(&dialog, model, dialog.currentBookingId(), id);
        refresh(id);
    });
    dialog.addAction(QStringLiteral("Отменить билет"), true, [&] {
        const int id = dialog.currentId();
        if (confirmed(&dialog, QStringLiteral("Отменить билет № %1 и освободить место?").arg(id))) {
            model.cancelTicket(dialog.currentBookingId(), id);
            refresh(0);
        }
    });
    dialog.addAction(QStringLiteral("Отменить всю бронь"), true, [&] {
        const int id = dialog.currentBookingId();
        if (confirmed(&dialog, QStringLiteral("Отменить бронь № %1 и освободить все её места?").arg(id))) {
            model.cancel(id);
            refresh(0);
        }
    });
    refresh(0);
    dialog.exec();
}

std::optional<std::vector<cinema::PassengerSeat>> passengerNames(
    QWidget* parent, const std::vector<cinema::Seat>& seats) {
    if (seats.empty()) return std::nullopt;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("Именные билеты"));
    QVBoxLayout layout(&dialog);
    QScrollArea scroll;
    scroll.setWidgetResizable(true);
    QWidget* fields = new QWidget;
    QGridLayout* grid = new QGridLayout(fields);
    grid->setAlignment(Qt::AlignTop);
    grid->setColumnStretch(1, 1);
    grid->addWidget(new QLabel(QStringLiteral("Место"), fields), 0, 0);
    grid->addWidget(new QLabel(QStringLiteral("ФИО владельца"), fields), 0, 1);
    std::vector<QLineEdit*> editors;
    for (const cinema::Seat seat : seats) {
        const int row = static_cast<int>(editors.size()) + 1;
        const QString label = seatLabel(seat);
        QLineEdit* owner = new QLineEdit(fields);
        owner->setAccessibleName(QStringLiteral("ФИО владельца · %1").arg(label));
        editors.push_back(owner);
        grid->addWidget(new QLabel(label, fields), row, 0);
        grid->addWidget(owner, row, 1);
        if (seats.size() > 1) {
            QPushButton* apply = new QPushButton(QStringLiteral("Для всех"), fields);
            apply->setToolTip(QStringLiteral("Указать это имя для всех билетов"));
            apply->setAutoDefault(false);
            grid->addWidget(apply, row, 2);
            QObject::connect(apply, &QPushButton::clicked, &dialog, [owner, &editors] {
                const QString name = owner->text();
                for (QLineEdit* editor : editors) editor->setText(name);
            });
        }
    }
    scroll.setWidget(fields);
    layout.addWidget(&scroll);
    std::vector<cinema::PassengerSeat> result;
    addEditorButtons(dialog, layout, QStringLiteral("Оформить билеты"), [&] {
        result.clear();
        for (std::size_t index = 0; index < seats.size(); ++index) {
            QLineEdit* editor = editors.at(index);
            const std::string name = editor->text().trimmed().toStdString();
            const bool hasControl = std::any_of(name.begin(), name.end(),
                                                [](unsigned char ch) { return ch < 32; });
            if (name.empty() || name.size() > 180 || hasControl) {
                scroll.ensureWidgetVisible(editor);
                editor->setFocus();
                QMessageBox::warning(&dialog, QStringLiteral("ФИО владельца"),
                    QStringLiteral("%1. Укажите имя длиной до 180 байт без управляющих символов.")
                        .arg(seatLabel(seats.at(index))));
                return false;
            }
            result.push_back({seats.at(index), name});
        }
        return true;
    });
    dialog.resize(510, std::min(460, 130 + 38 * static_cast<int>(seats.size())));
    editors.front()->setFocus();
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return result;
}

} // namespace ui
