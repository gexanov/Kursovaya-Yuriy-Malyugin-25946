#include "booking_file.hpp"
#include "cinema.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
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

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <class Error, class Operation>
void requireError(Operation operation) {
    try {
        operation();
    } catch (const Error&) {
        return;
    }
    throw std::runtime_error("Expected an exception");
}

std::vector<PassengerSeat> passengers(std::initializer_list<Seat> seats) {
    std::vector<PassengerSeat> result;
    for (const Seat seat : seats) result.push_back({seat, "Тестовый зритель"});
    return result;
}

void booksSeveralSeats() {
    MemoryStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{2, 2}, {1, 1}}));
    require(id == 1, "The first booking should have number 1");
    require(cinema.bookingAt(1, {1, 1}) == id, "The first seat must be booked");
    require(cinema.bookingAt(1, {2, 2}) == id, "The second seat must be booked");
    const std::vector<Ticket>& tickets = cinema.booking(id).tickets;
    require(tickets.size() == 2 && tickets[0].seat == Seat{1, 1} && tickets[1].seat == Seat{2, 2},
            "The booking should contain both tickets in hall order");
    require(cinema.bookedCount(1) == 2, "The hall total must include both booked seats");
}

void rejectsCollisionAndSeparatesScreenings() {
    MemoryStore storage;
    Cinema cinema(storage);
    cinema.book(1, passengers({{1, 1}}));
    requireError<std::logic_error>([&] { cinema.book(1, passengers({{1, 1}, {1, 2}})); });
    require(!cinema.bookingAt(1, {1, 2}), "A partially conflicting booking must fail as a group");
    require(cinema.bookedCount(1) == 1, "A rejected booking must not change the count");
    require(cinema.book(2, passengers({{1, 1}})) == 2, "A different screening may book the same seat");
}

void releasesAllSeatsOnCancellation() {
    MemoryStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{1, 1}, {1, 2}}));
    const int other = cinema.book(2, passengers({{1, 1}}));
    cinema.cancel(id);
    require(!cinema.bookingAt(1, {1, 1}), "Cancellation must free the first seat");
    require(!cinema.bookingAt(1, {1, 2}), "Cancellation must free the second seat");
    require(cinema.bookingAt(2, {1, 1}) == other, "Cancellation must leave other screenings alone");
    requireError<std::invalid_argument>([&] { cinema.booking(id); });
    require(cinema.book(1, passengers({{1, 1}})) == 3, "Cancelled identifiers must not be reused");
}

void rejectsInvalidInput() {
    MemoryStore storage;
    Cinema cinema(storage);
    requireError<std::invalid_argument>([&] { cinema.book(1, passengers({})); });
    requireError<std::invalid_argument>([&] { cinema.book(1, passengers({{0, 2}})); });
    requireError<std::invalid_argument>([&] { cinema.book(1, passengers({{1, maxSeatsPerRow + 1}})); });
    requireError<std::invalid_argument>([&] { cinema.book(1, passengers({{1, 2}, {1, 2}})); });
    requireError<std::invalid_argument>([&] { cinema.book(999, passengers({{1, 1}})); });
    requireError<std::invalid_argument>([&] { cinema.cancel(999); });
    require(storage.load().nextId == 1, "Invalid operations must not consume an identifier");
}

