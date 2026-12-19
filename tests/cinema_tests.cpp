#include "booking_file.hpp"
#include "cinema.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace cinema;

class FailingStore final : public MemoryStore {
public:
    void save(const BookingData& updated) const override;
    bool rejectWrites = false;
};

void FailingStore::save(const BookingData& updated) const {
    if (rejectWrites) {
        throw std::runtime_error("Storage is unavailable");
    }
    MemoryStore::save(updated);
}

std::vector<PassengerSeat> passengers(std::initializer_list<Seat> seats) {
    std::vector<PassengerSeat> result;
    for (const Seat seat : seats) result.push_back({seat, "Тестовый зритель"});
    return result;
}

TEST(Booking, IssuesNamedTicketsInSeatOrder) {
    MemoryStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{2, 2}, {1, 1}}));
    EXPECT_EQ(id, 1);
    EXPECT_EQ(cinema.bookingAt(1, {1, 1}), id);
    EXPECT_EQ(cinema.bookingAt(1, {2, 2}), id);
    const std::vector<Ticket>& tickets = cinema.booking(id).tickets;
    ASSERT_EQ(tickets.size(), 2u);
    EXPECT_EQ(tickets[0].seat, (Seat{1, 1}));
    EXPECT_EQ(tickets[1].seat, (Seat{2, 2}));
    EXPECT_EQ(cinema.bookedCount(1), 2);
}

TEST(Booking, ConflictRejectsGroupButNotOtherScreenings) {
    MemoryStore storage;
    Cinema cinema(storage);
    cinema.book(1, passengers({{1, 1}}));
    EXPECT_THROW(cinema.book(1, passengers({{1, 1}, {1, 2}})), SeatOccupied);
    EXPECT_FALSE(cinema.bookingAt(1, {1, 2}));
    EXPECT_EQ(cinema.bookedCount(1), 1);
    EXPECT_EQ(cinema.book(2, passengers({{1, 1}})), 2);
}

TEST(Booking, CancelsWholeGroup) {
    MemoryStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{1, 1}, {1, 2}}));
    const int other = cinema.book(2, passengers({{1, 1}}));
    cinema.cancel(id);
    EXPECT_FALSE(cinema.bookingAt(1, {1, 1}));
    EXPECT_FALSE(cinema.bookingAt(1, {1, 2}));
    EXPECT_EQ(cinema.bookingAt(2, {1, 1}), other);
    EXPECT_THROW(cinema.booking(id), std::invalid_argument);
    EXPECT_EQ(cinema.book(1, passengers({{1, 1}})), 3);
}

TEST(Booking, RejectsInvalidInput) {
    MemoryStore storage;
    Cinema cinema(storage);
    EXPECT_THROW(cinema.book(1, passengers({})), std::invalid_argument);
    EXPECT_THROW(cinema.book(1, passengers({{0, 2}})), std::invalid_argument);
    EXPECT_THROW(cinema.book(1, passengers({{1, maxSeatsPerRow + 1}})), std::invalid_argument);
    EXPECT_THROW(cinema.book(1, passengers({{1, 2}, {1, 2}})), std::invalid_argument);
    EXPECT_THROW(cinema.book(999, passengers({{1, 1}})), std::invalid_argument);
    EXPECT_THROW(cinema.cancel(999), std::invalid_argument);
    EXPECT_EQ(storage.load().nextId, 1);
}

TEST(Storage, RollsBackFailedWrite) {
    FailingStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{1, 1}}));
    storage.rejectWrites = true;
    EXPECT_THROW(cinema.book(1, passengers({{1, 2}})), std::runtime_error);
    EXPECT_THROW(cinema.cancel(id), std::runtime_error);
    EXPECT_EQ(cinema.bookingAt(1, {1, 1}), id);
    EXPECT_FALSE(cinema.bookingAt(1, {1, 2}));
    const Cinema restored(storage);
    EXPECT_EQ(restored.bookingAt(1, {1, 1}), id);
    EXPECT_FALSE(restored.bookingAt(1, {1, 2}));
    EXPECT_TRUE(restored.history().empty());
    EXPECT_TRUE(cinema.history().empty());
    storage.rejectWrites = false;
    EXPECT_EQ(cinema.book(1, passengers({{1, 2}})), 2);
}

class TestFiles {
public:
    TestFiles();
    ~TestFiles();

    std::filesystem::path path;
};

