// Rewind. Every few frames the game's whole state is copied: its RDRAM, and what the runtime (librecomp/game_state.hpp)
// and the engine (rewind_keep.h) hold of it, stacks included, which is possible because in this mode the game's
// threads and processes are coroutines on stacks at fixed addresses. Going back puts a copy back and lets the game run
// the frame after it, which draws it.
//
// Only the pages of RDRAM written since the last copy are compared with it, where the system can say which
// (written_pages): all of it is over 16 MB, and comparing that held the game up some 9 ms a copy, a frame shown late.
//
// A copy is kept as what the next one changed: `last` is the newest whole, and each step before it holds the old bytes
// of the pieces of RDRAM that differ, so going back undoes them one by one.

#include "process_rewind.h"
#include "rewind.h"
#include "rewind_keep.h"

#if MP_REWIND

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "librecomp/game_state.hpp"
#include "netplay/menu.h"
#include "netplay/relaunch.h"
#include "recompinput/recompinput.h"
#include "recompinput/profiles.h"
#include "ultramodern/coroutines.hpp"

namespace coroutines = ultramodern::coroutines;

namespace {
    std::atomic_bool going_back = false;

    using Clock = std::chrono::steady_clock;

    constexpr size_t PAGE = 4096;
    constexpr size_t PIECE = 64;  // a bit of a page's mask

    // The state outside RDRAM: the runtime's, and what files keep, the processes and their scene's (rewind_keep.h).
    struct State {
        std::vector<uint8_t> runtime;
        std::vector<std::shared_ptr<const void>> kept;
        size_t kept_size = 0;  // of those that aren't the copy before's too
    };

    // The pieces of RDRAM two copies differ in, as the older had them, and the older's state outside it.
    struct Step {
        struct Page {
            uint32_t page;
            uint64_t pieces;
        };
        std::vector<Page> pages;
        std::vector<uint8_t> old;
        State state;

        size_t size() const {
            return pages.size() * sizeof(Page) + old.size() + state.runtime.size() + state.kept_size;
        }
    };

    struct History {
        std::vector<uint8_t> last;  // the parts of RDRAM one after another, whole pages of each
        State last_state;
        std::deque<Step> steps;
        size_t size = 0;
    } history;

    // The moment Save State kept.
    struct {
        std::vector<uint8_t> rdram;
        State state;
    } slot;

    // RDRAM's parts as they are now. Pages are numbered through them all.
    std::vector<recomp::game_state::Part> parts;

    size_t whole_pages(size_t size) {
        return (size + PAGE - 1) / PAGE;
    }

    size_t size_of(const std::vector<recomp::game_state::Part>& parts) {
        size_t pages = 0;
        for (const recomp::game_state::Part& part : parts) {
            pages += whole_pages(part.size);
        }
        return pages * PAGE;
    }

    // Lists the parts, and whether what is kept of the game has the same: only the last may have grown.
    bool list_parts(uint8_t* rdram) {
        const std::vector<recomp::game_state::Part> before = std::exchange(parts, {});
        recomp::game_state::rdram_parts(rdram, parts);
        if (parts.size() != before.size()) {
            return false;
        }
        for (size_t i = 0; i + 1 < parts.size(); i++) {
            if (parts[i].size != before[i].size) {
                return false;
            }
        }
        return true;
    }

    // The option, set by the menu's thread.
    std::atomic_bool wanted = false;
    bool forced = false;  // MP_REWIND=1: a test, whatever the option says

    uint32_t frames_between = 4;
    size_t most_bytes = size_t(256) << 20;

    // Counts the times a copy was put back: the one thing that tells a second return from copying from the first.
    uint32_t put_backs = 0;
    uint32_t frames_since = 0;

    State state_now(const State* before) {
        State state;
        for (const mp_rewind::Kept* kept : mp_rewind::Kept::all()) {
            const size_t i = state.kept.size();
            state.kept.push_back(kept->copy());
            if (before == nullptr || before->kept[i] != state.kept[i]) {
                state.kept_size += kept->size(state.kept[i].get());
            }
        }
        recomp::game_state::copy_out(state.runtime);
        return state;
    }

