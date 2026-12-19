#include "fare.hpp"

namespace cinema {

bool isSaleFare(Fare code) {
    return code == Fare::Regular || code == Fare::Vip;
}

TicketRate::~TicketRate() = default;

int calculatePrice(const std::unique_ptr<TicketRate>& rate) {
    return rate->price();
}

Fare RegularRate::code() const {
    return Fare::Regular;
}

int RegularRate::price() const {
    return amount;
}

Fare VipRate::code() const {
    return Fare::Vip;
}

int VipRate::price() const {
    return amount;
}

} // namespace cinema