void preservesStateOnWriteError() {
    FailingStore storage;
    Cinema cinema(storage);
    const int id = cinema.book(1, passengers({{1, 1}}));
    storage.rejectWrites = true;
    requireError<std::runtime_error>([&] { cinema.book(1, passengers({{1, 2}})); });
    requireError<std::runtime_error>([&] { cinema.cancel(id); });
    require(cinema.bookingAt(1, {1, 1}) == id, "Failed cancellation must keep existing booking");
    require(!cinema.bookingAt(1, {1, 2}), "Failed save must keep new seats free");
    const Cinema restored(storage);
    require(restored.bookingAt(1, {1, 1}) == id && !restored.bookingAt(1, {1, 2}),
            "Rejected writes must preserve the stored snapshot");
    storage.rejectWrites = false;
    require(cinema.book(1, passengers({{1, 2}})) == 2, "Failed save must not consume an identifier");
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
    const int booking = issuing.book(1, {{{1, 2}, "Иван"}, {{1, 3}, "Анна"}});
    const int cancelled = issuing.booking(booking).tickets.front().id;
    const int retained = issuing.booking(booking).tickets.back().id;
    issuing.cancelTicket(booking, cancelled);

    const Cinema restored(store);
    require(!restored.bookingAt(1, {1, 2}), "The cancelled seat must be free after loading");
    require(restored.bookingAt(1, {1, 3}) == booking && restored.bookedCount(1) == 1,
            "The other seat must remain in the original booking");
    const Ticket& ticket = restored.booking(booking).tickets.front();
    require(ticket.id == retained && ticket.owner == "Анна", "The remaining ticket must keep its identity");
}

void checksPolymorphicStorage() {
    TestFiles files;
    MemoryStore memory;
    BookingFile file(files.path);
    checkStoreContract(memory);
    require(!std::filesystem::exists(files.path), "Demo bookings must stay in memory");
    checkStoreContract(file);

    const MemoryStore newDemo;
    const BookingFile reopened(files.path);
    require(Cinema(newDemo).bookings().empty(), "A new demo must start with an empty plan");
    require(Cinema(reopened).bookedCount(1) == 1, "The file must retain the booking across store instances");
}

void managesHallsAndSeats() {
    MemoryStore storage;
    Cinema cinema(storage);
    const int hall = cinema.saveHall(0, "Малый зал", 2, 3);
    require(cinema.hall(hall).rows == 2, "New hall should have its requested size");
    cinema.saveHall(hall, "Новый зал", 3, 3);
    const int show = cinema.saveScreening(0, "Пример", "2026-12-20 12:00", 90, hall);
    cinema.setSeatEnabled(hall, {1, 2}, false);
    require(!cinema.seatEnabled(hall, {1, 2}), "Closed seat should be unavailable");
    requireError<std::invalid_argument>([&] { cinema.book(show, passengers({{1, 2}})); });
    cinema.setSeatEnabled(hall, {1, 2}, true);
    const int id = cinema.book(show, passengers({{1, 2}}));
    requireError<std::logic_error>([&] { cinema.setSeatEnabled(hall, {1, 2}, false); });
    requireError<std::logic_error>([&] { cinema.saveHall(hall, "Новый зал", 3, 1); });
    requireError<std::logic_error>([&] { cinema.removeHall(hall); });
    cinema.cancel(id);
    cinema.removeScreening(show);
    cinema.removeHall(hall);
    requireError<std::invalid_argument>([&] { cinema.hall(hall); });
}

void managesScreenings() {
    MemoryStore storage;
    Cinema cinema(storage);
    requireError<std::logic_error>([&] {
        cinema.saveScreening(0, "Пересечение", "2026-12-20 12:30", 20, 1);
    });
    requireError<std::invalid_argument>([&] {
        cinema.saveScreening(0, "Ошибка даты", "2026-02-29 12:30", 20, 2);
    });
    const int show = cinema.saveScreening(0, "Параллельный сеанс", "2026-12-20 12:30", 20, 2);
    cinema.saveScreening(show, "Переименование", "2026-12-20 13:00", 60, 2);
    require(cinema.screening(show).title == "Переименование", "Editing should keep the screening id");
    const int id = cinema.book(show, passengers({{1, 1}}));
    requireError<std::logic_error>([&] { cinema.removeScreening(show); });
    requireError<std::logic_error>([&] {
        cinema.saveScreening(show, "Перенос", "2026-12-21 13:00", 60, 1);
    });
    cinema.cancel(id);
    cinema.removeScreening(show);
    requireError<std::invalid_argument>([&] { cinema.screening(show); });
}

