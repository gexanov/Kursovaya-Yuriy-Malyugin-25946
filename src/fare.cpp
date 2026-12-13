#include "fare.hpp"

#include <stdexcept>

namespace cinema {
namespace {
constexpr int basePrice = 300;
}

TicketRate::~TicketRate() = default;

int RegularRate::price() const {
    return basePrice;
}

int VipRate::price() const {
    return basePrice + basePrice / 2;
}

const TicketRate& rateFor(Fare fare) {
    static const RegularRate regular;
    static const VipRate vip;
    switch (fare) {
    case Fare::Regular: return regular;
    case Fare::Vip: return vip;
    default: throw std::invalid_argument("Неизвестный тариф билета");
    }
}

} // namespace cinema
