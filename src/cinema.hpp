/** @file cinema.hpp
 *  @brief Cinema schedule, seat inventory and booking transactions.
 */
#pragma once

#include "fare.hpp"

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

/// Cinema domain types and the storage interface used by the booking model.
namespace cinema {

constexpr int maxRows = 6;         ///< Largest number of rows in a hall.
constexpr int maxSeatsPerRow = 8;  ///< Largest number of seats in one row.
constexpr int maxHalls = 100;      ///< Maximum number of halls in a snapshot.
constexpr int maxScreenings = 2000; ///< Maximum number of screenings in a snapshot.

/// A ticket already occupies the requested seat for this screening.
class SeatOccupied final : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// Two screenings in the same hall overlap.
class ScheduleConflict final : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// An edit or deletion would invalidate an active ticket.
class ScreeningLocked final : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// One-based position in a hall. The same position can be used in different screenings.
struct Seat {
    int row;    ///< Row number, starting at one.
    int number; ///< Position within the row, starting at one.
};

/// Return true when both coordinates match.
bool operator==(Seat first, Seat second);
/// Order seats by row, then by position within the row.
bool operator<(Seat first, Seat second);

/// Rectangular seating plan shared by every screening in the hall.
struct Hall {
    int id;                     ///< Persistent hall identifier.
    std::string name;           ///< Unique display name.
    int rows;                   ///< Number of rows.
    int seatsPerRow;            ///< Number of positions in each row.
    std::vector<Seat> disabled; ///< In-bounds seats closed for all screenings.
};

/// Scheduled showing of a film in one hall.
struct Screening {
    int id;            ///< Persistent screening identifier.
    std::string title; ///< Film title.
    std::string start; ///< Local date and time in YYYY-MM-DD HH:MM format.
    int duration;      ///< Running time in minutes.
    int hallId;        ///< Hall containing the seating plan.
};

/// Input for issuing one named ticket.
struct PassengerSeat {
    Seat seat;         ///< Requested position in the screening's hall.
    std::string owner; ///< Name to print on the ticket.
    std::unique_ptr<TicketRate> rate = std::make_unique<RegularRate>(); ///< Owned rate, regular by default.
};

/// Active admission for one person and seat in the parent booking's screening.
struct Ticket {
    int id;            ///< Ticket number, unique across bookings.
    Seat seat;         ///< Occupied position.
    std::string owner; ///< Holder's name. May be empty on a migrated legacy ticket.
    Fare fare = Fare::Legacy; ///< Original admission category.
    int price = 0;     ///< Price at issue in rubles, or zero for an unpriced legacy ticket.
};

/// Group of tickets issued together for one screening.
struct Booking {
    int id;                      ///< Booking number, shared by its tickets.
    int screeningId;             ///< Screening attended by all ticket holders.
    std::vector<Ticket> tickets; ///< Remaining tickets, with at least one in an active booking.
};

/// Copy of a cancelled ticket independent of later schedule and hall changes.
struct CancelledTicket {
    int bookingId;         ///< Original group identifier.
    int screeningId;       ///< Original screening identifier.
    std::string title;     ///< Film title at cancellation.
    std::string start;     ///< Scheduled start at cancellation.
    std::string hallName;  ///< Name of the hall at cancellation.
    Ticket ticket;         ///< Ticket with its final owner, seat and price.
};

/// Complete storage snapshot. Counters survive cancellation and deletion.
struct BookingData {
    int nextId = 1;                   ///< Next booking number.
    int nextHallId = 1;               ///< Next hall identifier.
    int nextScreeningId = 1;          ///< Next screening identifier.
    int nextTicketId = 1;             ///< Next ticket number.
    std::vector<Hall> halls;          ///< Hall catalog.
    std::vector<Screening> screenings; ///< Film schedule.
    std::vector<Booking> bookings;    ///< Active bookings.
    std::vector<CancelledTicket> history; ///< Cancellations in recording order.
};

/// Return the initial two halls and four screenings with all seats free.
BookingData demoData();

/**
 * @brief Storage interface shared by the file and demonstration modes.
 * Cinema calls load() and save() through a reference to this abstract class.
 * The concrete store determines where the snapshot lives.
 */
class BookingStore {
public:
    /// Release resources owned by the concrete store.
    virtual ~BookingStore();
    /// Read the starting snapshot. Cinema validates the result before exposing it.
    virtual BookingData load() const = 0;
    /// Persist the entire snapshot or throw to signal failure.
    virtual void save(const BookingData& data) const = 0;
};

/// Keeps a private snapshot for one demonstration or test, without opening a file.
class MemoryStore : public BookingStore {
public:
    /// Return the latest snapshot, initially the sample schedule with no bookings.
    BookingData load() const override;
    /// Replace the snapshot only after the new data has been copied successfully.
    void save(const BookingData& data) const override;

private:
    mutable BookingData snapshot_ = demoData();
};

/**
 * @brief Manages halls, screenings and ticket ownership for a single operator.
 *
 * Each change is validated and persisted before it becomes visible. A failed
 * change leaves the in-memory snapshot and its identifier counters intact.
 * An unknown record identifier raises std::invalid_argument. A store exception
 * propagates to the caller. References to records must be reacquired after a
 * successful mutation.
 */
class Cinema {
public:
    /// Load and validate the snapshot from a store that must outlive this instance.
    explicit Cinema(const BookingStore& store);