TestFiles::TestFiles() {
    const std::filesystem::path base = std::filesystem::temp_directory_path();
    const std::chrono::steady_clock::rep now = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string prefix = "cinema-test-" + std::to_string(now) + "-";
    for (int attempt = 0; ; ++attempt) {
        const std::filesystem::path directory = base / (prefix + std::to_string(attempt));
        if (std::filesystem::create_directory(directory)) {
            path = directory / "bookings.txt";
            break;
        }
    }
}

TestFiles::~TestFiles() {
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    std::filesystem::remove(path.parent_path() / "bookings.txt.tmp", ignored);
    std::filesystem::remove(path.parent_path(), ignored);
}

void checkStoreContract(const BookingStore& store) {
    Cinema issuing(store);
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 2}, "Иван"});
    requests.push_back({{1, 3}, "Анна"});
    const int booking = issuing.book(1, std::move(requests));
    const int cancelled = issuing.booking(booking).tickets.front().id;
    const int retained = issuing.booking(booking).tickets.back().id;
    issuing.cancelTicket(booking, cancelled);

    const Cinema restored(store);
    EXPECT_FALSE(restored.bookingAt(1, {1, 2}));
    EXPECT_EQ(restored.bookingAt(1, {1, 3}), booking);
    EXPECT_EQ(restored.bookedCount(1), 1);
    const Ticket& ticket = restored.booking(booking).tickets.front();
    EXPECT_EQ(ticket.id, retained);
    EXPECT_EQ(ticket.owner, "Анна");
}

TEST(Storage, BothStoresRespectTheContract) {
    TestFiles files;
    MemoryStore memory;
    BookingFile file(files.path);
    checkStoreContract(memory);
    EXPECT_FALSE(std::filesystem::exists(files.path));
    checkStoreContract(file);

    const MemoryStore newDemo;
    const BookingFile reopened(files.path);
    const Cinema demo(newDemo);
    EXPECT_TRUE(demo.bookings().empty());
    const Cinema restored(reopened);
    EXPECT_EQ(restored.bookedCount(1), 1);
}

TEST(Hall, ProtectsActiveSeats) {
    MemoryStore storage;
    Cinema cinema(storage);
    const int hall = cinema.saveHall(0, "Малый зал", 2, 3);
    EXPECT_EQ(cinema.hall(hall).rows, 2);
    cinema.saveHall(hall, "Новый зал", 3, 3);
    const int show = cinema.saveScreening(0, "Пример", "2026-12-20 12:00", 90, hall);
    cinema.setSeatEnabled(hall, {1, 2}, false);
    EXPECT_FALSE(cinema.seatEnabled(hall, {1, 2}));
    EXPECT_THROW(cinema.book(show, passengers({{1, 2}})), std::invalid_argument);
    cinema.setSeatEnabled(hall, {1, 2}, true);
    const int id = cinema.book(show, passengers({{1, 2}}));
    EXPECT_THROW(cinema.setSeatEnabled(hall, {1, 2}, false), std::logic_error);
    EXPECT_THROW(cinema.saveHall(hall, "Новый зал", 3, 1), std::logic_error);
    EXPECT_THROW(cinema.removeHall(hall), std::logic_error);
    cinema.cancel(id);
    cinema.removeScreening(show);
    cinema.removeHall(hall);
    EXPECT_THROW(cinema.hall(hall), std::invalid_argument);
}

TEST(Screening, ValidatesDatesAndConflicts) {
    MemoryStore storage;
    Cinema cinema(storage);
    EXPECT_THROW(cinema.saveScreening(0, "Пересечение", "2026-12-20 12:30", 20, 1), std::logic_error);
    EXPECT_THROW(cinema.saveScreening(0, "Ошибка даты", "2026-02-29 12:30", 20, 2), std::invalid_argument);
    const int show = cinema.saveScreening(0, "Параллельный сеанс", "2026-12-20 12:30", 20, 2);
    cinema.saveScreening(show, "Переименование", "2026-12-20 13:00", 60, 2);
    EXPECT_EQ(cinema.screening(show).title, "Переименование");
    const int id = cinema.book(show, passengers({{1, 1}}));
    EXPECT_THROW(cinema.removeScreening(show), ScreeningLocked);
    EXPECT_THROW(cinema.saveScreening(show, "Перенос", "2026-12-21 13:00", 60, 1), std::logic_error);
    cinema.cancel(id);
    cinema.removeScreening(show);
    EXPECT_THROW(cinema.screening(show), std::invalid_argument);
}

