#pragma once
// Small anti-aliased shapes shared by the taskbar widget and the flyout: a charge ring and a polyline.
// Both draw through a caller-supplied blend(x, y, r, g, b, alpha) so they work on any pixel buffer.
#include <algorithm>
#include <cmath>

namespace shapes {

struct Color { int r, g, b; };

inline Color Mix(Color a, Color b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return { (int)std::lround(a.r + (b.r - a.r) * t), (int)std::lround(a.g + (b.g - a.g) * t),
             (int)std::lround(a.b + (b.b - a.b) * t) };
}

inline double EaseOut(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
}

// A ring of radius r (to the middle of the stroke) around (cx, cy), filled clockwise from the top to `pct`.
// The rest is a faint track. `shimmer` in [0, 1) moves a soft highlight along the filled part; < 0 = none.
template <class Blend>
void Ring(Blend blend, double cx, double cy, double r, double thick, int pct, Color fill, int fillA, Color track,
          int trackA, double shimmer = -1.0, Color glint = { 255, 255, 255 }) {
    const double half = thick / 2.0, pi = 3.14159265358979323846;
    const double filled = std::clamp(pct, 0, 100) / 100.0;
    const int x0 = (int)std::floor(cx - r - half - 1), x1 = (int)std::ceil(cx + r + half + 1);
    const int y0 = (int)std::floor(cy - r - half - 1), y1 = (int)std::ceil(cy + r + half + 1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            const double d = std::sqrt(dx * dx + dy * dy);
            const double cover = std::clamp(half + 0.5 - std::fabs(d - r), 0.0, 1.0);
            if (cover <= 0) continue;
            double a = std::atan2(dx, -dy) / (2 * pi);  // 0 at the top, clockwise
            if (a < 0) a += 1.0;
            // Soft end of the filled arc, about one pixel wide along the stroke.
            const double edgePx = (filled - a) * 2 * pi * r;
            const double inFill = pct < 0 ? 0.0 : std::clamp(edgePx + 0.5, 0.0, 1.0);
            if (inFill < 1.0) blend(x, y, track, (int)(trackA * cover * (1.0 - inFill)));
            if (inFill > 0.0) {
                blend(x, y, fill, (int)(fillA * cover * inFill));
                if (shimmer >= 0 && filled > 0) {
                    const double at = shimmer * filled, width = std::max(0.06, filled * 0.18);
                    const double g = std::exp(-((a - at) * (a - at)) / (2 * width * width / 4));
                    blend(x, y, glint, (int)(fillA * cover * inFill * 0.75 * g));
                }
            }
        }
}

// An anti-aliased line of the given thickness from (ax, ay) to (bx, by).
template <class Blend>
void Line(Blend blend, double ax, double ay, double bx, double by, double thick, Color c, int alpha) {
    const double half = thick / 2.0;
    const int x0 = (int)std::floor(std::min(ax, bx) - half - 1), x1 = (int)std::ceil(std::max(ax, bx) + half + 1);
    const int y0 = (int)std::floor(std::min(ay, by) - half - 1), y1 = (int)std::ceil(std::max(ay, by) + half + 1);
    const double vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const double px = x + 0.5 - ax, py = y + 0.5 - ay;
            const double t = len2 > 0 ? std::clamp((px * vx + py * vy) / len2, 0.0, 1.0) : 0.0;
            const double ex = px - vx * t, ey = py - vy * t;
            const double cover = std::clamp(half + 0.5 - std::sqrt(ex * ex + ey * ey), 0.0, 1.0);
            if (cover > 0) blend(x, y, c, (int)(alpha * cover));
        }
}

}  // namespace shapes