    /// Return the current hall catalog.
    const std::vector<Hall>& halls() const noexcept;
    /// Return the current schedule in storage order.
    const std::vector<Screening>& screenings() const noexcept;
    /// Return all active bookings.
    const std::vector<Booking>& bookings() const noexcept;
    /// Read cancelled tickets in recording order, including deleted screenings.
    const std::vector<CancelledTicket>& history() const noexcept;
    /// Look up a hall by its persistent identifier.
    const Hall& hall(int id) const;
    /// Look up a screening by its persistent identifier.
    const Screening& screening(int id) const;
    /// Look up an active booking by its booking number.
    const Booking& booking(int id) const;

    /**
     * @brief Create or resize a hall while preserving all ticketed seats.
     * @param id Zero to create a hall, or the identifier of an existing hall.
     * @param name Unique, nonblank hall name.
     * @param rows Row count from one through maxRows.
     * @param seatsPerRow Row width from one through maxSeatsPerRow.
     * @return The new or existing hall identifier.
     */
    int saveHall(int id, std::string name, int rows, int seatsPerRow);
    /// Remove a hall. All screenings must have been removed or moved first.
    void removeHall(int id);
    /// Return true if the seat is inside the hall and open, regardless of occupancy.
    bool seatEnabled(int hallId, Seat seat) const;
    /// Open or close a position across the hall's screenings. Ticketed positions must stay open.
    void setSeatEnabled(int hallId, Seat seat, bool enabled);

    /**
     * @brief Create or edit a screening.
     * @param id Zero to create a screening, or its existing identifier to edit it.
     * @param title Nonblank film title.
     * @param start Local time in YYYY-MM-DD HH:MM format, from years 2000 through 2099.
     * @param duration Running time from 1 through 480 minutes.
     * @param hallId Destination hall identifier.
     * @return The new or existing screening identifier.
     * @throws ScheduleConflict Screenings overlap in the same hall.
     * @throws ScreeningLocked A screening with active tickets would change.
     * @note A screening may start at the exact end time of the previous screening.
     */
    int saveScreening(int id, std::string title, std::string start, int duration, int hallId);
    /// Remove a screening after all its tickets have been cancelled.
    void removeScreening(int id);

    /// Return the booking occupying an in-bounds seat, or std::nullopt if it has no ticket.
    std::optional<int> bookingAt(int screeningId, Seat seat) const;
    /// Count active tickets in a screening, including every ticket in a group booking.
    int bookedCount(int screeningId) const;
    /**
     * @brief Issue all requested tickets together, assigning a separate number to each.
     * @param screeningId Screening for every requested seat.
     * @param seats Requests moved into the model, each with a seat, a name and a rate.
     * @details Each rate supplies its code and price by virtual dispatch. The ticket
     * stores both values and does not retain a pointer to the strategy.
     * @return The new booking number.
     * @throws std::invalid_argument Invalid seat, name, missing rate or unsupported fare code.
     * @throws SeatOccupied A requested seat already has a ticket for this screening.
     */
    int book(int screeningId, std::vector<PassengerSeat> seats);
    /// Replace the name on an active ticket identified within its booking.
    void updateTicketOwner(int bookingId, int ticketId, std::string owner);
    /// Archive the ticket and release its seat. Cancelling the final ticket also closes the booking.
    void cancelTicket(int bookingId, int ticketId);
    /// Archive every remaining ticket and release all seats in this booking.
    void cancel(int bookingId);

private:
    const BookingStore& store_;
    BookingData data_;

    void commit(BookingData updated);
};

} // namespace cinema