void assignsAndCancelsIndividualTickets() {
    MemoryStore storage;
    Cinema cinema(storage);
    requireError<std::invalid_argument>([&] { cinema.book(1, {{{1, 1}, "   "}}); });
    const int id = cinema.book(1, {{{1, 1}, " Иван Петров "}, {{1, 2}, "Анна Соколова"}});
    const Ticket first = cinema.booking(id).tickets[0];
    const Ticket second = cinema.booking(id).tickets[1];
    require(first.owner == "Иван Петров" && second.owner == "Анна Соколова" && first.id != second.id,
            "Each seat should have a separately numbered named ticket");
    cinema.updateTicketOwner(id, second.id, "Анна Иванова");
    require(cinema.booking(id).tickets[1].owner == "Анна Иванова", "Owner must be editable");
    cinema.cancelTicket(id, first.id);
    require(!cinema.bookingAt(1, {1, 1}) && cinema.bookingAt(1, {1, 2}) == id,
            "Cancelling one ticket must release only that ticket's seat");
    cinema.cancelTicket(id, second.id);
    require(cinema.bookedCount(1) == 0, "Cancelling the last ticket must close the booking");
    const int next = cinema.book(1, passengers({{1, 1}}));
    require(cinema.booking(next).tickets[0].id > second.id, "Cancelled ticket numbers must not be reused");
}

void roundTripsTheFile() {
    TestFiles files;
    BookingFile storage(files.path);
    Cinema first(storage);
    const int id = first.book(1, {{{1, 1}, "Иван Петров"}, {{1, 2}, "Анна Соколова"}});
    const int newHall = first.saveHall(0, "Архивный зал", 1, 3);
    first.setSeatEnabled(newHall, {1, 2}, false);
    const int newShow = first.saveScreening(0, "Проверка", "2026-12-20 15:00", 80, newHall);
    Cinema reopened(storage);
    require(reopened.booking(id).tickets[0].owner == "Иван Петров", "Owner must survive reopening");
    require(reopened.screening(newShow).hallId == newHall &&
            !reopened.seatEnabled(newHall, {1, 2}), "Edited catalog must survive reopening");
    require(reopened.bookingAt(1, {1, 2}) == id, "A saved booking must survive reopening");
    reopened.cancel(id);
    Cinema afterCancellation(storage);
    require(!afterCancellation.bookingAt(1, {1, 2}), "Cancellation must survive reopening");
    require(afterCancellation.book(1, passengers({{1, 1}})) == id + 1, "Sequence must persist even when all bookings are cancelled");

    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 4 1\n3 3 1 6 8\n";
    Cinema migrated(storage);
    require(migrated.booking(3).tickets[0].seat == Seat{6, 8}, "Legacy booking must keep its seat");
    require(migrated.booking(3).tickets[0].owner.empty(), "Legacy tickets did not have owners");
    migrated.updateTicketOwner(3, migrated.booking(3).tickets[0].id, "Иван Петров");
    Cinema named(storage);
    require(named.booking(3).tickets[0].owner == "Иван Петров", "Legacy owner must be editable");

    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 3 2\n1 1 1 1 1\n2 1 1 1 1\n";
    requireError<std::logic_error>([&] { Cinema broken(storage); });
    std::ofstream(files.path, std::ios::trunc) << "CINEMA1 2 1\n1 1 1 1\n";
    requireError<std::runtime_error>([&] { Cinema broken(storage); });
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 2) {
        return 2;
    }
    const std::string_view scenario(argv[1]);
    try {
        if (scenario == "booking") booksSeveralSeats();
        else if (scenario == "collision") rejectsCollisionAndSeparatesScreenings();
        else if (scenario == "cancellation") releasesAllSeatsOnCancellation();
        else if (scenario == "invalid") rejectsInvalidInput();
        else if (scenario == "storage_failure") preservesStateOnWriteError();
        else if (scenario == "file") roundTripsTheFile();
        else if (scenario == "halls") managesHallsAndSeats();
        else if (scenario == "screenings") managesScreenings();
        else if (scenario == "tickets") assignsAndCancelsIndividualTickets();
        else if (scenario == "polymorphism") checksPolymorphicStorage();
        else return 2;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << scenario << ": " << error.what() << '\n';
        return 1;
    }
}
