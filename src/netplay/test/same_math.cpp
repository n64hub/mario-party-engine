// same_math.h: near the C library's own, and the same bits on every compiler and processor this runs on (the digest,
// taken once: a run that gets another one has found a PC that would go out of step).
#include "../../same_math.h"

#include <cstdio>
#include <cstring>

namespace same = mp::same_math;

static int failed = 0;
static uint64_t digest = 0xcbf29ce484222325ull;

static void check(const char* what, double x, double y, double got, double want) {
    uint64_t bits;
    std::memcpy(&bits, &got, 8);
    for (int i = 0; i < 8; i++) {
        digest = (digest ^ (bits >> (8 * i) & 0xFF)) * 0x100000001b3ull;
    }
    const double off = std::fabs(got - want), room = 1e-14 * (std::fabs(want) > 1 ? std::fabs(want) : 1);
    if (!(off <= room) && failed++ < 20) {
        std::printf("%s(%.17g, %.17g) is %.17g, the C library's %.17g\n", what, x, y, got, want);
    }
}

int main() {
    uint64_t state = 1;
    const auto next = [&](double low, double high) { // xorshift64*, the same numbers everywhere
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        // volatile: the product rounded by itself, also where the compiler would fuse it with the sum
        const volatile double above = (high - low) * (double((state * 0x2545F4914F6CDD1Dull) >> 12) / 4503599627370496.0);
        return low + above;
    };
    for (int i = 0; i < 200000; i++) {
        const double a = next(-40, 40), y = next(-3, 3), x = next(-3, 3), u = next(-1, 1), p = next(0, 4);
        check("sin", a, 0, same::sin(a), std::sin(a));
        check("cos", a, 0, same::cos(a), std::cos(a));
        check("atan2", y, x, same::atan2(y, x), std::atan2(y, x));
        check("asin", u, 0, same::asin(u), std::asin(u));
        check("log", p, 0, same::log(p), std::log(p));
        check("exp", x, 0, same::exp(x), std::exp(x));
        check("pow", p, x, p > 0.1 ? same::pow(p, x) : 0, p > 0.1 ? std::pow(p, x) : 0);
        check("hypot", x, y, same::hypot(x, y), std::hypot(x, y));
    }
    // The corners the callers reach: straight up, straight back, nothing at all.
    const double ends[] = { 0.0, -0.0, 1.0, -1.0, 0.5, 1e-30 };
    for (double y : ends) {
        for (double x : ends) {
            check("atan2", y, x, same::atan2(y, x), std::atan2(y, x));
        }
        check("asin", y, 0, same::asin(y), std::asin(y));
        check("sin", y, 0, same::sin(y), std::sin(y));
        check("exp", y, 0, same::exp(y), std::exp(y));
    }
    check("pow", 0, 0.6, same::pow(0.0, 0.6), 0);
    check("pow", 0, 0, same::pow(0.0, 0.0), 1);

    constexpr uint64_t WANT = 0x75ae84ded93a2e0cull;
    if (digest != WANT) {
        std::printf("digest 0x%016llxull, not 0x%016llxull: these bits differ from the other PCs'\n",
            (unsigned long long)digest, (unsigned long long)WANT);
        failed++;
    }
    std::printf("%s\n", failed != 0 ? "FAIL" : "same_math: ok");
    return failed != 0;
}
