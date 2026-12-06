#include "../main/hal/hal_grove_power.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct FakePower {
    std::vector<std::string> events;
    bool isolate_ok = true;
    bool reconnect_ok = true;
    bool power_off_ok = true;
    bool power_on_ok = true;

    bool cycle()
    {
        return rfid_board::cycle_grove_i2c_power(
            [this](bool connected) {
                events.push_back(connected ? "mux-on" : "mux-off");
                return connected ? reconnect_ok : isolate_ok;
            },
            [this](bool powered) {
                events.push_back(powered ? "power-on" : "power-off");
                return powered ? power_on_ok : power_off_ok;
            },
            [this](int ms) {
                events.push_back("wait-" + std::to_string(ms));
            },
            17, 43);
    }
};

void successful_cycle()
{
    FakePower power;
    assert(power.cycle());
    const std::vector<std::string> expected{
        "mux-off", "power-off", "wait-17", "power-on", "wait-43", "mux-on"};
    assert(power.events == expected);
}

void failed_isolation_keeps_power_on()
{
    FakePower power;
    power.isolate_ok = false;
    assert(!power.cycle());
    assert(power.events == std::vector<std::string>{"mux-off"});
}

void failed_power_off_attempts_recovery()
{
    for (bool reconnect_ok : {false, true}) {
        FakePower power;
        power.power_off_ok = false;
        power.reconnect_ok = reconnect_ok;
        // Even a successful recovery cannot make the failed cycle succeed.
        assert(!power.cycle());
        const std::vector<std::string> expected{
            "mux-off", "power-off", "power-on", "wait-43", "mux-on"};
        assert(power.events == expected);
    }
}

void failed_recovery_keeps_bus_isolated()
{
    FakePower power;
    power.power_off_ok = false;
    power.power_on_ok = false;
    assert(!power.cycle());
    const std::vector<std::string> expected{
        "mux-off", "power-off", "power-on", "wait-43"};
    assert(power.events == expected);
}

void failed_power_on_keeps_bus_isolated()
{
    FakePower power;
    power.power_on_ok = false;
    assert(!power.cycle());
    const std::vector<std::string> expected{
        "mux-off", "power-off", "wait-17", "power-on"};
    assert(power.events == expected);
}

void failed_reconnection_reports_failure()
{
    FakePower power;
    power.reconnect_ok = false;
    assert(!power.cycle());
    const std::vector<std::string> expected{
        "mux-off", "power-off", "wait-17", "power-on", "wait-43", "mux-on"};
    assert(power.events == expected);
}

} // namespace

int main()
{
    successful_cycle();
    failed_isolation_keeps_power_on();
    failed_power_off_attempts_recovery();
    failed_recovery_keeps_bus_isolated();
    failed_power_on_keeps_bus_isolated();
    failed_reconnection_reports_failure();
    std::cout << "PASS: Grove I2C power ordering, isolation failure, power-off "
                 "recovery, power-on failure and mux reconnection failure\n";
}
