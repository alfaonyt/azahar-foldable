// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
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

// These disjoint regions are shared by the native screen renderer and the
// Android overlay. Clipping a controller region to its view cannot move a
// button into a game screen, even if the overlay has different cutout insets.
struct ControlRegions {
    Rect left{};
    Rect right{};
    Rect footer{};
};

struct Panes {
    Rect first{};
    Rect second{};
    ControlRegions controls{};
};

constexpr Panes TabletopPanes(Pixel width, Pixel height, Pixel upper, Pixel lower,
                              bool reserve_controls) {
    Panes panes{};
    panes.first = {0, 0, width, upper};
    panes.second = {0, lower, width, height};
    if (reserve_controls) {
        const Pixel rail = Proportion(width, 2200);
        // Keep a dedicated footer below the lower screen, rather than placing
        // START/SELECT at a percentage of the independently inset overlay.
        const Pixel footer_top =
            lower + std::max<Pixel>(1, Proportion(height - lower, 7500));
        panes.second = {rail, lower, width - rail, footer_top};
        panes.controls.left = {0, lower, rail, height};
        panes.controls.right = {width - rail, lower, width, height};
        panes.controls.footer = {rail, footer_top, width - rail, height};
    }
    return panes;
}

// Choose the screen panes and the reserved controller regions together.
constexpr std::optional<Panes> MakePanes(Pixel width, Pixel height, Mode mode,
                                         Pixel hinge_start, Pixel hinge_end,
                                         bool swapped, bool reserve_controls) {
    if (mode == Mode::Disabled || width < 4 || height < 4) {
        return std::nullopt;
    }

    Panes panes{};
    const Pixel game_height =
        reserve_controls ? std::max<Pixel>(2, Proportion(height, 7200)) : height;
    const bool tabletop = mode == Mode::Horizontal && hinge_start >= 1500 &&
                          hinge_start <= hinge_end && hinge_end <= 8500;
    const bool book = mode == Mode::Vertical && hinge_start >= 1500 &&
                      hinge_start <= hinge_end && hinge_end <= 8500;
    if (tabletop) {
        const Pixel upper = std::clamp(Proportion(height, hinge_start), Pixel{1}, height - 1);
        const Pixel lower = std::clamp(Proportion(height, hinge_end), upper, height - 1);
        return TabletopPanes(width, height, upper, lower, reserve_controls);
    } else if (book) {
        const Pixel left = std::clamp(Proportion(width, hinge_start), Pixel{1}, width - 1);
        const Pixel right = std::clamp(Proportion(width, hinge_end), left, width - 1);
        panes.first = {0, 0, left, game_height};
        panes.second = {right, 0, width, game_height};
    } else if (static_cast<std::uint64_t>(width) * 100 >=
               static_cast<std::uint64_t>(height) * 145) {
        // Narrow cover display in landscape: both screens on one row.
        const Pixel primary_width = swapped ? 320 : 400;
        const Pixel split = std::clamp(static_cast<Pixel>(
            static_cast<std::uint64_t>(width) * primary_width / 720), Pixel{1}, width - 1);
        panes.first = {0, 0, split, game_height};
        panes.second = {split, 0, width, game_height};
    } else if (static_cast<std::uint64_t>(width) * 100 <
               static_cast<std::uint64_t>(height) * 70) {
        // Narrow cover display in portrait: screens stacked above a control strip.
        const Pixel split = game_height / 2;
        panes.first = {0, 0, width, split};
        panes.second = {0, split, width, game_height};
    } else {
        const Pixel split = height / 2;
        return TabletopPanes(width, height, split, split, reserve_controls);
    }
    if (reserve_controls) {
        // On non-tabletop displays, all controls live below both game screens.
        const Pixel left = Proportion(width, 3900);
        const Pixel right = width - left;
        panes.controls.left = {0, game_height, left, height};
        panes.controls.footer = {left, game_height, right, height};
        panes.controls.right = {right, game_height, width, height};
        if (book) {
            // A vertical hinge may also bisect the control strip. Keep the
            // center hotkeys off the crease by moving them under the left pane,
            // while fitting the left/right group to their respective panes.
            const Pixel left_hinge = panes.first.right;
            const Pixel right_hinge = panes.second.left;
            const Pixel left_group = Proportion(left_hinge, 7400);
            panes.controls.left = {0, game_height, left_group, height};
            panes.controls.footer = {left_group, game_height, left_hinge, height};
            panes.controls.right = {right_hinge, game_height, width, height};
        }
    }
    return panes;
}

// The result is in actual framebuffer pixels, independent of Android dp or
// screen orientation settings. The same layout drives drawing and touch hit-testing.
constexpr std::optional<Geometry> Make(Pixel width, Pixel height, Mode mode,
                                       Pixel hinge_start, Pixel hinge_end,
                                       bool swapped, bool integer_scaling,
                                       bool reserve_controls = true) {
    const auto panes = MakePanes(width, height, mode, hinge_start, hinge_end, swapped,
                                 reserve_controls);
    if (!panes) {
        return std::nullopt;
    }
    return Geometry{Fit(swapped ? panes->second : panes->first, 400, 240, integer_scaling),
                    Fit(swapped ? panes->first : panes->second, 320, 240, integer_scaling)};
}

