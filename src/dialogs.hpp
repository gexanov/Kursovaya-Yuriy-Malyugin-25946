/**
 * @file dialogs.hpp
 * @brief Modal Qt Widgets interfaces for cinema staff.
 */
#pragma once

#include "cinema.hpp"

#include <optional>
#include <vector>

class QWidget;

/// User interface for managing the cinema and issuing named tickets.
namespace ui {

/**
 * @brief Open the hall catalogue to create, edit or remove halls and open or close seats.
 * @param parent Parent window of the modal dialogue.
 * @param model Cinema that validates and stores each accepted change.
 */
void manageHalls(QWidget* parent, cinema::Cinema& model);

/**
 * @brief Open the film schedule to create, edit or remove screenings.
 * @param parent Parent window of the modal dialogue.
 * @param model Cinema containing the halls and screenings.
 */
void manageScreenings(QWidget* parent, cinema::Cinema& model);

/**
 * @brief Inspect ticket details, edit owners, or cancel tickets and bookings.
 * @param parent Parent window of the modal dialogue.
 * @param model Cinema containing the active bookings.
 * @param bookingId Booking to display, or zero to display all active bookings.
 */
void manageTickets(QWidget* parent, cinema::Cinema& model, int bookingId = 0);

/**
 * @brief Collect a ticket owner's name for each selected seat.
 * @param parent Parent window of the modal dialogue.
 * @param seats Selected positions in their desired display order.
 * @return Named seats in input order, or std::nullopt on cancellation or empty input.
 */
std::optional<std::vector<cinema::PassengerSeat>> passengerNames(
    QWidget* parent, const std::vector<cinema::Seat>& seats);

} // namespace ui