    void put_back_state(RDRAM_ARG const State& state) {
        for (size_t i = 0; i < state.kept.size(); i++) {
            mp_rewind::Kept::all()[i]->put_back(state.kept[i].get());
        }
        recomp::game_state::put_back(PASS_RDRAM state.runtime.data());
    }

    // Adds a page to a step if `now` has it otherwise than the last copy, which takes it up.
    void add_change(Step& step, uint32_t page, const uint8_t* now) {
        uint8_t* then = history.last.data() + page * PAGE;
        if (std::memcmp(now, then, PAGE) == 0) {
            return;
        }
        uint64_t pieces = 0;
        for (size_t piece = 0; piece < PAGE / PIECE; piece++) {
            if (std::memcmp(now + piece * PIECE, then + piece * PIECE, PIECE) != 0) {
                pieces |= uint64_t(1) << piece;
                step.old.insert(step.old.end(), then + piece * PIECE, then + (piece + 1) * PIECE);
                std::memcpy(then + piece * PIECE, now + piece * PIECE, PIECE);
            }
        }
        step.pages.push_back({ page, pieces });
    }

    void add_changes(Step& step, uint32_t first, const uint8_t* now, size_t pages) {
        for (uint32_t page = 0; page < pages; page++) {
            add_change(step, first + page, now + page * PAGE);
        }
    }

    // MP_REWIND_CHECK=1: a test. After each copy, all of RDRAM is compared with it. The renderer may write a frame it drew
    // meanwhile (render to RAM), so a page that differs is no fault yet: the next copy must be told of it, and a write
    // it isn't told of ends the program.
    bool checked = false;
    std::vector<uint32_t> late;  // the pages that differed from the last copy, in order
    void check_copy() {
        const uint8_t* then = history.last.data();
        uint32_t page = 0;
        late.clear();
        for (const recomp::game_state::Part& part : parts) {
            for (size_t i = 0; i < whole_pages(part.size); i++, page++, then += PAGE) {
                if (std::memcmp(part.at + i * PAGE, then, PAGE) != 0) {
                    late.push_back(page);
                }
            }
        }
        if (!late.empty()) {
            std::fprintf(stderr, "[rewind] check: %zu pages written since the copy, 0x%X to 0x%X\n",
                late.size(), late.front(), late.back());
        }
    }

    // As the next copy takes up a part, whose first page is `first`: `written` is what it was told, null if nothing.
    void check_told(const recomp::game_state::Part& part, uint32_t first, const std::vector<uint32_t>* written) {
        const uint32_t end = first + static_cast<uint32_t>(whole_pages(part.size));
        for (const uint32_t page : late) {
            if (page < first || page >= end) {
                continue;
            }
            if (written != nullptr ? std::find(written->begin(), written->end(), page - first) == written->end() : part.still) {
                std::fprintf(stderr, "[rewind] check: a copy missed a write, of page 0x%X\n", page);
                std::abort();
            }
        }
    }

    // For the costs a test prints.
    size_t pages_compared = 0;

    // The copy before the last one, as a step: the last has taken up what is new but for its state.
    void add_step(Step&& step) {
        step.state = std::move(history.last_state);
        history.last_state = State();
        history.size += step.size();
        history.steps.push_back(std::move(step));
        while (history.size > most_bytes) {
            history.size -= history.steps.front().size();
            history.steps.pop_front();
        }
    }

