#pragma once

namespace rfid_board {

// Isolate Grove I2C before cycling its supply: an unpowered U216 must not
// hold the shared keyboard/battery bus low. Reconnect only after power-on
// succeeds and the rail has had time to settle. Callbacks keep this sequence
// testable without physical GPIO access and usable by nfc_transport.
template <typename SetMux, typename SetPower, typename Wait>
bool cycle_grove_i2c_power(SetMux set_mux, SetPower set_power, Wait wait,
                           int off_ms, int on_ms)
{
    if (!set_mux(false)) return false;
    if (!set_power(false)) {
        // A failed write leaves the rail state uncertain. Attempt to restore
        // power, but report the failed cycle even if recovery succeeds.
        const bool restored = set_power(true);
        wait(on_ms);
        if (restored) set_mux(true);
        return false;
    }
    wait(off_ms);
    if (!set_power(true)) return false;
    wait(on_ms);
    return set_mux(true);
}

} // namespace rfid_board
