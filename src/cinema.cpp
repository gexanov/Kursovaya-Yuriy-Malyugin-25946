#include "cinema.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace cinema {
namespace {

template<class Iterator>
Iterator requireIdIterator(Iterator first, Iterator last, int id) {
    for (Iterator current = first; current != last; ++current) {
        if (current->id == id) return current;
    }
    throw std::invalid_argument("Запись не найдена");
}

template<class Entry>
Entry& requireId(std::vector<Entry>& entries, int id) {
    return *requireIdIterator(entries.begin(), entries.end(), id);
}

template<class Entry>
const Entry& requireId(const std::vector<Entry>& entries, int id) {
    return *requireIdIterator(entries.begin(), entries.end(), id);
}

template<class Entry>
void removeById(std::vector<Entry>& entries, int id) {
    entries.erase(requireIdIterator(entries.begin(), entries.end(), id));
}

int issue(int& next) {
    if (next >= std::numeric_limits<int>::max()) {
        throw std::overflow_error("Закончились свободные номера");
    }
    return next++;
}

bool isNonspace(unsigned char value) {
    return !std::isspace(value);
}

std::string checkedText(std::string text, const char* error) {
    const std::string::const_iterator first = std::find_if(text.cbegin(), text.cend(), isNonspace);
    const std::string::const_iterator last = std::find_if(text.crbegin(), text.crend(), isNonspace).base();
    if (first == text.end() || last - first > 180 ||
        std::any_of(first, last, [](unsigned char c) { return c < 32; })) {
        throw std::invalid_argument(error);
    }
    return std::string(first, last);
}

bool fits(const Hall& hall, Seat seat) {
    return seat.row >= 1 && seat.row <= hall.rows &&
           seat.number >= 1 && seat.number <= hall.seatsPerRow;
}

bool enabled(const Hall& hall, Seat seat) {
    return fits(hall, seat) && std::find(hall.disabled.begin(), hall.disabled.end(), seat) == hall.disabled.end();
}

[[noreturn]] void rejectInvalidDate() {
    throw std::invalid_argument("Введите дату и время в формате ГГГГ-ММ-ДД ЧЧ:ММ");
}

int dateField(const std::string& value, int offset, int length) {
    int result = 0;
    for (int i = offset; i < offset + length; ++i) {
        const char digit = value[i];
        if (digit < '0' || digit > '9') rejectInvalidDate();
        result = result * 10 + (digit - '0');
    }
    return result;
}

bool isLeapYear(int year) {
    // The accepted interval is 2000–2099.
    return year % 4 == 0;
}

int startMinute(const std::string& value) {
    if (value.size() != 16 || value[4] != '-' || value[7] != '-' || value[10] != ' ' || value[13] != ':') {
        rejectInvalidDate();
    }
    const int year = dateField(value, 0, 4);
    const int month = dateField(value, 5, 2);
    const int day = dateField(value, 8, 2);
    const int hour = dateField(value, 11, 2);
    const int minute = dateField(value, 14, 2);
    const int daysInMonth[] = {31, isLeapYear(year) ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1 ||
        day > daysInMonth[month - 1] || hour > 23 || minute > 59) {
        rejectInvalidDate();
    }
    int days = day - 1;
    for (int y = 2000; y < year; ++y) days += isLeapYear(y) ? 366 : 365;
    for (int m = 1; m < month; ++m) days += daysInMonth[m - 1];
    return days * 1440 + hour * 60 + minute;
}

bool hasBookings(const BookingData& data, int screeningId) {
    return std::any_of(data.bookings.begin(), data.bookings.end(),
                       [screeningId](const Booking& item) { return item.screeningId == screeningId; });
}

template<class Entry>
void checkIds(const std::vector<Entry>& entries, int next) {
    if (next <= 0) throw std::runtime_error("Повреждена нумерация");
    std::set<int> ids;
    for (const Entry& item : entries) {
        if (item.id <= 0 || item.id >= next || !ids.insert(item.id).second) {
            throw std::runtime_error("Обнаружен неверный или повторный номер");
        }
    }
}

struct ScreeningInterval {
    int hallId;
    int start;
    int end;
};

bool startsBefore(const ScreeningInterval& first, const ScreeningInterval& second) {
    return std::tie(first.hallId, first.start) < std::tie(second.hallId, second.start);
}

void validateTicket(const Ticket& ticket, int nextId, std::set<int>& ids) {
    if (ticket.id <= 0 || ticket.id >= nextId || !ids.insert(ticket.id).second) {
        throw std::runtime_error("Обнаружен неверный или повторный номер билета");
    }
    if (ticket.fare == Fare::Legacy) {
        if (ticket.price != 0) throw std::runtime_error("Некорректная цена старого билета");
    } else {
        if (!isSaleFare(ticket.fare) || ticket.price <= 0) {
            throw std::runtime_error("Некорректный тариф или цена билета");
        }
        if (ticket.owner.empty()) throw std::runtime_error("Не указан владелец билета");
    }
    if (!ticket.owner.empty()) checkedText(ticket.owner, "Введите ФИО владельца билета");
}

void archiveTicket(BookingData& data, const Booking& booking, const Ticket& ticket) {
    const Screening& show = requireId(data.screenings, booking.screeningId);
    const Hall& hall = requireId(data.halls, show.hallId);
    data.history.push_back({booking.id, show.id, show.title, show.start, hall.name, ticket});
}

void validate(const BookingData& data) {
    if (data.halls.size() > maxHalls || data.screenings.size() > maxScreenings) {
        throw std::length_error("Достигнут предел количества залов или сеансов");
    }
    checkIds(data.halls, data.nextHallId);
    checkIds(data.screenings, data.nextScreeningId);
    checkIds(data.bookings, data.nextId);
    if (data.nextTicketId <= 0) throw std::runtime_error("Повреждена нумерация билетов");

    std::set<std::string> hallNames;
    for (const Hall& hall : data.halls) {
        if (!hallNames.insert(checkedText(hall.name, "Введите название зала")).second) {
            throw std::logic_error("Зал с таким названием уже есть");
        }
        if (hall.rows < 1 || hall.rows > maxRows || hall.seatsPerRow < 1 || hall.seatsPerRow > maxSeatsPerRow) {
            throw std::invalid_argument("Допустимо от 1 до 6 рядов и от 1 до 8 мест в ряду");
        }
        std::set<Seat> disabled;
        for (const Seat seat : hall.disabled) {
            if (!fits(hall, seat) || !disabled.insert(seat).second) {
                throw std::runtime_error("В зале есть некорректная запись о закрытом месте");
            }
        }
    }

    std::vector<ScreeningInterval> intervals;
    for (const Screening& screening : data.screenings) {
        requireId(data.halls, screening.hallId);
        checkedText(screening.title, "Введите название фильма");
        if (screening.duration < 1 || screening.duration > 480) {
            throw std::invalid_argument("Длительность должна быть от 1 до 480 минут");
        }
        const int first = startMinute(screening.start);
        intervals.push_back({screening.hallId, first, first + screening.duration});
    }
    // Sorting by hall and start time makes adjacent intervals sufficient for the overlap check.
    std::sort(intervals.begin(), intervals.end(), startsBefore);
    for (std::size_t i = 1; i < intervals.size(); ++i) {
        const ScreeningInterval& previous = intervals[i - 1];
        const ScreeningInterval& current = intervals[i];
        if (previous.hallId == current.hallId && previous.end > current.start) {
            throw ScheduleConflict("В этом зале уже есть сеанс на указанное время");
        }
    }

    std::set<int> tickets;
    // Occupancy belongs to a screening. Other showings reuse the same physical seats.
    std::set<std::tuple<int, int, int>> occupied;
    for (const Booking& booking : data.bookings) {
        const Screening& screening = requireId(data.screenings, booking.screeningId);
        const Hall& hall = requireId(data.halls, screening.hallId);
        if (booking.tickets.empty()) throw std::runtime_error("Бронь без билетов");
        for (const Ticket& ticket : booking.tickets) {
            validateTicket(ticket, data.nextTicketId, tickets);
            if (!enabled(hall, ticket.seat)) {
                throw std::logic_error("Место с действующим билетом должно оставаться в зале открытым");
            }
            if (!occupied.emplace(screening.id, ticket.seat.row, ticket.seat.number).second) {
                throw SeatOccupied("Место уже занято на этом сеансе");
            }
        }
    }
    // A cancelled seat may have been rebooked or removed from the current plan.
    for (const CancelledTicket& record : data.history) {
        validateTicket(record.ticket, data.nextTicketId, tickets);
        const Seat seat = record.ticket.seat;
        if (record.bookingId < 1 || record.bookingId >= data.nextId ||
            record.screeningId < 1 || record.screeningId >= data.nextScreeningId ||
            seat.row < 1 || seat.row > maxRows || seat.number < 1 || seat.number > maxSeatsPerRow) {
            throw std::runtime_error("Некорректная запись в истории отмен");
        }
        checkedText(record.title, "В истории нет названия фильма");
        checkedText(record.hallName, "В истории нет названия зала");
        startMinute(record.start);
    }
}

} // namespace

