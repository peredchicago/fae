#pragma once
// The address field's « Local » pill (#127
// shown instead of « Non sécurisé » on a project of this computer (AddressBar::Security::
// Local). Its colours follow the PROFILE colour, like the profile button (2026-11-24):
//   icon + text  the profile's ink (ProfileColor::Ink, the profile button's own colour; a private window's eye-slash ink)
//   plate        the ink at 10 % (16 % on hover), as a SOLID colour over the surface the pill sits on:
//                c = surface + (ink − surface) × a (ProfileColor::Over, the profile plates' blend)
//   divider      after the pill: #4A405E
// Two surfaces: the top bar's field (#1A1522 (the field); also #127's column panel) and #127's compact bar (no field, on #2B2340 (the plate)).
// Geometry (Design::Address::local*): 20 high, radius 4, padding 5, Phosphor « monitor » 14, « Local » 13/16, gap 4.
// Pure C++17, no Win32: unit-tested in tests/address_test.cpp.
#include "profile-color.h"

namespace LocalPill {

inline constexpr ProfileColor::Rgb8 Field{0x28, 0x20, 0x3B}, Bare{0x2B, 0x23, 0x40};
inline constexpr ProfileColor::Rgb8 FieldDivider{0x4A, 0x40, 0x5E}, BareDivider{0x4A, 0x40, 0x5E};
inline constexpr double Plate = .10, PlateHover = .16;

struct Colors { ProfileColor::Rgb8 plate, hover, ink, divider; };
// `ink`: the profile's ink; `inField`: in a #1A1522 (the field) field (top bar, column) or on the bare #2B2340 (the plate) (compact bar).
inline Colors For(ProfileColor::Rgb8 ink, bool inField) {
    const auto surface = inField ? Field : Bare;
    return {ProfileColor::Over(ink, Plate, surface), ProfileColor::Over(ink, PlateHover, surface), ink, inField ? FieldDivider : BareDivider};
}

} // namespace LocalPill