TEST(Storage, RestoresCatalogAndMigratesLegacyFile) {
    TestFiles files;
    BookingFile storage(files.path);
    Cinema first(storage);
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 1}, "Иван Петров"});
    requests.push_back({{1, 2}, "Анна Соколова"});
    const int id = first.book(1, std::move(requests));
    const int newHall = first.saveHall(0, "Архивный зал", 1, 3);
    first.setSeatEnabled(newHall, {1, 2}, false);
    const int newShow = first.saveScreening(0, "Проверка", "2026-12-20 15:00", 80, newHall);
    Cinema reopened(storage);
    EXPECT_EQ(reopened.booking(id).tickets[0].owner, "Иван Петров");
    EXPECT_EQ(reopened.screening(newShow).hallId, newHall);
    EXPECT_FALSE(reopened.seatEnabled(newHall, {1, 2}));
    EXPECT_EQ(reopened.bookingAt(1, {1, 2}), id);
    reopened.cancel(id);
    Cinema afterCancellation(storage);
    EXPECT_FALSE(afterCancellation.bookingAt(1, {1, 2}));
    EXPECT_EQ(afterCancellation.book(1, passengers({{1, 1}})), id + 1);

    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 4 1\n3 3 1 6 8\n";
    Cinema migrated(storage);
    EXPECT_EQ(migrated.booking(3).tickets[0].seat, (Seat{6, 8}));
    EXPECT_TRUE(migrated.booking(3).tickets[0].owner.empty());
    migrated.updateTicketOwner(3, migrated.booking(3).tickets[0].id, "Иван Петров");
    Cinema named(storage);
    EXPECT_EQ(named.booking(3).tickets[0].owner, "Иван Петров");

    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 3 2\n1 1 1 1 1\n2 1 1 1 1\n";
    EXPECT_THROW({ Cinema broken(storage); }, std::logic_error);
    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 2 1\n1 1 1 1\n";
    EXPECT_THROW({ Cinema broken(storage); }, std::runtime_error);
}

TEST(Screening, LocksAllDetailsUntilLastTicketIsCancelled) {
    MemoryStore store;
    Cinema model(store);
    const Screening show = model.screening(1);
    const int id = model.book(1, passengers({{1, 1}, {1, 2}}));
    EXPECT_THROW(model.saveScreening(1, "Другой фильм", show.start, show.duration, 1), ScreeningLocked);
    EXPECT_THROW(model.saveScreening(1, show.title, "2026-12-21 17:00", show.duration, 1), ScreeningLocked);
    EXPECT_THROW(model.saveScreening(1, show.title, show.start, 80, 1), ScreeningLocked);
    EXPECT_THROW(model.saveScreening(1, show.title, show.start, show.duration, 2), ScreeningLocked);
    EXPECT_EQ(model.saveScreening(1, show.title, show.start, show.duration, 1), 1);
    model.cancelTicket(id, model.booking(id).tickets.front().id);
    EXPECT_THROW(model.removeScreening(1), ScreeningLocked);
    EXPECT_EQ(model.screening(1).title, show.title);
    EXPECT_EQ(model.screening(1).start, show.start);
    model.cancel(id);
    EXPECT_EQ(model.saveScreening(1, "Другой фильм", "2026-12-21 17:00", 80, 2), 1);
    EXPECT_EQ(model.screening(1).hallId, 2);
}

TEST(Screening, AcceptsBackToBackShowsAndRejectsOneMinuteOverlap) {
    MemoryStore store;
    Cinema model(store);
    EXPECT_THROW(model.saveScreening(0, "Рано", "2026-12-20 13:39", 60, 1), ScheduleConflict);
    EXPECT_GT(model.saveScreening(0, "Вовремя", "2026-12-20 13:40", 60, 1), 0);
    EXPECT_THROW(model.saveScreening(0, "Ноль", "2026-12-21 10:00", 0, 1), std::invalid_argument);
    EXPECT_THROW(model.saveScreening(0, "Долго", "2026-12-21 10:00", 481, 1), std::invalid_argument);
    EXPECT_THROW(model.saveScreening(0, "Дата", "2026/12/21 10:00", 30, 1), std::invalid_argument);
    EXPECT_GT(model.saveScreening(0, "Февраль", "2028-02-29 23:59", 90, 1), 0);
    EXPECT_THROW(model.saveScreening(0, "Март", "2028-03-01 00:01", 20, 1), ScheduleConflict);
}

TEST(Hall, RejectsInvalidSizeAndDuplicateNames) {
    MemoryStore store;
    Cinema model(store);
    EXPECT_THROW(model.saveHall(0, " Зал 1 ", 2, 2), std::logic_error);
    EXPECT_THROW(model.saveHall(0, "Пустой", 0, 2), std::invalid_argument);
    EXPECT_THROW(model.saveHall(0, "Большой", 1, maxSeatsPerRow + 1), std::invalid_argument);
    EXPECT_EQ(model.halls().size(), 2u);
    EXPECT_EQ(model.screenings().size(), 4u);
}

