#include "app.hpp"

#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <functional>
#include <vector>

namespace {

void click(QWidget& window, const QString& text) {
    for (QPushButton* button : window.findChildren<QPushButton*>()) {
        if (button->text() == text && button->isVisible()) {
            ASSERT_TRUE(button->isEnabled());
            // Opening a nested dialog must happen before the queued callback runs.
            button->click();
            return;
        }
    }
    FAIL() << "Button not found: " << text.toStdString();
}

// Run the check inside the dialog's nested event loop. Close it even on a failed assertion.
void onDialog(const std::function<void(QDialog&)>& check) {
    QTimer::singleShot(0, [check] {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        ASSERT_NE(dialog, nullptr);
        check(*dialog);
        if (dialog->isVisible()) dialog->reject();
    });
}

void confirm(QDialog& dialog) {
    QMessageBox* box = qobject_cast<QMessageBox*>(&dialog);
    ASSERT_NE(box, nullptr);
    ASSERT_NE(box->button(QMessageBox::Yes), nullptr);
    box->button(QMessageBox::Yes)->click();
}

class Window : public testing::Test {
protected:
    cinema::MemoryStore store;
    cinema::Cinema model{store};
};

TEST_F(Window, IssuesMixedTicketsAndCancelsOnlyOne) {
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QLabel* available = window.findChild<QLabel*>("availability");
    QComboBox* shows = window.findChild<QComboBox*>("shows");
    ASSERT_NE(available, nullptr);
    ASSERT_NE(shows, nullptr);
    EXPECT_EQ(available->text(), "Свободно 48 из 48");
    for (const QString& name : {QString("seat_1_2"), QString("seat_1_3")}) {
        QPushButton* seat = window.findChild<QPushButton*>(name);
        ASSERT_NE(seat, nullptr);
        QTest::mouseClick(seat, Qt::LeftButton);
    }
    onDialog([](QDialog& form) {
        const QList<QLineEdit*> names = form.findChildren<QLineEdit*>();
        const QList<QComboBox*> rates = form.findChildren<QComboBox*>();
        ASSERT_EQ(names.size(), 2);
        ASSERT_EQ(rates.size(), 2);
        names[0]->setText("Иван Петров");
        names[1]->setText("Анна Соколова");
        QLabel* total = form.findChild<QLabel*>("ticketTotal");
        ASSERT_NE(total, nullptr);
        EXPECT_EQ(total->text(), "Итого: 600 ₽");
        rates[1]->setCurrentIndex(-1);
        onDialog([](QDialog& warning) {
            QMessageBox* box = qobject_cast<QMessageBox*>(&warning);
            ASSERT_NE(box, nullptr);
            EXPECT_EQ(box->text(), "Выберите тариф билета");
            box->accept();
        });
        click(form, "Оформить билеты");
        ASSERT_TRUE(form.isVisible());
        rates[0]->setCurrentIndex(1);
        rates[1]->setCurrentIndex(1);
        EXPECT_EQ(total->text(), "Итого: 900 ₽");
        rates[0]->setCurrentIndex(0);
        EXPECT_EQ(total->text(), "Итого: 750 ₽");
        click(form, "Оформить билеты");
    });
    click(window, "Забронировать");
    ASSERT_EQ(model.bookedCount(1), 2);
    EXPECT_EQ(model.booking(1).tickets.front().fare, cinema::Fare::Regular);
    EXPECT_EQ(model.booking(1).tickets.back().fare, cinema::Fare::Vip);
    EXPECT_EQ(available->text(), "Свободно 46 из 48");
    shows->setCurrentIndex(shows->findData(2));
    EXPECT_EQ(available->text(), "Свободно 48 из 48");
    shows->setCurrentIndex(shows->findData(1));
    window.findChild<QPushButton*>("seat_1_2")->click();
    onDialog([](QDialog& dialog) {
        QTableWidget* table = dialog.findChild<QTableWidget*>();
        ASSERT_NE(table, nullptr);
        ASSERT_EQ(table->rowCount(), 2);
        table->selectRow(0);
        onDialog(confirm);
        click(dialog, "Отменить билет");
        EXPECT_EQ(table->rowCount(), 1);
    });
    click(window, "Билеты брони");
    EXPECT_EQ(available->text(), "Свободно 47 из 48");
    ASSERT_EQ(model.history().size(), 1u);
    EXPECT_EQ(model.history().front().ticket.price, 300);
    EXPECT_EQ(model.booking(1).tickets.front().price, 450);
}

TEST_F(Window, SearchesActiveAndArchivedTickets) {
    std::vector<cinema::PassengerSeat> requests;
    requests.push_back({{1, 1}, "Иван Петров"});
    requests.push_back({{1, 2}, "Мария Соколова"});
    requests.push_back({{1, 3}, "Иван Сидоров"});
    model.book(1, std::move(requests));
    model.cancelTicket(1, 1);
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    onDialog([](QDialog& dialog) {
        QTableWidget* table = dialog.findChild<QTableWidget*>();
        QLineEdit* search = dialog.findChild<QLineEdit*>("ticketSearch");
        QComboBox* mode = dialog.findChild<QComboBox*>("ticketMode");
        ASSERT_NE(table, nullptr);
        ASSERT_NE(search, nullptr);
        ASSERT_NE(mode, nullptr);
        EXPECT_EQ(table->rowCount(), 2);
        search->setText("сОкОл");
        ASSERT_EQ(table->rowCount(), 1);
        EXPECT_EQ(table->item(0, 0)->text(), "2");
        search->setText("1");
        EXPECT_EQ(table->rowCount(), 0);
        mode->setCurrentIndex(1);
        ASSERT_EQ(table->rowCount(), 1);
        EXPECT_EQ(table->item(0, 0)->text(), "1");
        search->setText("ПЕТРОВ");
        EXPECT_EQ(table->rowCount(), 1);
        for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
            if (button->text().startsWith("Отменить") || button->text() == "Изменить ФИО") {
                EXPECT_FALSE(button->isVisible());
            }
        }
        mode->setCurrentIndex(0);
        search->setText("3");
        ASSERT_EQ(table->rowCount(), 1);
        EXPECT_EQ(table->item(0, 0)->text(), "3");
    });
    click(window, "Билеты");
    EXPECT_EQ(model.bookedCount(1), 2);
}