    // Makes the game's state now the last copy.
    void take_copy(void* rdram_) {
        if (!list_parts(static_cast<uint8_t*>(rdram_))) {
            history = History();
            slot = {};
            late.clear();
        }
        const bool first = history.last.empty();
        // What it grew by was 0 in the copies before.
        history.last.resize(std::max(size_of(parts), history.last.size()));
        Step step;
        uint32_t page = 0;
        for (const recomp::game_state::Part& part : parts) {
            const size_t pages = whole_pages(part.size);
            // Asked before they are read, the first time too, so that what is written later is told the next time.
            static std::vector<uint32_t> written;
            const bool told = pages != 0 && recomp::game_state::written_pages(part.at, part.size, written);
            check_told(part, page, told ? &written : nullptr);
            if (first) {
                std::memcpy(history.last.data() + page * PAGE, part.at, pages * PAGE);
            } else if (told) {
                for (const uint32_t each : written) {
                    add_change(step, page + each, part.at + each * PAGE);
                }
                pages_compared += written.size();
            } else if (!part.still) {
                add_changes(step, page, part.at, pages);
                pages_compared += pages;
            }
            page += pages;
        }
        if (!first) {
            add_step(std::move(step));
        }
        history.last_state = state_now(history.steps.empty() ? nullptr : &history.steps.back().state);
    }

    // Makes the last copy the one before it.
    void undo_step() {
        const Step& step = history.steps.back();
        const uint8_t* old = step.old.data();
        for (const Step::Page& changed : step.pages) {
            uint8_t* page = history.last.data() + changed.page * PAGE;
            for (size_t piece = 0; piece < PAGE / PIECE; piece++) {
                if (changed.pieces & (uint64_t(1) << piece)) {
                    std::memcpy(page + piece * PIECE, old, PIECE);
                    old += PIECE;
                }
            }
        }
        history.size -= step.size();
        history.last_state = step.state;
        history.steps.pop_back();
    }

    void put_last_back(void* rdram_) {
        uint8_t* rdram = static_cast<uint8_t*>(rdram_);
        // The state first: with more games in one runtime it says whose memory is in place.
        put_back_state(PASS_RDRAM history.last_state);
        list_parts(rdram);
        history.last.resize(std::max(size_of(parts), history.last.size()));
        const uint8_t* then = history.last.data();
        for (const recomp::game_state::Part& part : parts) {
            uint8_t* now = part.at;
            for (size_t page = 0; page < whole_pages(part.size); page++, now += PAGE, then += PAGE) {
                if (std::memcmp(now, then, PAGE) != 0) {
                    std::memcpy(now, then, PAGE);
                }
            }
        }
        // The game's own next word on it may be far off, or was said in what is undone.
        for (int controller = 0; controller < 4; controller++) {
            recompinput::set_rumble(controller, false);
        }
        put_backs++;
        frames_since = 0;
        late.clear();
    }

    // MP_REWIND_TEST=<seconds>:<seed>[:<start>]: a test. Every so often goes back at random, a step a frame or at one jump, and
    // prints what copying and going back cost. Mostly less far than was played since the last time, so the game gets on.
    // Starts at the first Save State, and never goes back past it: what presses the buttons goes on from there, so the
    // game must not come to stand at a menu before it. With nobody to press it, <start> seconds after the program does.
    struct Test {
        double every = 0.0;
        std::mt19937 random;
        Clock::time_point next = Clock::time_point::max();
        size_t start = 0;   // the steps there were at the start
        size_t had = 0;     // the steps since then after the last time
        uint32_t left = 0;  // steps to go back, one a frame

