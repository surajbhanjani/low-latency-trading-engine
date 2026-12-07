#include <iostream>

#include "hft/events.hpp"
#include "hft/order.hpp"

int main() {
    std::cout << "hft-engine simulator (educational, simulated data only)\n";

    const hft::Order sample{.id = 1,
                            .instrument = 1,
                            .side = hft::Side::Buy,
                            .price = 10'125,
                            .quantity = 100,
                            .sequence = 1};
    const hft::OrderError err = hft::check_order(sample);
    std::cout << "sample order " << sample.id << " (" << hft::to_string(sample.side) << " "
              << sample.quantity << " @ " << sample.price << " ticks): " << hft::to_string(err)
              << '\n';
    return err == hft::OrderError::None ? 0 : 1;
}