// GoogleTest constructs a fresh store and model for each ticket scenario.
class Tickets : public ::testing::Test {
protected:
    MemoryStore store;
    Cinema model{store};

    void SetUp() override;
    void TearDown() override;
};

void Tickets::SetUp() {
    ASSERT_TRUE(model.bookings().empty());
    ASSERT_TRUE(model.history().empty());
    ASSERT_EQ(model.bookedCount(1), 0);
}

void Tickets::TearDown() {
    // Reopen the store to check that the model and saved snapshot agree.
    const Cinema restored(store);
    EXPECT_EQ(restored.bookedCount(1), model.bookedCount(1));
    EXPECT_EQ(restored.history().size(), model.history().size());
    for (int seat = 1; seat <= 3; ++seat) {
        EXPECT_EQ(restored.bookingAt(1, {1, seat}), model.bookingAt(1, {1, seat}));
    }
}

TEST_F(Tickets, EditsOwnerAndCancelsIndividually) {
    std::vector<PassengerSeat> invalid;
    invalid.push_back({{1, 1}, "   "});
    EXPECT_THROW(model.book(1, std::move(invalid)), std::invalid_argument);
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 1}, " Иван Петров "});
    requests.push_back({{1, 2}, "Анна Соколова"});
    const int id = model.book(1, std::move(requests));
    ASSERT_EQ(model.booking(id).tickets.size(), 2u);
    const Ticket first = model.booking(id).tickets[0];
    const Ticket second = model.booking(id).tickets[1];
    EXPECT_EQ(first.owner, "Иван Петров");
    EXPECT_EQ(second.owner, "Анна Соколова");
    EXPECT_NE(first.id, second.id);
    model.updateTicketOwner(id, second.id, "Анна Иванова");
    EXPECT_EQ(model.booking(id).tickets[1].owner, "Анна Иванова");
    model.cancelTicket(id, first.id);
    EXPECT_FALSE(model.bookingAt(1, {1, 1}));
    EXPECT_EQ(model.bookingAt(1, {1, 2}), id);
    model.cancelTicket(id, second.id);
    EXPECT_EQ(model.bookedCount(1), 0);
    const int next = model.book(1, passengers({{1, 1}}));
    EXPECT_TRUE(model.booking(next).tickets[0].id > second.id);
}

TEST_F(Tickets, ChargesMixedFaresInSeatOrder) {
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 3}, "Борис", std::make_unique<VipRate>()});
    requests.push_back({{1, 2}, "Анна"});
    const int id = model.book(1, std::move(requests));
    const std::vector<Ticket>& tickets = model.booking(id).tickets;
    ASSERT_EQ(tickets.size(), 2u);
    EXPECT_EQ(tickets.front().price, 300);
    EXPECT_EQ(tickets.back().price, 450);
    EXPECT_EQ(tickets.back().owner, "Борис");
    EXPECT_EQ(tickets.back().fare, Fare::Vip);
    EXPECT_EQ(tickets.front().price + tickets.back().price, 750);
}

TEST_F(Tickets, UsesTheSuppliedPriceForTheSameFareCode) {
    class DiscountRate final : public TicketRate {
    public:
        Fare code() const override { return Fare::Regular; }
        int price() const override { return 175; }
    };
    std::vector<PassengerSeat> seats;
    seats.push_back({{1, 1}, "Анна", std::make_unique<DiscountRate>()});
    seats.push_back({{1, 2}, "Борис", std::make_unique<RegularRate>()});
    const int id = model.book(1, std::move(seats));
    const std::vector<Ticket>& tickets = model.booking(id).tickets;
    ASSERT_EQ(tickets.size(), 2u);
    EXPECT_EQ(tickets.front().fare, tickets.back().fare);
    EXPECT_EQ(tickets.front().price, 175);
    EXPECT_EQ(tickets.back().price, 300);
    const Cinema restored(store);
    EXPECT_EQ(restored.booking(id).tickets.front().price, 175);
}