        Clock::time_point after_now() const {
            return Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(every));
        }
    } test;

    struct Costs {
        uint32_t copies = 0;
        double settle_ms = 0, copy_ms = 0, copy_most_ms = 0;
        size_t bytes = 0, state_bytes = 0, pages = 0;
        Clock::time_point since = Clock::now();
    } costs;

    double ms_since(Clock::time_point from) {
        return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
    }

    // Whether an input is held, and pressed since this was last asked.
    struct Button {
        bool held = false;
        bool pressed = false;

        void read(bool now) {
            pressed = pressed || (now && !held);
            held = now;
        }
        bool take() {
            return std::exchange(pressed, false);
        }
    };
    Button rewind_button, save_button, load_button;

    void read_buttons() {
        using recompinput::GameInput;
        const bool off = recompinput::game_input_disabled();
        rewind_button.read(!off && recompinput::profiles::is_input_held(GameInput::REWIND));
        save_button.read(!off && recompinput::profiles::is_input_held(GameInput::SAVE_STATE));
        load_button.read(!off && recompinput::profiles::is_input_held(GameInput::LOAD_STATE));
    }

    // While Rewind is held the game goes back a step and plays a frame, which draws it: some three times as fast as it
    // was played, then six and twelve times, for minutes ago. It starts after a quarter of a second: a stick clicked by
    // chance, in a minigame that spins it, takes nobody back.
    constexpr auto hold_before = std::chrono::milliseconds(250);
    Clock::time_point held_since;
    uint32_t held_steps() {
        if (!rewind_button.held) {
            rewind_button.take();
            return 0;
        }
        if (rewind_button.take()) {
            held_since = Clock::now();
        }
        const Clock::duration held = Clock::now() - held_since;
        if (held < hold_before) {
            return 0;
        }
        return held < std::chrono::seconds(3) ? 1 : held < std::chrono::seconds(6) ? 2 : 4;
    }

    // How many steps to go back this frame.
    uint32_t wanted_steps() {
        if (const uint32_t steps = held_steps(); steps > 0) {
            return steps;
        }
        if (test.every > 0.0) {
            if (test.left == 0 && Clock::now() >= test.next) {
                const size_t there = history.steps.size() - std::min(test.start, history.steps.size());
                const size_t played = there > test.had ? there - test.had : there;
                const size_t far = test.random() % 4 == 0 ? played + played / 3 : played / 2;
                const uint32_t most = uint32_t(std::min(there, far));
                const uint32_t steps = most == 0 ? 0 : 1 + test.random() % most;
                test.had = there - steps;
                const bool jump = test.random() % 2 == 0;
                std::fprintf(stderr, "[rewind] test: back %u of %zu steps%s\n", steps, there, jump ? " at once" : "");
                test.next = test.after_now();
                if (jump) {
                    return steps;
                }
                test.left = steps;
            }
            if (test.left > 0) {
                test.left--;
                return 1;
            }
        }
        return 0;
    }
}

namespace {
    const std::string option = "rewind";

    void ask_for_next_start() {
        coroutines::request((wanted || forced) && coroutines::supported() && !netplay::match_handed());
    }
}

bool mp_rewind::rewinding() {
    return going_back.load(std::memory_order_relaxed);
}

void mp_rewind::add(recomp::config::Config& general) {
    using recomp::config::ConfigValueVariant;
    using recomp::config::OptionChangeContext;

    if (!coroutines::supported()) {
        return;
    }
    recomp::game_state::track_writes();
    general.add_bool_option(
        option,
        "Rewind and Save States",
        "Lets you take the game back: hold Rewind to go back through the last minutes, or keep a moment with Save State "
        "and return to it with Load State. The buttons are on the Controls tab."
        "<br/>"
        "It takes effect the next time the game starts. What is kept is gone when the game closes, and online play has "
        "none of it."
    );
    general.add_option_change_callback(option,
        [](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
            if (context != OptionChangeContext::Temporary) {
                wanted = std::get<bool>(value);
                ask_for_next_start();
            }
        });
}

void mp_rewind::match_over() {
    ask_for_next_start();
}

void mp_rewind::init() {
    const char* on = std::getenv("MP_REWIND");
    if (on == nullptr || *on != '1' || !coroutines::supported()) {
        return;
    }
    forced = true;
    ask_for_next_start();
    if (const char* spec = std::getenv("MP_REWIND_TEST"); spec && *spec) {
        char* end = nullptr;
        test.every = std::strtod(spec, &end);
        test.random.seed(*end == ':' ? std::strtoul(end + 1, &end, 10) : 1);
        if (*end == ':') {
            test.next = Clock::now() + std::chrono::seconds(std::strtoul(end + 1, nullptr, 10));
        }
    }
    if (const char* frames = std::getenv("MP_REWIND_FRAMES"); frames && *frames) {
        frames_between = std::max(1, std::atoi(frames));
    }
    const char* check = std::getenv("MP_REWIND_CHECK");
    checked = check != nullptr && *check == '1';
    std::fprintf(stderr, "[rewind] on\n");
}

