/** @file fare.hpp
 *  @brief Pricing rules for newly issued cinema tickets.
 */
#pragma once

namespace cinema {

/// Stable storage codes. Legacy identifies a ticket issued without a recorded fare.
enum class Fare { Legacy = 0, Regular = 1, Vip = 2 };

/// Common pricing operation for both types of admission.
class TicketRate {
public:
    /// Destroy a rate through its base interface.
    virtual ~TicketRate();
    /// Return the charge in whole rubles.
    virtual int price() const = 0;
};

/// Standard admission at the base price.
class RegularRate final : public TicketRate {
public:
    /// Return the regular price.
    int price() const override;
};

/// VIP admission with a 50 percent surcharge.
class VipRate final : public TicketRate {
public:
    /// Return the base price plus the surcharge.
    int price() const override;
};

/// Return a long-lived rate for new tickets. Legacy and unknown codes are rejected.
const TicketRate& rateFor(Fare fare);

} // namespace cinema
