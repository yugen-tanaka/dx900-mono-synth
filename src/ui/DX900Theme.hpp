// Panel brown background color and derived cabinet/cutout accents for DX900 Mono Synth.
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cstdint>

namespace dx900::synth::ui::theme
{

// ============================================================================
// Panel Background Brown
// ============================================================================
inline constexpr std::uint8_t kPanelBrownR = 86; // 0x56
inline constexpr std::uint8_t kPanelBrownG = 36; // 0x24
inline constexpr std::uint8_t kPanelBrownB = 18; // 0x12

/// Returns the solid brown colour used for the main front panel deck.
inline juce::Colour panelBackground()
{
    return juce::Colour::fromRGB(kPanelBrownR, kPanelBrownG, kPanelBrownB);
}

/// Top gradient stop for the keyboard cheek blocks, derived from panelBackground().
inline juce::Colour cheekBlockTop()
{
    return panelBackground().darker(0.28f);
}

/// Bottom gradient stop for the keyboard cheek blocks, derived from panelBackground().
inline juce::Colour cheekBlockBottom()
{
    return panelBackground().darker(0.58f);
}

/// Subtle warm bottom-lip chamfer catchlight for panel cutouts, derived from panelBackground().
inline juce::Colour cutoutChamferHighlight()
{
    return panelBackground().brighter(0.55f).withAlpha(0.27f);
}

} // namespace dx900::synth::ui::theme
