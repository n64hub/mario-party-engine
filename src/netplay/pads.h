// Pads that no person presses, for the harness's emulated players (tools/netplay/emu.py, np_test.py --pads): a copy
// with MPNET_PADS set plays controller 1 from a script, a recording or seeded random input instead of its own
// controller. The same source gives the same pads on every machine, so a run can be played again.
//
//   random:SEED[:HOLD]   seeded random buttons and stick, each held HOLD frames (default 6); never Start
//   script:FILE          lines "<frame> <buttons> [<stick x> <stick y>]", each held until the next line's frame;
//                        buttons are "-" (none), names joined by "+" (A B Z START DU DD DL DR L R CU CD CL CR) or a
//                        hex number (0x8000 = A); "#" starts a comment
//   record:FILE[@PORT]   game port PORT's pads (default: this seat's number) from an MPNET_RECORD recording, by frame
//
// A pad is the core's reading: button << 16 | (uint8_t)stick_x << 8 | (uint8_t)stick_y.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace netplay {

class PadSource {
public:
    // false with error set when spec can't be used. seat picks a recording's default port.
    bool open(const std::string& spec, int seat, std::string& error);
    bool active() const { return kind_ != Kind::Off; }
    // The pad for game frame `frame`: the frame a report is for (Session::frame_number() + Session::delay()), so a
    // recording played with the delay it was made with gives back its own agreed pads.
    uint32_t pad(uint32_t frame) const;

private:
    enum class Kind { Off, Random, Script, Record };
    Kind kind_ = Kind::Off;
    uint64_t seed_ = 0;
    uint32_t hold_ = 6;
    std::map<uint32_t, uint32_t> script_;  // frame -> pad, held until the next
    std::vector<uint32_t> record_;         // by frame
};

// "A+B" or "0x8000" or "-" to buttons; false when a name is unknown.
bool parse_buttons(const std::string& text, uint32_t& buttons);

}  // namespace netplay
