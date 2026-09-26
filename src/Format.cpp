#include "Format.h"
#include "MathUtil.h"

#include <cstdio>
#include <cmath>
#include <cstring>

namespace sim {

namespace {
constexpr double LY_KM_LOCAL = 9.4607304725808e12;
constexpr double AU_KM_LOCAL = 149597870.7;

std::string sprintfStr(const char* fmt, double v) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), fmt, v);
    return std::string(buf);
}
} // namespace

std::string groupDigits(double v, int decimals) {
    const bool neg = (v < 0.0);
    v = std::fabs(v);

    char buf[160];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);

    std::string s(buf);
    // Split off the fractional part; only the integer side gets separators.
    std::string frac;
    const size_t dot = s.find('.');
    if (dot != std::string::npos) { frac = s.substr(dot); s = s.substr(0, dot); }

    std::string out;
    const int n = static_cast<int>(s.size());
    for (int i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) out += ' ';
        out += s[static_cast<size_t>(i)];
    }
    return (neg ? "-" : "") + out + frac;
}

std::string formatDistanceKm(double km) {
    const double a = std::fabs(km);

    if (a < 1.0)                  return sprintfStr("%.0f m", km * 1000.0);
    if (a < 1.0e6)                return groupDigits(km, 0) + " km";

    const double au = km / AU_KM_LOCAL;
    if (a < 0.01 * AU_KM_LOCAL)   return groupDigits(km, 0) + " km";
    if (std::fabs(au) < 1000.0)   return sprintfStr("%.4g AU", au);

    const double ly = km / LY_KM_LOCAL;
    if (std::fabs(ly) < 0.1)      return sprintfStr("%.2f light-hours",
                                                    km / (299792.458 * 3600.0));
    return sprintfStr("%.3g light-years", ly);
}

std::string formatDistanceLong(double km) {
    const double au = km / AU_KM_LOCAL;
    const double ly = km / LY_KM_LOCAL;

    std::string s = groupDigits(km, 0) + " km";
    if (std::fabs(au) >= 1.0e-4) s += "   /   " + sprintfStr("%.5g AU", au);
    if (std::fabs(ly) >= 1.0e-3) s += "   /   " + sprintfStr("%.4g ly", ly);
    return s;
}

std::string formatLightTime(double km) {
    const double sec = std::fabs(km) / 299792.458;

    if (sec < 1.0)      return sprintfStr("%.1f ms",      sec * 1000.0);
    if (sec < 90.0)     return sprintfStr("%.2f seconds", sec);
    if (sec < 5400.0)   return sprintfStr("%.2f minutes", sec / 60.0);
    if (sec < 172800.0) return sprintfStr("%.2f hours",   sec / 3600.0);
    if (sec < 3.15e7)   return sprintfStr("%.2f days",    sec / 86400.0);
    return sprintfStr("%.3f years", sec / 3.15576e7);
}

std::string formatDuration(double days) {
    const double a = std::fabs(days);
    const char* sign = (days < 0.0) ? "-" : "";

    if (a < 1.0 / 1440.0) return sign + sprintfStr("%.1f s",  a * 86400.0);
    if (a < 1.0 / 24.0)   return sign + sprintfStr("%.1f min", a * 1440.0);
    if (a < 2.0)          return sign + sprintfStr("%.2f h",   a * 24.0);
    if (a < 800.0)        return sign + sprintfStr("%.2f days", a);
    return sign + sprintfStr("%.3f years", a / 365.256898);
}

std::string formatMass(double kg) {
    if (kg <= 0.0) return "unknown";

    const double earths = kg / 5.97237e24;
    std::string s = sprintfStr("%.4g kg", kg);

    if (earths >= 0.01)        s += sprintfStr("   (%.4g Earth masses)", earths);
    else if (earths >= 1e-6)   s += sprintfStr("   (%.3g Moon masses)", kg / 7.342e22);
    return s;
}

std::string formatSpeed(double kmPerSec) {
    if (kmPerSec <= 0.0) return "-";
    return sprintfStr("%.3f km/s", kmPerSec)
         + "   /   " + groupDigits(kmPerSec * 3600.0, 0) + " km/h";
}

std::string formatTimeRate(double d) {
    const double a = std::fabs(d);
    const char* sign = (d < 0.0) ? "-" : "";

    if (a == 0.0)   return "paused";
    if (a < 1.0/1440.0) return sign + sprintfStr("%.2f sec/s", a * 86400.0);
    if (a < 1.0/24.0)   return sign + sprintfStr("%.2f min/s", a * 1440.0);
    if (a < 1.0)        return sign + sprintfStr("%.2f hours/s", a * 24.0);
    if (a < 400.0)      return sign + sprintfStr("%.4g days/s", a);
    if (a < 40000.0)    return sign + sprintfStr("%.4g years/s", a / 365.2569);
    return sign + sprintfStr("%.4g centuries/s", a / 36525.0);
}

std::string formatTempC(double c) {
    return sprintfStr("%.0f C", c) + sprintfStr("   (%.0f K)", c + 273.15);
}

} // namespace sim
