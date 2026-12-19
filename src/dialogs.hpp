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
 * @brief Search active or cancelled tickets by number or owner. Only active tickets can be edited.
 * @param parent Parent window of the modal dialogue.
 * @param model Cinema containing the active bookings.
 * @param bookingId Booking to display, or zero to display all active bookings.
 */
void manageTickets(QWidget* parent, cinema::Cinema& model, int bookingId = 0);

/**
 * @brief Collect the name and fare for each selected seat and display the total.
 * @param parent Parent window of the modal dialogue.
 * @param seats Selected positions in their desired display order.
 * @return Each request owns only the selected rate. Cancellation or empty input returns std::nullopt.
 */
std::optional<std::vector<cinema::PassengerSeat>> passengerNames(
    QWidget* parent, const std::vector<cinema::Seat>& seats);

} // namespace ui
