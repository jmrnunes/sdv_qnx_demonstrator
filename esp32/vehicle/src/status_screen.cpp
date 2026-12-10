#include "status_screen.hpp"

#include <U8g2lib.h>

#include "pins.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kTilesAcross = 16;
constexpr uint8_t kPieceTiles = kTilesAcross / StatusScreen::kPiecesPerStrip;
constexpr uint8_t kLineHeight = 12;
constexpr uint32_t kBusHz = 400000;

U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R2, U8X8_PIN_NONE);   // turned half a turn: the display is mounted upside down on the truck

}  // namespace

bool StatusScreen::begin(TwoWire& bus)
{
    bus.beginTransmission(kDisplayAddress);
    present_ = bus.endTransmission() == 0;
    if (present_) {
        display.setBusClock(kBusHz);
        display.begin();   // on the default bus, which is bus 0 and already running
        display.setFont(u8g2_font_6x10_tf);
    }
    return present_;
}

void StatusScreen::step()
{
    if (!present_) {
        return;
    }
    if (step_ == 0) {   // a new picture, drawn whole in memory before any of it is sent
        display.clearBuffer();
        for (size_t line = 0; line < kLines; ++line) {
            display.drawStr(0, static_cast<u8g2_uint_t>((line + 1) * kLineHeight), wanted_[line].data());
        }
    } else {
        const uint8_t piece = static_cast<uint8_t>(step_ - 1);
        const uint8_t strip = static_cast<uint8_t>(piece / kPiecesPerStrip);
        const uint8_t across = static_cast<uint8_t>((piece % kPiecesPerStrip) * kPieceTiles);
        display.updateDisplayArea(across, strip, kPieceTiles, 1);
    }
    step_ = static_cast<uint8_t>((step_ + 1) % (kPieces + 1));
}

}  // namespace sdv::vehicle
