#include "booking_file.hpp"

#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <utility>

namespace cinema {
namespace {

constexpr int maxSeats = maxRows * maxSeatsPerRow;

void requireRead(bool valid) {
    if (!valid) throw std::runtime_error("Файл кинотеатра содержит повреждённую запись");
}

int readCount(std::istream& input, int limit) {
    int count = 0;
    requireRead(static_cast<bool>(input >> count) && count >= 0 && count <= limit);
    return count;
}

Seat readSeat(std::istream& input) {
    Seat seat{};
    requireRead(static_cast<bool>(input >> seat.row >> seat.number));
    return seat;
}

BookingData readLegacy(std::istream& input) {
    // CINEMA1 recorded only booking numbers and seats against the original demo schedule.
    BookingData data = demoData();
    requireRead(static_cast<bool>(input >> data.nextId));
    const int bookings = readCount(input, static_cast<int>(data.screenings.size()) * maxSeats);
    for (int i = 0; i < bookings; ++i) {
        Booking booking{};
        requireRead(static_cast<bool>(input >> booking.id >> booking.screeningId));
        const int seats = readCount(input, maxSeats);
        for (int j = 0; j < seats; ++j) {
            booking.tickets.push_back({data.nextTicketId++, readSeat(input), {}});
        }
        data.bookings.push_back(std::move(booking));
    }
    return data;
}

Ticket readTicket(std::istream& input, bool withFare) {
    Ticket ticket{};
    requireRead(static_cast<bool>(input >> ticket.id));
    ticket.seat = readSeat(input);
    requireRead(static_cast<bool>(input >> std::quoted(ticket.owner)));
    if (withFare) {
        const int code = readCount(input, static_cast<int>(Fare::Vip));
        ticket.fare = static_cast<Fare>(code);
        requireRead(static_cast<bool>(input >> ticket.price));
    }
    return ticket;
}

void writeTicket(std::ostream& output, const Ticket& ticket) {
    output << ticket.id << ' ' << ticket.seat.row << ' ' << ticket.seat.number
           << ' ' << std::quoted(ticket.owner) << ' ' << static_cast<int>(ticket.fare)
           << ' ' << ticket.price << '\n';
}

BookingData readCatalog(std::istream& input, bool withHistory) {
    BookingData data;
    requireRead(static_cast<bool>(input >> data.nextId >> data.nextHallId >>
                                  data.nextScreeningId >> data.nextTicketId));
    const int halls = readCount(input, maxHalls);
    const int screenings = readCount(input, maxScreenings);
    const int bookings = readCount(input, screenings * maxSeats);
    const int cancelled = withHistory ? readCount(input, data.nextTicketId) : 0;
    for (int i = 0; i < halls; ++i) {
        Hall hall{};
        requireRead(static_cast<bool>(input >> hall.id >> std::quoted(hall.name) >> hall.rows >> hall.seatsPerRow));
        const int disabled = readCount(input, maxSeats);
        for (int j = 0; j < disabled; ++j) hall.disabled.push_back(readSeat(input));
        data.halls.push_back(std::move(hall));
    }
    for (int i = 0; i < screenings; ++i) {
        Screening screening{};
        requireRead(static_cast<bool>(input >> screening.id >> screening.hallId >> screening.duration >>
                                      std::quoted(screening.start) >> std::quoted(screening.title)));
        data.screenings.push_back(std::move(screening));
    }
    for (int i = 0; i < bookings; ++i) {
        Booking booking{};
        requireRead(static_cast<bool>(input >> booking.id >> booking.screeningId));
        const int tickets = readCount(input, maxSeats);
        for (int j = 0; j < tickets; ++j) {
            booking.tickets.push_back(readTicket(input, withHistory));
        }
        data.bookings.push_back(std::move(booking));
    }
    for (int i = 0; i < cancelled; ++i) {
        CancelledTicket record{};
        requireRead(static_cast<bool>(input >> record.bookingId >> record.screeningId
            >> std::quoted(record.title) >> std::quoted(record.start) >> std::quoted(record.hallName)));
        record.ticket = readTicket(input, true);
        data.history.push_back(std::move(record));
    }
    return data;
}

} // namespace

BookingFile::BookingFile(std::filesystem::path path) : path_(std::move(path)) {}

BookingData BookingFile::load() const {
    if (!std::filesystem::exists(path_)) return demoData();
    std::ifstream input(path_, std::ios::binary);
    std::string version;
    requireRead(static_cast<bool>(input >> version));
    requireRead(version == "CINEMA1" || version == "CINEMA2" || version == "CINEMA3");
    BookingData data = version == "CINEMA1" ? readLegacy(input) : readCatalog(input, version == "CINEMA3");
    input >> std::ws;
    requireRead(!input.bad() && input.eof());
    return data;
}

void BookingFile::save(const BookingData& data) const {
    if (path_.has_parent_path()) std::filesystem::create_directories(path_.parent_path());
    std::filesystem::path pending = path_;
    pending += ".tmp";
    std::ofstream output(pending, std::ios::binary | std::ios::trunc);
    output << "CINEMA3 " << data.nextId << ' ' << data.nextHallId << ' '
           << data.nextScreeningId << ' ' << data.nextTicketId << '\n';
    output << data.halls.size() << ' ' << data.screenings.size() << ' ' << data.bookings.size()
           << ' ' << data.history.size() << '\n';
    for (const Hall& hall : data.halls) {
        output << hall.id << ' ' << std::quoted(hall.name) << ' ' << hall.rows << ' ' << hall.seatsPerRow
               << ' ' << hall.disabled.size();
        for (const Seat seat : hall.disabled) output << ' ' << seat.row << ' ' << seat.number;
        output << '\n';
    }
    for (const Screening& screening : data.screenings) {
        output << screening.id << ' ' << screening.hallId << ' ' << screening.duration
               << ' ' << std::quoted(screening.start) << ' ' << std::quoted(screening.title) << '\n';
    }
    for (const Booking& booking : data.bookings) {
        output << booking.id << ' ' << booking.screeningId << ' ' << booking.tickets.size() << '\n';
        for (const Ticket& ticket : booking.tickets) writeTicket(output, ticket);
    }
    for (const CancelledTicket& record : data.history) {
        output << record.bookingId << ' ' << record.screeningId << ' ' << std::quoted(record.title)
               << ' ' << std::quoted(record.start) << ' ' << std::quoted(record.hallName) << ' ';
        writeTicket(output, record.ticket);
    }
    // Closing flushes buffered writes before the temporary file replaces the last snapshot.
    output.close();
    if (!output) throw std::runtime_error("Не удалось записать файл бронирований");
    std::filesystem::rename(pending, path_);
}

} // namespace cinema
