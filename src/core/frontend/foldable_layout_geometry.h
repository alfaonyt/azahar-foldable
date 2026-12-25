// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace FoldableLayout {

using Pixel = std::uint32_t;
constexpr Pixel FRACTION = 10000;

// Hinge edges use normalized coordinates along the axis perpendicular to the fold.
enum class Mode : Pixel { Disabled = 0, Auto = 1, Horizontal = 2, Vertical = 3 };

struct Rect {
    Pixel left, top, right, bottom;

    constexpr Pixel Width() const { return right - left; }
    constexpr Pixel Height() const { return bottom - top; }
};

struct Geometry {
    Rect top;
    Rect bottom;
};

constexpr Pixel Proportion(Pixel length, Pixel fraction) {
    return static_cast<Pixel>(static_cast<std::uint64_t>(length) * fraction / FRACTION);
}

// Fit a 3DS screen at its native aspect ratio inside a pane. Use integer scaling
// when requested and possible; otherwise fit fractionally (small windows are valid).
constexpr Rect Fit(Rect pane, Pixel source_width, Pixel source_height, bool integer_scaling) {
    Pixel width = pane.Width();
    Pixel height = pane.Height();
    const Pixel integer_factor = std::min(width / source_width, height / source_height);
    if (integer_scaling && integer_factor > 0) {
        width = source_width * integer_factor;
        height = source_height * integer_factor;
    } else if (static_cast<std::uint64_t>(width) * source_height >
               static_cast<std::uint64_t>(height) * source_width) {
        width = std::max<Pixel>(1, static_cast<Pixel>(
                                      static_cast<std::uint64_t>(height) * source_width / source_height));
    } else {
        height = std::max<Pixel>(1, static_cast<Pixel>(
                                       static_cast<std::uint64_t>(width) * source_height / source_width));
    }
    const Pixel x = pane.left + (pane.Width() - width) / 2;
    const Pixel y = pane.top + (pane.Height() - height) / 2;
    return {x, y, x + width, y + height};
}

constexpr Rect TabletopTouchPane(Pixel width, Pixel height, Pixel start) {
    // Around half the panel width is kept for touch, with controls beside it.
    const Pixel margin = Proportion(width, 2200);
    return {margin, start, width - margin,
            start + std::max<Pixel>(1, Proportion(height - start, 8200))};
}

// The result is in actual framebuffer pixels, independent of Android dp or
// screen orientation settings. The same layout drives drawing and touch hit-testing.
constexpr std::optional<Geometry> Make(Pixel width, Pixel height, Mode mode,
                                       Pixel hinge_start, Pixel hinge_end,
                                       bool swapped, bool integer_scaling, bool reserve_controls = true) {
    if (mode == Mode::Disabled || width < 4 || height < 4) {
        return std::nullopt;
    }

    Rect first{}, second{};
    const Pixel game_height = reserve_controls ? std::max<Pixel>(2, Proportion(height, 7200)) : height;
    const bool tabletop = mode == Mode::Horizontal && hinge_start >= 1500 &&
                          hinge_start <= hinge_end && hinge_end <= 8500;
    const bool book = mode == Mode::Vertical && hinge_start >= 1500 &&
                      hinge_start <= hinge_end && hinge_end <= 8500;
    if (tabletop) {
        const Pixel upper = std::clamp(Proportion(height, hinge_start), Pixel{1}, height - 1);
        const Pixel lower = std::clamp(Proportion(height, hinge_end), upper, height - 1);
        first = {0, 0, width, upper};
        second = reserve_controls ? TabletopTouchPane(width, height, lower)
                                  : Rect{0, lower, width, height};
    } else if (book) {
        const Pixel left = std::clamp(Proportion(width, hinge_start), Pixel{1}, width - 1);
        const Pixel right = std::clamp(Proportion(width, hinge_end), left, width - 1);
        first = {0, 0, left, game_height};
        second = {right, 0, width, game_height};
    } else if (static_cast<std::uint64_t>(width) * 100 >=
               static_cast<std::uint64_t>(height) * 145) {
        // Narrow cover display in landscape: both screens on one row,
        // with equal native scaling and a control strip below.
        const Pixel divisor = 400 + 320;
        const Pixel primary_width = swapped ? 320 : 400;
        const Pixel split = std::clamp(static_cast<Pixel>(
            static_cast<std::uint64_t>(width) * primary_width / divisor), Pixel{1}, width - 1);
        first = {0, 0, split, game_height};
        second = {split, 0, width, game_height};
    } else if (static_cast<std::uint64_t>(width) * 100 <
               static_cast<std::uint64_t>(height) * 70) {
        // Narrow cover display in portrait: screens stacked above a control strip.
        const Pixel split = game_height / 2;
        first = {0, 0, width, split};
        second = {0, split, width, game_height};
    } else {
        // Nearly square inner display: use a DS-like stacked layout, with
        // controls in the unused space beside and below the lower screen.
        const Pixel split = height / 2;
        first = {0, 0, width, split};
        second = reserve_controls ? TabletopTouchPane(width, height, split)
                                  : Rect{0, split, width, height};
    }
    const Rect top = Fit(swapped ? second : first, 400, 240, integer_scaling);
    const Rect bottom = Fit(swapped ? first : second, 320, 240, integer_scaling);
    return Geometry{top, bottom};
}

// Pack the entire transient configuration into a single atomic word. This prevents
// the emulation thread from seeing a mode and hinge coordinates from different updates.
constexpr Pixel Pack(Mode mode, Pixel start, Pixel end, bool reserve_controls) {
    return static_cast<Pixel>(mode) | (std::min(start, FRACTION) << 2) |
           (std::min(end, FRACTION) << 16) | (reserve_controls ? (Pixel{1} << 30) : 0);
}
constexpr Mode UnpackMode(Pixel packed) { return static_cast<Mode>(packed & 3); }
constexpr Pixel UnpackStart(Pixel packed) { return (packed >> 2) & 0x3fff; }
constexpr Pixel UnpackEnd(Pixel packed) { return (packed >> 16) & 0x3fff; }
constexpr bool UnpackReserveControls(Pixel packed) { return (packed & (Pixel{1} << 30)) != 0; }

} // namespace FoldableLayout