TEST_F(Window, CancellingInputDoesNotReserveSeats) {
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QPushButton* seat = window.findChild<QPushButton*>("seat_1_1");
    ASSERT_NE(seat, nullptr);
    seat->click();
    onDialog([](QDialog& form) { click(form, "Назад"); });
    click(window, "Забронировать");
    EXPECT_TRUE(model.bookings().empty());
    EXPECT_TRUE(model.history().empty());
    click(window, "Сбросить выбор");
    EXPECT_EQ(seat->property("seatState").toString(), "free");
}

TEST_F(Window, LockedScreeningShowsAnExplanation) {
    std::vector<cinema::PassengerSeat> requests;
    requests.push_back({{1, 1}, "Иван"});
    model.book(1, std::move(requests));
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    bool explained = false;
    onDialog([&](QDialog& schedule) {
        onDialog([&](QDialog& dialog) {
            QMessageBox* message = qobject_cast<QMessageBox*>(&dialog);
            ASSERT_NE(message, nullptr);
            explained = message->text().contains("отмените");
        });
        click(schedule, "Изменить");
    });
    click(window, "Сеансы");
    EXPECT_TRUE(explained);
    EXPECT_EQ(model.bookedCount(1), 1);
}

TEST_F(Window, AddsEditsAndRemovesHall) {
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    onDialog([&](QDialog& halls) {
        onDialog([](QDialog& form) {
            form.findChild<QLineEdit*>()->setText("Новый зал");
            click(form, "Сохранить");
        });
        click(halls, "Добавить зал");
        ASSERT_EQ(model.halls().size(), 3u);
        onDialog([](QDialog& form) {
            form.findChild<QLineEdit*>()->setText("Малый зал");
            click(form, "Сохранить");
        });
        click(halls, "Изменить");
        EXPECT_EQ(model.hall(3).name, "Малый зал");
        onDialog([](QDialog& seats) {
            QCheckBox* first = seats.findChild<QCheckBox*>();
            ASSERT_NE(first, nullptr);
            first->click();
        });
        click(halls, "Места");
        EXPECT_FALSE(model.seatEnabled(3, {1, 1}));
        onDialog(confirm);
        click(halls, "Удалить");
    });
    click(window, "Залы и места");
    EXPECT_EQ(model.halls().size(), 2u);
}

TEST_F(Window, EditsScreeningAndRestoresFormAfterConflict) {
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    onDialog([&](QDialog& schedule) {
        onDialog([](QDialog& form) {
            const QList<QLineEdit*> edits = form.findChildren<QLineEdit*>();
            ASSERT_GE(edits.size(), 2);
            edits[0]->setText("Премьера");
            edits[1]->setText("2026-12-20 12:00");
            onDialog([](QDialog& warning) { EXPECT_NE(qobject_cast<QMessageBox*>(&warning), nullptr); });
            click(form, "Сохранить");
            ASSERT_TRUE(form.isVisible());
            EXPECT_EQ(edits[0]->text(), "Премьера");
            edits[1]->setText("2026-12-22 12:00");
            click(form, "Сохранить");
        });
        click(schedule, "Добавить сеанс");
        ASSERT_EQ(model.screenings().size(), 5u);
        onDialog([](QDialog& form) {
            form.findChild<QLineEdit*>()->setText("Утренний показ");
            click(form, "Сохранить");
        });
        click(schedule, "Изменить");
        EXPECT_EQ(model.screening(5).title, "Утренний показ");
        onDialog(confirm);
        click(schedule, "Удалить");
    });
    click(window, "Сеансы");
    EXPECT_EQ(model.screenings().size(), 4u);
}

TEST_F(Window, UpdatesOwnerBeforeCancellingGroup) {
    std::vector<cinema::PassengerSeat> requests;
    requests.push_back({{1, 1}, "Иван"});
    requests.push_back({{1, 2}, "Мария"});
    model.book(1, std::move(requests));
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    onDialog([](QDialog& tickets) {
        onDialog([](QDialog& form) {
            form.findChild<QLineEdit*>()->setText("Иван Петров");
            click(form, "Сохранить");
        });
        click(tickets, "Изменить ФИО");
        onDialog(confirm);
        click(tickets, "Отменить всю бронь");
    });
    click(window, "Билеты");
    EXPECT_EQ(model.bookedCount(1), 0);
    ASSERT_EQ(model.history().size(), 2u);
    EXPECT_EQ(model.history().front().ticket.owner, "Иван Петров");
}

TEST_F(Window, ConfirmsGroupCancellationFromSeatPlan) {
    std::vector<cinema::PassengerSeat> requests;
    requests.push_back({{1, 2}, "Анна"});
    model.book(1, std::move(requests));
    App window(model);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    window.findChild<QPushButton*>("seat_1_2")->click();
    onDialog(confirm);
    click(window, "Отменить бронь");
    EXPECT_TRUE(model.bookings().empty());
    EXPECT_EQ(model.history().size(), 1u);
    EXPECT_EQ(window.findChild<QLabel*>("availability")->text(), "Свободно 48 из 48");
}

} // namespace

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
#ifndef Q_OS_WIN
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QApplication application(argc, argv);
    return RUN_ALL_TESTS();
}
