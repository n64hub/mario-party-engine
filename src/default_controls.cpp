// The games' default bindings, the same in every game, where they differ from RecompFrontend's:
// - The pad's B (the right face button, a PlayStation pad's Circle) is the game's B, and its X (the left one) is C Right.
//   RecompFrontend has them the other way round, as B sits on the N64's pad, left of A; a player whose pad has a button
//   marked B looks for the game's B there. The menus' Back goes with it.
// - Fast-Forward (fast_forward.cpp) is the pad's right shoulder button and the keyboard's Tab. The shoulder button was
//   a second C Down, which the right stick has, as it has the other three C buttons. The left shoulder button stays the
//   N64's L, which the games read.
//
// A desktop build saves every binding, so a player who has played before keeps theirs until Reset to defaults on the
// Controls tab; only Fast-Forward, which their file doesn't have, takes its defaults.

#include "recompinput/recompinput.h"
#include "recompinput/input_mapping.h"
#include "default_controls.h"

void mp_default_controls::set() {
    using recompinput::GameInput;
    using recompinput::InputField;
    const auto button = [](SDL_GameControllerButton which) { return InputField::controller_digital(which); };
    const auto stick = [](SDL_GameControllerAxis axis) { return InputField::controller_analog(axis, true); };

    recompinput::set_default_mapping_for_controller(GameInput::B, { button(SDL_CONTROLLER_BUTTON_B) });
    recompinput::set_default_mapping_for_controller(GameInput::C_RIGHT,
        { stick(SDL_CONTROLLER_AXIS_RIGHTX), button(SDL_CONTROLLER_BUTTON_X) });
    recompinput::set_default_mapping_for_controller(GameInput::BACK_MENU, { button(SDL_CONTROLLER_BUTTON_B) });
#ifdef RECOMPINPUT_FAST_FORWARD
    recompinput::set_default_mapping_for_controller(GameInput::C_DOWN, { stick(SDL_CONTROLLER_AXIS_RIGHTY) });
    recompinput::set_default_mapping_for_controller(GameInput::FAST_FORWARD, { button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) });
    recompinput::set_default_mapping_for_keyboard(GameInput::FAST_FORWARD, { InputField::keyboard(SDL_SCANCODE_TAB) });
    recompinput::set_game_input_description(GameInput::FAST_FORWARD,
        "Plays the game faster, its sound too. How fast, and whether to hold it or press it once, are on the General tab. "
        "It does nothing in online play.");
#endif
#ifdef RECOMPINPUT_REWIND
    recompinput::set_default_mapping_for_controller(GameInput::REWIND, { button(SDL_CONTROLLER_BUTTON_LEFTSTICK) });
    recompinput::set_default_mapping_for_keyboard(GameInput::REWIND, { InputField::keyboard(SDL_SCANCODE_BACKSPACE) });
    recompinput::set_default_mapping_for_keyboard(GameInput::SAVE_STATE, { InputField::keyboard(SDL_SCANCODE_F5) });
    recompinput::set_default_mapping_for_keyboard(GameInput::LOAD_STATE, { InputField::keyboard(SDL_SCANCODE_F7) });
    recompinput::set_game_input_description(GameInput::REWIND,
        "Takes the game back for as long as it is held, faster after a while. "
        "It needs Rewind and Save States on the General tab.");
    recompinput::set_game_input_description(GameInput::SAVE_STATE,
        "Keeps this moment of the game, in place of the one kept before, until the game closes. "
        "It needs Rewind and Save States on the General tab.");
    recompinput::set_game_input_description(GameInput::LOAD_STATE,
        "Goes back to the moment kept with Save State. "
        "It needs Rewind and Save States on the General tab.");
#endif
}
