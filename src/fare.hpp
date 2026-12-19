/** @file fare.hpp
 *  @brief Pricing rules for newly issued cinema tickets.
 */
#pragma once

#include <memory>

namespace cinema {

/// Stable storage codes. Legacy identifies a ticket issued without a recorded fare.
enum class Fare { Legacy = 0, Regular = 1, Vip = 2 };

/// Whether the file format can record this code on a newly issued ticket.
bool isSaleFare(Fare code);

/// Common pricing operation for both types of admission.
class TicketRate {
public:
    /// Destroy a rate through its base interface.
    virtual ~TicketRate();
    /// Return the category recorded on the issued ticket.
    virtual Fare code() const = 0;
    /// Return the charge in whole rubles.
    virtual int price() const = 0;
};

/// Return the price through the base interface. The request keeps ownership.
/// @pre The caller has verified that rate is not empty.
int calculatePrice(const std::unique_ptr<TicketRate>& rate);

/// Standard admission at the base price.
class RegularRate final : public TicketRate {
public:
    static constexpr int amount = 300; ///< Regular price displayed before purchase.
    /// Identify the regular category in the saved ticket.
    Fare code() const override;
    /// Return the regular price.
    int price() const override;
};

/// VIP admission with a 50 percent surcharge.
class VipRate final : public TicketRate {
public:
    static constexpr int amount = RegularRate::amount + RegularRate::amount / 2; ///< VIP price in rubles.
    /// Identify the VIP category in the saved ticket.
    Fare code() const override;
    /// Return the base price plus the surcharge.
    int price() const override;
};

} // namespace cinema