bool operator==(Seat first, Seat second) {
    return first.row == second.row && first.number == second.number;
}

bool operator<(Seat first, Seat second) {
    return std::tie(first.row, first.number) < std::tie(second.row, second.number);
}

BookingData demoData() {
    BookingData data;
    data.nextHallId = 3;
    data.nextScreeningId = 5;
    data.halls = {{1, "Зал 1", 6, 8, {}}, {2, "Зал 2", 4, 6, {}}};
    data.screenings = {
        {1, "Маяк на краю света", "2026-12-20 12:00", 100, 1},
        {2, "Орбита", "2026-12-20 15:30", 110, 1},
        {3, "Город после дождя", "2026-12-20 19:00", 95, 1},
        {4, "Орбита", "2026-12-20 19:00", 110, 2},
    };
    return data;
}

BookingStore::~BookingStore() = default;

BookingData MemoryStore::load() const {
    return snapshot_;
}

void MemoryStore::save(const BookingData& data) const {
    BookingData copy = data;
    snapshot_ = std::move(copy);
}

Cinema::Cinema(const BookingStore& store) : store_(store), data_(store.load()) {
    validate(data_);
}

const std::vector<Hall>& Cinema::halls() const noexcept { return data_.halls; }
const std::vector<Screening>& Cinema::screenings() const noexcept { return data_.screenings; }
const std::vector<Booking>& Cinema::bookings() const noexcept { return data_.bookings; }
const std::vector<CancelledTicket>& Cinema::history() const noexcept { return data_.history; }
const Hall& Cinema::hall(int id) const { return requireId(data_.halls, id); }
const Screening& Cinema::screening(int id) const { return requireId(data_.screenings, id); }
const Booking& Cinema::booking(int id) const { return requireId(data_.bookings, id); }