void mp_rewind::not_this_game() {
    coroutines::request(false);
}

void mp_rewind::forget() {
    history = History();
    slot = {};
    frames_since = 0;
    going_back = false;
}

void mp_rewind::frame(uint8_t* rdram) {
    if (!recomp::game_state::possible()) {
        return;
    }

    read_buttons();
    uint32_t steps = history.last.empty() ? 0 : wanted_steps();
    const bool steps_asked = steps > 0;
    const bool load = steps == 0 && load_button.take();
    if (load && slot.rdram.empty()) {
        mp_netplay_menu::note("No state is saved yet.");
    } else if (load) {
        // A step of its own, so that a rewind goes back to before the load.
        slot.rdram.resize(history.last.size());  // as the last copy grew
        Step step;
        add_changes(step, 0, slot.rdram.data(), slot.rdram.size() / PAGE);
        add_step(std::move(step));
        history.last_state = slot.state;
        mp_netplay_menu::note("State loaded.");
    }
    if (steps_asked) {
        // The frames since the last copy are the first step back, but not the frame drawn since it was put back.
        if (!going_back && frames_since > 0) {
            steps--;
        }
        for (; steps > 0 && !history.steps.empty(); steps--) {
            undo_step();
        }
    }
    if (steps_asked || (load && !slot.rdram.empty())) {
        const Clock::time_point start = Clock::now();
        recomp::game_state::settle_for_put_back();
        const double settle = ms_since(start);
        if (settle > 50.0) {
            std::fprintf(stderr, "[rewind] waited %.1f ms for the renderer\n", settle);
        }
        going_back = !load;
        coroutines::aside(put_last_back, rdram);
        std::abort();  // it went on from the copy's aside
    }
    going_back = false;

    const bool save = save_button.take();
    if (++frames_since < frames_between && !history.last.empty() && !save) {
        return;
    }
    frames_since = 0;
    const Clock::time_point start = Clock::now();
    recomp::game_state::settle_for_copy(rdram);
    const double settle = ms_since(start);
    const uint32_t before = put_backs;
    coroutines::aside(take_copy, rdram);
    if (put_backs != before) {
        return;  // from here again, the game put back
    }
    if (save) {
        slot.rdram = history.last;
        slot.state = history.last_state;
        mp_netplay_menu::note("State saved.");
        if (test.every > 0.0 && test.next == Clock::time_point::max()) {
            test.start = history.steps.size();
            test.next = test.after_now();
        }
    }

    if (test.every > 0.0) {
        const double copy = ms_since(start) - settle;
        costs.copies++;
        costs.settle_ms += settle;
        costs.copy_ms += copy;
        costs.copy_most_ms = std::max(costs.copy_most_ms, copy);
        costs.bytes += history.steps.empty() ? 0 : history.steps.back().size();
        costs.state_bytes += history.last_state.runtime.size() + history.last_state.kept_size;
        costs.pages += std::exchange(pages_compared, 0);
        if (ms_since(costs.since) > 5000.0) {
            std::fprintf(stderr, "[rewind] %u copies: settle %.2f ms, copy %.2f ms (most %.2f), %zu KB each, %zu KB of them outside RDRAM; %zu pages compared; %zu steps, %zu MB\n",
                costs.copies, costs.settle_ms / costs.copies, costs.copy_ms / costs.copies, costs.copy_most_ms,
                costs.bytes / costs.copies / 1024, costs.state_bytes / costs.copies / 1024, costs.pages / costs.copies,
                history.steps.size(), history.size >> 20);
            costs = Costs();
        }
    }
    if (checked) {
        check_copy();
    }
}

#endif
