#ifndef MP_SAME_MATH_H
#define MP_SAME_MATH_H

#include <cmath>
#include <cstdint>
#include <limits>

// sin, cos, atan2, asin, log, exp, pow and hypot that give the same bits on every PC, for what a program works out
// itself and the game then reads: a model or a movement it makes, a color it changes. An online match needs the
// game's memory alike on every player's computer (docs/netplay.md), and the C library's own don't promise it. Of one
// Windows library, sin and atan2 of a double and asin of a float give another last bit on a processor with FMA3 than
// on one without; Wine's library differs from Windows' in all of these. In a build of several games in one, movements
// converted as the program started came out 0x130 bytes longer on one PC (Windows) than on the other (Wine).
//
// Only +, -, *, / and sqrt, which IEEE 754 rounds one way, and steps that are exact. In double: right to within a few
// units of its last place, so a float made from one is the nearest or its neighbour. Not for a build with -ffast-math.
//
// The pragmas: a product and a sum may not be fused into one step, which rounds once where the two round twice. GCC
// does that by itself wherever the processor it builds for has FMA3, and some systems' GCC builds for one by default.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("fp-contract=off")
#endif
namespace mp::same_math {
#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

    inline constexpr double PI = 3.14159265358979323846;

    namespace detail {
        // x less the nearest multiple of pi / 2, and which of the four quarters that is.
        inline double quarter(double x, int& q) {
            constexpr double HI = 0x1.921fb54400000p+0, LO = 0x1.0b4611a626331p-34; // pi / 2 in two parts
            const double n = std::floor(x * (2 / PI) + 0.5);
            q = int(int64_t(n) & 3);
            return (x - n * HI) - n * LO;
        }
        inline double sin_near_0(double r) {
            const double z = r * r;
            double s = 0;
            for (int k = 19; k >= 3; k -= 2) {
                s = z / (k * (k - 1)) * (1 - s);
            }
            return r * (1 - s);
        }
        inline double cos_near_0(double r) {
            const double z = r * r;
            double s = 0;
            for (int k = 20; k >= 2; k -= 2) {
                s = z / (k * (k - 1)) * (1 - s);
            }
            return 1 - s;
        }
        // Of 0 or more.
        inline double atan_up(double x) {
            if (x > 1) {
                return PI / 2 - atan_up(1 / x);
            }
            for (int i = 0; i < 2; i++) { // atan x = 2 atan(x / (1 + sqrt(1 + x^2))): to 0.2 at most
                x = x / (1 + std::sqrt(1 + x * x));
            }
            const double z = x * x;
            double s = 0;
            for (int k = 25; k >= 1; k -= 2) {
                s = 1.0 / k - z * s;
            }
            return 4 * x * s;
        }
    }

    // Angles to about a million turns; past that the result is as much noise as the angle is.
    inline double sin(double x) {
        if (!(std::fabs(x) < 1e7)) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        int q;
        const double r = detail::quarter(x, q);
        const double v = (q & 1) != 0 ? detail::cos_near_0(r) : detail::sin_near_0(r);
        return (q & 2) != 0 ? -v : v;
    }
    inline double cos(double x) {
        if (!(std::fabs(x) < 1e7)) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        int q;
        const double r = detail::quarter(x, q);
        const double v = (q & 1) != 0 ? detail::sin_near_0(r) : detail::cos_near_0(r);
        return q == 1 || q == 2 ? -v : v;
    }

    inline double atan2(double y, double x) {
        if (std::isnan(x) || std::isnan(y)) {
            return x + y;
        }
        const double ay = std::fabs(y), ax = std::fabs(x);
        double a = ay == ax ? (ay == 0 ? 0 : PI / 4) : ax == 0 ? PI / 2 : detail::atan_up(ay / ax);
        if (std::signbit(x)) {
            a = PI - a;
        }
        return std::signbit(y) ? -a : a;
    }
    inline double asin(double x) { return atan2(x, std::sqrt((1 - x) * (1 + x))); }

    inline double log(double x) {
        if (!(x > 0) || std::isinf(x)) {
            return x == 0 ? -std::numeric_limits<double>::infinity()
                : x > 0 ? x : std::numeric_limits<double>::quiet_NaN();
        }
        int e;
        double m = std::frexp(x, &e); // 0.5 to 1
        if (m < 0.70710678118654752440) {
            m *= 2;
            e--;
        }
        const double s = (m - 1) / (m + 1), z = s * s; // log m = 2 (s + s^3 / 3 + s^5 / 5 ...), s to 0.172
        double sum = 0;
        for (int k = 23; k >= 1; k -= 2) {
            sum = 1.0 / k + z * sum;
        }
        constexpr double LN2_HI = 0x1.62e42fee00000p-1, LN2_LO = 0x1.a39ef35793c76p-33;
        return e * LN2_HI + (2 * s * sum + e * LN2_LO);
    }
    inline double exp(double x) {
        if (!(x < 709)) {
            return x >= 709 ? std::numeric_limits<double>::infinity() : x;
        }
        if (x < -708) {
            return 0;
        }
        constexpr double LN2_HI = 0x1.62e42fee00000p-1, LN2_LO = 0x1.a39ef35793c76p-33;
        const double n = std::floor(x / 0.69314718055994530942 + 0.5);
        const double r = (x - n * LN2_HI) - n * LN2_LO;
        double sum = 1;
        for (int k = 15; k >= 1; k--) {
            sum = 1 + r / k * sum;
        }
        return std::ldexp(sum, int(n));
    }
    // Of 0 or more; of less, not a number.
    inline double pow(double x, double y) {
        if (y == 0 || x == 1) {
            return 1;
        }
        return x == 0 ? (y > 0 ? 0 : std::numeric_limits<double>::infinity()) : exp(y * log(x));
    }

    inline double hypot(double x, double y, double z = 0) { return std::sqrt(x * x + y * y + z * z); }

    // Of a float, a float, as std's are.
    inline float sin(float x) { return float(sin(double(x))); }
    inline float cos(float x) { return float(cos(double(x))); }
    inline float atan2(float y, float x) { return float(atan2(double(y), double(x))); }
    inline float asin(float x) { return float(asin(double(x))); }
    inline float log(float x) { return float(log(double(x))); }
    inline float exp(float x) { return float(exp(double(x))); }
    inline float pow(float x, float y) { return float(pow(double(x), double(y))); }
    inline float hypot(float x, float y, float z = 0) { return float(hypot(double(x), double(y), double(z))); }
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif
