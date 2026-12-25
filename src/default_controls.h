// The games' default bindings, where they differ from RecompFrontend's (default_controls.cpp says how).

#pragma once

namespace mp_default_controls {
    // Sets them. A game calls it before its settings are made (its init_config), as the profiles load with them there.
    void set();
}
