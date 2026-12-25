// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/frontend/foldable_layout_geometry.h"
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace FoldableLayout;

static bool Overlap(const Rect& a, const Rect& b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

static void CheckRect(Rect r, Pixel w, Pixel h, Pixel source_width) {
    assert(r.left < r.right && r.top < r.bottom);
    assert(r.right <= w && r.bottom <= h);
    // Rounding can move the aspect ratio by at most one pixel on realistic sizes.
    if (r.Width() >= 4 && r.Height() >= 4) {
        const auto error = std::llabs(static_cast<long long>(r.Width()) * 240 -
                                      static_cast<long long>(r.Height()) * source_width);
        assert(error <= static_cast<long long>(std::max(source_width, 240u)));
    }
}

static void Check(Pixel w, Pixel h, Mode mode, Pixel start, Pixel end, bool swapped,
                  bool integer_scaling, bool controls) {
    const auto g = Make(w, h, mode, start, end, swapped, integer_scaling, controls);
    assert(g);
    CheckRect(g->top, w, h, 400);
    CheckRect(g->bottom, w, h, 320);
    assert(!Overlap(g->top, g->bottom));
    const auto& first = swapped ? g->bottom : g->top;
    const auto& second = swapped ? g->top : g->bottom;
    const bool valid_split = start >= 1500 && start <= end && end <= 8500;
    if (mode == Mode::Horizontal && valid_split) {
        const Pixel upper = std::clamp(Proportion(h, start), Pixel{1}, h - 1);
        const Pixel lower = std::clamp(Proportion(h, end), upper, h - 1);
        assert(first.bottom <= upper);
        assert(second.top >= lower);
        if (controls) {
            assert(second.left >= Proportion(w, 2200));
            assert(second.right <= w - Proportion(w, 2200));
        }
    }
    if (mode == Mode::Vertical && valid_split) {
        const Pixel left = std::clamp(Proportion(w, start), Pixel{1}, w - 1);
        const Pixel right = std::clamp(Proportion(w, end), left, w - 1);
        assert(first.right <= left);
        assert(second.left >= right);
    }
    if (integer_scaling && g->top.Width() >= 400 && g->top.Height() >= 240) {
        assert(g->top.Width() % 400 == 0 && g->top.Height() % 240 == 0);
    }
    if (integer_scaling && g->bottom.Width() >= 320 && g->bottom.Height() >= 240) {
        assert(g->bottom.Width() % 320 == 0 && g->bottom.Height() % 240 == 0);
    }
}

int main() {
    assert(!Make(2484, 2232, Mode::Disabled, 0, 0, false, false));
    assert(!Make(0, 2232, Mode::Auto, 0, 0, false, false));
    assert(!Make(2, 2, Mode::Auto, 0, 0, false, false));

    unsigned checks = 0;
    const std::pair<Pixel, Pixel> devices[] = {
        {2484, 2232}, {2232, 2484}, // Motorola Razr Fold inner panel
        {2520, 1080}, {1080, 2520}, // Motorola Razr Fold cover panel
        {2392, 2160}, {2160, 2392}, {1920, 1080}, {1080, 1920},
        {540, 960}, {720, 720}, {64, 64}, {4, 4}
    };
    for (auto [w, h] : devices) {
        for (auto mode : {Mode::Auto, Mode::Horizontal, Mode::Vertical}) {
            for (auto [start, end] : {std::pair{0u, 0u}, std::pair{4900u, 5100u},
                                     std::pair{3500u, 3800u}, std::pair{5000u, 5000u},
                                     std::pair{8000u, 8200u}, std::pair{2000u, 9500u}}) {
                for (bool swapped : {false, true}) {
                    for (bool integer_scaling : {false, true}) {
                        for (bool controls : {false, true}) {
                            Check(w, h, mode, start, end, swapped, integer_scaling, controls);
                            const auto packed = Pack(mode, start, end, controls);
                            assert(UnpackMode(packed) == mode);
                            assert(UnpackStart(packed) == start);
                            assert(UnpackEnd(packed) == end);
                            assert(UnpackReserveControls(packed) == controls);
                            ++checks;
                        }
                    }
                }
            }
        }
    }

    // Exhaustive small-window sizes guard against unsigned underflow and zero-size panes.
    for (Pixel w = 4; w <= 80; ++w) {
        for (Pixel h = 4; h <= 80; ++h) {
            for (auto mode : {Mode::Auto, Mode::Horizontal, Mode::Vertical}) {
                Check(w, h, mode, 4900, 5100, false, false, true);
                ++checks;
            }
        }
    }
    std::cout << "PASS: " << checks << " layout scenarios, including real Razr Fold dimensions.\n";
}