// Keep this order in sync with Android's InputOverlay slot mapping.
enum class Slot : std::size_t {
    A, B, X, Y, L, R, ZL, ZR, Start, Select, Dpad, CirclePad, CStick,
    Home, Swap, Turbo, Combo, Count
};
using Slots = std::array<Rect, static_cast<std::size_t>(Slot::Count)>;

constexpr Rect Clip(Rect a, Rect b) {
    const Pixel l = std::max(a.left, b.left), t = std::max(a.top, b.top);
    const Pixel r = std::min(a.right, b.right), bot = std::min(a.bottom, b.bottom);
    return l < r && t < bot ? Rect{l, t, r, bot} : Rect{};
}

constexpr Rect FractionalRect(Rect r, Pixel x1, Pixel y1, Pixel x2, Pixel y2) {
    return {r.left + Proportion(r.Width(), x1), r.top + Proportion(r.Height(), y1),
            r.left + Proportion(r.Width(), x2), r.top + Proportion(r.Height(), y2)};
}

constexpr Rect CenterSquare(Rect r) {
    const Pixel side = std::min(r.Width(), r.Height());
    const Pixel x = r.left + (r.Width() - side) / 2;
    const Pixel y = r.top + (r.Height() - side) / 2;
    return {x, y, x + side, y + side};
}

// Clip each reserved region separately, then place controls within the remaining
// safe space. A bottom cutout can make the footer shorter, but cannot push
// START/SELECT into the lower touchscreen. Slot boundaries also prevent
// optional controls and large user-selected scales from covering one another.
constexpr Slots MakeSlots(const Panes& panes, Rect safe_view) {
    const Rect left = Clip(panes.controls.left, safe_view);
    const Rect right = Clip(panes.controls.right, safe_view);
    const Rect center = Clip(panes.controls.footer, safe_view);
    Slots slots{};
    const auto set = [&](Slot slot, Rect r) { slots[static_cast<std::size_t>(slot)] = r; };
    const bool tall_left = left.Height() >= left.Width();
    if (tall_left) {
        set(Slot::L, FractionalRect(left, 0, 0, 5000, 2000));
        set(Slot::ZL, FractionalRect(left, 5000, 0, 10000, 2000));
        set(Slot::CirclePad, FractionalRect(left, 0, 2000, 10000, 5900));
        set(Slot::Dpad, FractionalRect(left, 0, 5900, 10000, 10000));
    } else {
        set(Slot::CirclePad, FractionalRect(left, 0, 0, 4000, 10000));
        set(Slot::Dpad, FractionalRect(left, 4000, 0, 8000, 10000));
        set(Slot::L, FractionalRect(left, 8000, 0, 10000, 5000));
        set(Slot::ZL, FractionalRect(left, 8000, 5000, 10000, 10000));
    }

    const bool tall_right = right.Height() >= right.Width();
    Rect diamond{};
    if (tall_right) {
        set(Slot::ZR, FractionalRect(right, 0, 0, 5000, 2000));
        set(Slot::R, FractionalRect(right, 5000, 0, 10000, 2000));
        diamond = CenterSquare(FractionalRect(right, 0, 2000, 10000, 7900));
        set(Slot::CStick, FractionalRect(right, 0, 7900, 10000, 10000));
    } else {
        diamond = CenterSquare(FractionalRect(right, 0, 0, 5800, 10000));
        set(Slot::CStick, FractionalRect(right, 5800, 0, 8000, 10000));
        set(Slot::R, FractionalRect(right, 8000, 0, 10000, 5000));
        set(Slot::ZR, FractionalRect(right, 8000, 5000, 10000, 10000));
    }
    set(Slot::X, FractionalRect(diamond, 3333, 0, 6666, 3333));
    set(Slot::Y, FractionalRect(diamond, 0, 3333, 3333, 6666));
    set(Slot::A, FractionalRect(diamond, 6666, 3333, 10000, 6666));
    set(Slot::B, FractionalRect(diamond, 3333, 6666, 6666, 10000));

    constexpr Slot footer[] = {Slot::Turbo, Slot::Home, Slot::Select,
                               Slot::Start, Slot::Swap, Slot::Combo};
    for (Pixel i = 0; i < 6; ++i) {
        const Pixel a = i * FRACTION / 6, b = (i + 1) * FRACTION / 6;
        if (static_cast<std::uint64_t>(center.Width()) * 100 >=
            static_cast<std::uint64_t>(center.Height()) * 145) {
            set(footer[i], FractionalRect(center, a, 0, b, 10000));
        } else if (static_cast<std::uint64_t>(center.Height()) * 100 >=
                   static_cast<std::uint64_t>(center.Width()) * 145) {
            set(footer[i], FractionalRect(center, 0, a, 10000, b));
        } else {
            // Keep SELECT/START side by side in the middle row.
            constexpr Pixel row[] = {0, 0, 1, 1, 2, 2};
            constexpr Pixel col[] = {0, 1, 0, 1, 0, 1};
            set(footer[i], FractionalRect(center, col[i] * 5000, row[i] * FRACTION / 3,
                                           (col[i] + 1) * 5000,
                                           (row[i] + 1) * FRACTION / 3));
        }
    }
    return slots;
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