int Cinema::saveHall(int id, std::string name, int rows, int seatsPerRow) {
    name = checkedText(std::move(name), "Введите название зала");
    BookingData updated = data_;
    if (id == 0) {
        id = issue(updated.nextHallId);
        updated.halls.push_back({id, std::move(name), rows, seatsPerRow, {}});
    } else {
        Hall& item = requireId(updated.halls, id);
        item.name = std::move(name);
        item.rows = rows;
        item.seatsPerRow = seatsPerRow;
        item.disabled.erase(std::remove_if(item.disabled.begin(), item.disabled.end(),
                                           [&](Seat seat) { return !fits(item, seat); }), item.disabled.end());
    }
    commit(std::move(updated));
    return id;
}

void Cinema::removeHall(int id) {
    if (std::any_of(data_.screenings.begin(), data_.screenings.end(),
                    [id](const Screening& item) { return item.hallId == id; })) {
        throw std::logic_error("Сначала удалите или перенесите сеансы этого зала");
    }
    BookingData updated = data_;
    removeById(updated.halls, id);
    commit(std::move(updated));
}

bool Cinema::seatEnabled(int hallId, Seat seat) const {
    return enabled(hall(hallId), seat);
}

void Cinema::setSeatEnabled(int hallId, Seat seat, bool available) {
    BookingData updated = data_;
    Hall& item = requireId(updated.halls, hallId);
    if (!fits(item, seat)) throw std::invalid_argument("Место вне границ зала");
    const std::vector<Seat>::const_iterator found = std::find(item.disabled.cbegin(), item.disabled.cend(), seat);
    if (available && found != item.disabled.end()) {
        item.disabled.erase(found);
    } else if (!available && found == item.disabled.end()) {
        item.disabled.push_back(seat);
    } else {
        return;
    }
    commit(std::move(updated));
}