TEST_F(Tickets, RejectsMissingAndLegacyRatesForNewTickets) {
    class LegacyRate final : public TicketRate {
    public:
        Fare code() const override { return Fare::Legacy; }
        int price() const override { return 0; }
    };
    std::vector<PassengerSeat> missing;
    missing.push_back({{1, 1}, "Анна", nullptr});
    EXPECT_THROW(model.book(1, std::move(missing)), std::invalid_argument);
    std::vector<PassengerSeat> legacy;
    legacy.push_back({{1, 1}, "Анна", std::make_unique<LegacyRate>()});
    EXPECT_THROW(model.book(1, std::move(legacy)), std::invalid_argument);
    EXPECT_TRUE(model.bookings().empty());
    EXPECT_EQ(store.load().nextTicketId, 1);
}

TEST(History, KeepsOriginalDetailsAfterRebookingAndDeletingShow) {
    TestFiles files;
    BookingFile file(files.path);
    Cinema model(file);
    const Screening show = model.screening(1);
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 1}, "Анна", std::make_unique<VipRate>()});
    requests.push_back({{1, 2}, "Борис"});
    const int id = model.book(1, std::move(requests));
    const int first = model.booking(id).tickets.front().id;
    model.updateTicketOwner(id, first, "Анна \"А\" Смирнова");
    model.cancelTicket(id, first);
    ASSERT_EQ(model.history().size(), 1u);
    EXPECT_THROW(model.cancelTicket(id, first), std::invalid_argument);
    const int fresh = model.book(1, passengers({{1, 1}}));
    const Cinema other(file);
    EXPECT_EQ(other.bookingAt(1, {1, 1}), fresh);
    EXPECT_EQ(other.bookingAt(1, {1, 2}), id);
    ASSERT_EQ(other.history().size(), 1u);
    model.cancel(id);
    model.cancel(fresh);
    model.removeScreening(1);
    const Cinema restored(file);
    ASSERT_EQ(restored.history().size(), 3u);
    const CancelledTicket& record = restored.history().front();
    EXPECT_EQ(record.ticket.owner, "Анна \"А\" Смирнова");
    EXPECT_EQ(record.ticket.price, 450);
    EXPECT_EQ(record.ticket.fare, Fare::Vip);
    EXPECT_EQ(record.ticket.id, first);
    EXPECT_EQ(record.bookingId, id);
    EXPECT_EQ(record.hallName, "Зал 1");
    EXPECT_EQ(record.start, show.start);
    EXPECT_EQ(record.title, show.title);
    EXPECT_TRUE(restored.bookings().empty());
}

TEST(History, WholeGroupIsArchivedExactlyOnce) {
    MemoryStore store;
    Cinema model(store);
    const int id = model.book(1, passengers({{1, 1}, {1, 2}}));
    model.cancel(id);
    EXPECT_THROW(model.cancel(id), std::invalid_argument);
    ASSERT_EQ(model.history().size(), 2u);
    EXPECT_NE(model.history()[0].ticket.id, model.history()[1].ticket.id);
    EXPECT_EQ(model.bookedCount(1), 0);
}

TEST(Storage, MigratesCinema2WithoutInventingPrices) {
    TestFiles files;
    std::ofstream(files.path) << "CINEMA2 2 2 2 3\n1 1 1\n1 \"Hall\" 2 2 0\n"
                             << "1 1 60 \"2026-12-20 12:00\" \"Film\"\n1 1 1\n2 1 2 \"Anna\"\n";
    BookingFile file(files.path);
    Cinema model(file);
    EXPECT_EQ(model.booking(1).tickets.front().fare, Fare::Legacy);
    EXPECT_EQ(model.booking(1).tickets.front().owner, "Anna");
    model.cancel(1);
    std::vector<PassengerSeat> requests;
    requests.push_back({{1, 2}, "Анна", std::make_unique<VipRate>()});
    const int id = model.book(1, std::move(requests));
    const Cinema reopened(file);
    EXPECT_EQ(reopened.booking(id).tickets.front().id, 3);
    EXPECT_EQ(reopened.booking(id).tickets.front().price, 450);
    ASSERT_EQ(reopened.history().size(), 1u);
    EXPECT_EQ(reopened.history().front().ticket.price, 0);
}

TEST(Storage, RejectsBrokenHistoryAndDuplicateTicketNumbers) {
    TestFiles files;
    BookingFile file(files.path);
    std::ofstream(files.path) << "CINEMA3 2 2 2 3\n0 0 0 1\n1 1";
    EXPECT_THROW(file.load(), std::runtime_error);
    MemoryStore store;
    Cinema model(store);
    const int id = model.book(1, passengers({{1, 1}, {1, 2}}));
    model.cancelTicket(id, 1);
    BookingData data = store.load();
    data.history.front().ticket.id = 2;
    store.save(data);
    EXPECT_THROW({ Cinema broken(store); }, std::runtime_error);
}

} // namespace