int Cinema::saveScreening(int id, std::string title, std::string start, int duration, int hallId) {
    title = checkedText(std::move(title), "Введите название фильма");
    BookingData updated = data_;
    if (id == 0) {
        id = issue(updated.nextScreeningId);
        updated.screenings.push_back({id, std::move(title), std::move(start), duration, hallId});
    } else {
        Screening& item = requireId(updated.screenings, id);
        if (item.title == title && item.start == start && item.duration == duration && item.hallId == hallId) {
            return id;
        }
        if (hasBookings(data_, id)) {
            throw ScreeningLocked("Сначала отмените действующие билеты на этот сеанс");
        }
        item = {id, std::move(title), std::move(start), duration, hallId};
    }
    commit(std::move(updated));
    return id;
}

void Cinema::removeScreening(int id) {
    if (hasBookings(data_, id)) throw ScreeningLocked("На сеанс оформлены действующие билеты");
    BookingData updated = data_;
    removeById(updated.screenings, id);
    commit(std::move(updated));
}

std::optional<int> Cinema::bookingAt(int screeningId, Seat seat) const {
    const Hall& current = hall(screening(screeningId).hallId);
    if (!fits(current, seat)) throw std::invalid_argument("Место вне границ зала");
    for (const Booking& booking : data_.bookings) {
        if (booking.screeningId == screeningId &&
            std::any_of(booking.tickets.begin(), booking.tickets.end(),
                        [seat](const Ticket& ticket) { return ticket.seat == seat; })) {
            return booking.id;
        }
    }
    return std::nullopt;
}

int Cinema::bookedCount(int screeningId) const {
    screening(screeningId);
    int count = 0;
    for (const Booking& booking : data_.bookings) {
        if (booking.screeningId == screeningId) count += static_cast<int>(booking.tickets.size());
    }
    return count;
}

int Cinema::book(int screeningId, std::vector<PassengerSeat> seats) {
    const Hall& current = hall(screening(screeningId).hallId);
    if (seats.empty()) throw std::invalid_argument("Выберите хотя бы одно место");
    std::set<Seat> unique;
    for (PassengerSeat& item : seats) {
        if (!item.rate) throw std::invalid_argument("Не указан тариф билета");
        if (!enabled(current, item.seat)) throw std::invalid_argument("Выбранное место недоступно");
        if (!unique.insert(item.seat).second) throw std::invalid_argument("Место выбрано дважды");
        if (bookingAt(screeningId, item.seat)) throw SeatOccupied("Место уже занято на этом сеансе");
        item.owner = checkedText(std::move(item.owner), "Введите ФИО владельца каждого билета");
    }
    std::sort(seats.begin(), seats.end(), [](const PassengerSeat& a, const PassengerSeat& b) { return a.seat < b.seat; });
    BookingData updated = data_;
    const int id = issue(updated.nextId);
    Booking booking{id, screeningId, {}};
    for (PassengerSeat& item : seats) {
        const Fare fare = item.rate->code();
        if (!isSaleFare(fare)) throw std::invalid_argument("Неизвестный тариф билета");
        const int price = calculatePrice(item.rate);
        booking.tickets.push_back({issue(updated.nextTicketId), item.seat, std::move(item.owner),
                                   fare, price});
    }
    updated.bookings.push_back(std::move(booking));
    commit(std::move(updated));
    return id;
}

void Cinema::updateTicketOwner(int bookingId, int ticketId, std::string owner) {
    owner = checkedText(std::move(owner), "Введите ФИО владельца билета");
    BookingData updated = data_;
    Ticket& ticket = requireId(requireId(updated.bookings, bookingId).tickets, ticketId);
    ticket.owner = std::move(owner);
    commit(std::move(updated));
}

void Cinema::cancelTicket(int bookingId, int ticketId) {
    BookingData updated = data_;
    Booking& booking = requireId(updated.bookings, bookingId);
    const std::vector<Ticket>::iterator ticket =
        requireIdIterator(booking.tickets.begin(), booking.tickets.end(), ticketId);
    archiveTicket(updated, booking, *ticket);
    booking.tickets.erase(ticket);
    if (booking.tickets.empty()) removeById(updated.bookings, bookingId);
    commit(std::move(updated));
}

void Cinema::cancel(int id) {
    BookingData updated = data_;
    const Booking& booking = requireId(updated.bookings, id);
    for (const Ticket& ticket : booking.tickets) archiveTicket(updated, booking, ticket);
    removeById(updated.bookings, id);
    commit(std::move(updated));
}

void Cinema::commit(BookingData updated) {
    validate(updated);
    // Publish the candidate only after storage accepts it, including its new identifiers.
    store_.save(updated);
    data_ = std::move(updated);
}

} // namespace cinema
