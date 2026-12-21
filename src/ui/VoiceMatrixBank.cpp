#include "ui/VoiceMatrixBank.hpp"
#include "plugin/DX900MonoSynthParams.hpp"
#include "ui/DX900Theme.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::ui
{

namespace
{

constexpr std::array<VoiceMatrixBank::ButtonSpec, VoiceMatrixBank::kButtonCount> kSpecs = {{
    // Row 0 (Top, left to right)
    {dsp::VoiceId::Trombone,       "TROM-\nBONE",     VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Trumpet,        "TRUMPET",         VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Clarinet,       "CLARINET",        VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Flute,          "FLUTE",           VoiceMatrixBank::CapColor::White},
    {dsp::VoiceId::Violin,         "VIOLIN",          VoiceMatrixBank::CapColor::Yellow},
    {dsp::VoiceId::HawaiianGuitar, "HAWAIIAN\nGUITAR",VoiceMatrixBank::CapColor::Yellow},
    {dsp::VoiceId::Whistle,        "WHISTLE",         VoiceMatrixBank::CapColor::White},
    {dsp::VoiceId::SyntheSound1,   "SYNTHE\nSOUND I", VoiceMatrixBank::CapColor::Red},

    // Row 1 (Bottom, left to right)
    {dsp::VoiceId::Bassoon,        "BASSOON",         VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Horn,           "HORN",            VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Oboe,           "OBOE",            VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::Piccolo,        "PICCOLO",         VoiceMatrixBank::CapColor::White},
    {dsp::VoiceId::Sitar,          "SITAR",           VoiceMatrixBank::CapColor::Yellow},
    {dsp::VoiceId::ElectricGuitar, "ELECTRIC\nGUITAR",VoiceMatrixBank::CapColor::Yellow},
    {dsp::VoiceId::Voice,          "VOICE",           VoiceMatrixBank::CapColor::Red},
    {dsp::VoiceId::SyntheSound2,   "SYNTHE\nSOUND II",VoiceMatrixBank::CapColor::Red},
}};

struct CapPalette
{
    juce::Colour offTop;
    juce::Colour offBot;
    juce::Colour offSkirt;
    juce::Colour offRidge;

    juce::Colour onCore;
    juce::Colour onMid;
    juce::Colour onRim;
    juce::Colour onSkirt;
    juce::Colour onRidge;
    juce::Colour onGlow;

    juce::Colour textOff;
    juce::Colour textOn;
    bool darkTextHalo;
};

CapPalette paletteFor(VoiceMatrixBank::CapColor c) noexcept
{
    switch (c)
    {
        case VoiceMatrixBank::CapColor::Red:
            return {
                juce::Colour(0xFFB31D16), // offTop
                juce::Colour(0xFF8F130E), // offBot
                juce::Colour(0xFF720E09), // offSkirt
                juce::Colour(0xFFDF5C50), // offRidge
                juce::Colour(0xFFFFF0B0), // onCore (hot warm tungsten center)
                juce::Colour(0xFFF02A16), // onMid
                juce::Colour(0xFFC21810), // onRim
                juce::Colour(0xFFF23E1E), // onSkirt (illuminated front apron)
                juce::Colour(0xFFFFD8A6), // onRidge
                juce::Colour(0x75FF5A24), // onGlow (~0.46 alpha)
                juce::Colour(0xFFF2EBE0), // textOff
                juce::Colour(0xFFFFFFFF), // textOn
                true                      // darkTextHalo
            };
        case VoiceMatrixBank::CapColor::White:
            return {
                juce::Colour(0xFFDFD9CA), // offTop (slightly deeper unlit ivory)
                juce::Colour(0xFFC9C1B0), // offBot
                juce::Colour(0xFFA9A08E), // offSkirt
                juce::Colour(0xFFF4EFE4), // offRidge
                juce::Colour(0xFFFFFFFF), // onCore (brilliant warm-white bulb)
                juce::Colour(0xFFFFF8DA), // onMid
                juce::Colour(0xFFFFE59E), // onRim
                juce::Colour(0xFFF7E3AA), // onSkirt
                juce::Colour(0xFFFFFFFF), // onRidge
                juce::Colour(0x75FFEBAA), // onGlow (~0.46 alpha)
                juce::Colour(0xFF1E1B18), // textOff
                juce::Colour(0xFF100E0C), // textOn
                false                     // darkTextHalo
            };
        case VoiceMatrixBank::CapColor::Yellow:
            return {
                juce::Colour(0xFFD6980C), // offTop (slightly deeper unlit amber)
                juce::Colour(0xFFB97D05), // offBot
                juce::Colour(0xFF946003), // offSkirt
                juce::Colour(0xFFF0C248), // offRidge
                juce::Colour(0xFFFFFFDE), // onCore (radiant golden bulb)
                juce::Colour(0xFFFFBC18), // onMid
                juce::Colour(0xFFDF8E04), // onRim
                juce::Colour(0xFFF5AA12), // onSkirt
                juce::Colour(0xFFFFF4A8), // onRidge
                juce::Colour(0x7AFFC826), // onGlow (~0.48 alpha)
                juce::Colour(0xFF1E1B18), // textOff
                juce::Colour(0xFF100E0C), // textOn
                false                     // darkTextHalo
            };
    }
    return {};
}

} // namespace

const std::array<VoiceMatrixBank::ButtonSpec, VoiceMatrixBank::kButtonCount>&
VoiceMatrixBank::buttonSpecs() noexcept
{
    return kSpecs;
}

VoiceMatrixBank::VoiceMatrixBank(juce::AudioProcessorValueTreeState& apvts)
    : apvts_(apvts)
{
    setInterceptsMouseClicks(true, false);

    if (auto* param = apvts_.getParameter(plugin::param_ids::kVoice))
    {
        voiceAttachment_ = std::make_unique<juce::ParameterAttachment>(
            *param,
            [this](float newValue) { handleVoiceParamChanged(newValue); });
        voiceAttachment_->sendInitialUpdate();
    }
}

void VoiceMatrixBank::handleVoiceParamChanged(float newDenormalisedValue) noexcept
{
    const int idx = std::clamp(
        static_cast<int>(std::lround(newDenormalisedValue)),
        0,
        static_cast<int>(dsp::kNumVoices) - 1);
    const auto nextVoice = static_cast<dsp::VoiceId>(idx);
    if (activeVoice_ != nextVoice)
    {
        activeVoice_ = nextVoice;
        repaint();
    }
}

void VoiceMatrixBank::resized()
{
    const auto area = getLocalBounds();
    const int roughCell = std::min(area.getWidth() / kColumns, area.getHeight() / kRows);
    bezelPad_ = std::clamp(static_cast<int>(std::lround(roughCell * 0.032)), 2, 3);

    const int availW = std::max(kColumns, area.getWidth() - 2 * bezelPad_);
    const int availH = std::max(kRows, area.getHeight() - 2 * bezelPad_);
    cellSize_ = std::max(8, std::min(availW / kColumns, availH / kRows));

    const int bankW = cellSize_ * kColumns;
    const int bankH = cellSize_ * kRows;
    const int x0 = area.getX() + (area.getWidth() - bankW) / 2;
    const int y0 = area.getY() + (area.getHeight() - bankH) / 2;
    matrixBounds_ = juce::Rectangle<int>(x0, y0, bankW, bankH);
}

juce::Rectangle<int> VoiceMatrixBank::slotBounds(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= static_cast<int>(kButtonCount) || cellSize_ <= 0)
    {
        return {};
    }
    const int row = slotIndex / kColumns;
    const int col = slotIndex % kColumns;
    return juce::Rectangle<int>(
        matrixBounds_.getX() + col * cellSize_,
        matrixBounds_.getY() + row * cellSize_,
        cellSize_,
        cellSize_);
}

int VoiceMatrixBank::hitTestSlot(juce::Point<int> pos) const noexcept
{
    if (!matrixBounds_.contains(pos) || cellSize_ <= 0)
    {
        return -1;
    }
    const int col = std::clamp((pos.x - matrixBounds_.getX()) / cellSize_, 0, kColumns - 1);
    const int row = std::clamp((pos.y - matrixBounds_.getY()) / cellSize_, 0, kRows - 1);
    return row * kColumns + col;
}

void VoiceMatrixBank::mouseMove(const juce::MouseEvent& e)
{
    const int slot = hitTestSlot(e.getPosition());
    if (slot != hoveredSlot_)
    {
        hoveredSlot_ = slot;
        repaint();
    }
}

void VoiceMatrixBank::mouseExit(const juce::MouseEvent&)
{
    if (hoveredSlot_ != -1)
    {
        hoveredSlot_ = -1;
        repaint();
    }
}

void VoiceMatrixBank::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    const int slot = hitTestSlot(e.getPosition());
    if (slot < 0 || slot >= static_cast<int>(kButtonCount))
    {
        return;
    }

    pressedSlot_ = slot;
    const auto voiceId = kSpecs[static_cast<std::size_t>(slot)].voiceId;
    if (voiceAttachment_ != nullptr)
    {
        voiceAttachment_->setValueAsCompleteGesture(static_cast<float>(voiceId));
    }
    else
    {
        activeVoice_ = voiceId;
    }
    repaint();
}

void VoiceMatrixBank::mouseUp(const juce::MouseEvent&)
{
    if (pressedSlot_ != -1)
    {
        pressedSlot_ = -1;
        repaint();
    }
}

void VoiceMatrixBank::paint(juce::Graphics& g)
{
    if (matrixBounds_.isEmpty() || cellSize_ <= 0)
    {
        return;
    }

    const float pad = static_cast<float>(bezelPad_);
    const auto cutoutRect = matrixBounds_.toFloat().expanded(pad, pad);
    const float cutoutRadius = std::clamp(static_cast<float>(cellSize_) * 0.080f + pad, 4.0f, 8.0f);

    // Subtle warm bottom-lip panel chamfer catchlight
    g.setColour(theme::cutoutChamferHighlight());
    g.drawRoundedRectangle(cutoutRect.translated(0.0f, 1.0f), cutoutRadius, 1.0f);

    // Slim natural routed wood-panel opening (2-3 px rim)
    g.setColour(juce::Colour(0xFF120502));
    g.fillRoundedRectangle(cutoutRect, cutoutRadius);

    // Tight inner top/left shadow of the wood cutout
    g.setColour(juce::Colour(0xD8050100));
    g.drawRoundedRectangle(cutoutRect.reduced(0.4f), std::max(2.0f, cutoutRadius - 0.4f), 1.0f);

    // Draw all 16 uniform 1:1 square pillowed caps
    int activeSlot = -1;
    for (int i = 0; i < static_cast<int>(kButtonCount); ++i)
    {
        const auto& spec = kSpecs[static_cast<std::size_t>(i)];
        const bool isOn = (spec.voiceId == activeVoice_);
        if (isOn)
        {
            activeSlot = i;
        }
        paintButtonCap(
            g,
            i,
            spec,
            slotBounds(i),
            isOn,
            i == hoveredSlot_,
            i == pressedSlot_);
    }

    if (activeSlot >= 0)
    {
        const auto& activeSpec = kSpecs[static_cast<std::size_t>(activeSlot)];
        const auto pal = paletteFor(activeSpec.color);
        const auto activeRect = slotBounds(activeSlot).toFloat();
        const float haloExpand = std::max(4.0f, static_cast<float>(cellSize_) * 0.09f);
        const auto glowRect = activeRect.expanded(haloExpand);
        juce::ColourGradient halo(
            pal.onGlow.withAlpha(0.36f),
            glowRect.getCentreX(),
            glowRect.getCentreY(),
            juce::Colours::transparentBlack,
            glowRect.getX(),
            glowRect.getY(),
            true);
        g.setGradientFill(halo);
        g.fillRoundedRectangle(glowRect, 6.0f);
    }
}

void VoiceMatrixBank::paintButtonCap(juce::Graphics& g,
                                     int slotIndex,
                                     const ButtonSpec& spec,
                                     juce::Rectangle<int> bounds,
                                     bool isOn,
                                     bool isHovered,
                                     bool isPressed) const
{
    (void)slotIndex;
    const auto pal = paletteFor(spec.color);
    const float cell = static_cast<float>(bounds.getWidth());

    // Exact 2.0 px clearance between adjacent caps
    const float gapHalf = 1.0f;
    const float pressInset = isPressed ? std::clamp(cell * 0.012f, 0.8f, 1.4f) : 0.0f;
    const auto capRect = bounds.toFloat().reduced(gapHalf + pressInset);

    // Subtle 4-corner rounding + 4-edge pillowed bevel width
    const float radius = std::clamp(cell * 0.080f, 3.0f, 6.5f);
    const float bevelW = std::clamp(cell * 0.110f, 4.5f, 9.0f);

    // Subtle soft contact shadow into the dark slot recess when not pressed
    if (!isPressed)
    {
        g.setColour(juce::Colour(0x70050100));
        g.fillRoundedRectangle(capRect.translated(0.0f, 1.0f), radius);
    }

    juce::Path capPath;
    capPath.addRoundedRectangle(capRect, radius);

    // 1. Base acrylic fill + 4-edge pillowed rounding shading (clipped cleanly to capPath)
    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(capPath);

        if (isOn)
        {
            const float cx = capRect.getCentreX();
            const float cy = capRect.getCentreY();
            juce::ColourGradient bulbGrad(
                pal.onCore, cx, cy,
                pal.onRim, capRect.getX(), capRect.getBottom(),
                true);
            if (spec.color == CapColor::Red)
            {
                bulbGrad.addColour(0.35, juce::Colour(0xFFFF6E2A));
                bulbGrad.addColour(0.70, pal.onMid);
            }
            else if (spec.color == CapColor::White)
            {
                bulbGrad.addColour(0.45, pal.onMid);
            }
            else
            {
                bulbGrad.addColour(0.40, juce::Colour(0xFFFFE45A));
                bulbGrad.addColour(0.72, pal.onMid);
            }
            g.setGradientFill(bulbGrad);
            g.fillRect(capRect);
        }
        else
        {
            juce::Colour topCol = pal.offTop;
            juce::Colour botCol = pal.offBot;
            if (isHovered)
            {
                topCol = topCol.brighter(0.10f);
                botCol = botCol.brighter(0.08f);
            }
            juce::ColourGradient faceGrad(
                topCol, capRect.getTopLeft(),
                botCol, capRect.getBottomLeft(),
                false);
            g.setGradientFill(faceGrad);
            g.fillRect(capRect);
        }

        // Top edge pillowed curve (bright upper highlight roll-in)
        {
            const float topAlpha = isPressed ? 0.14f : (isOn ? 0.36f : 0.25f);
            juce::ColourGradient topEdgeGrad(
                juce::Colours::white.withAlpha(topAlpha), capRect.getX(), capRect.getY(),
                juce::Colours::transparentWhite, capRect.getX(), capRect.getY() + bevelW,
                false);
            g.setGradientFill(topEdgeGrad);
            g.fillRect(capRect.withHeight(bevelW));
        }

        // Bottom edge pillowed curve (translucent shaded roll-off)
        {
            const float botAlpha = isOn ? 0.18f : 0.30f;
            juce::ColourGradient botEdgeGrad(
                juce::Colours::transparentBlack, capRect.getX(), capRect.getBottom() - bevelW,
                juce::Colours::black.withAlpha(botAlpha), capRect.getX(), capRect.getBottom(),
                false);
            g.setGradientFill(botEdgeGrad);
            g.fillRect(capRect.withTop(capRect.getBottom() - bevelW));
        }

        // Left edge pillowed curve (soft side catchlight + tiny outer lip roll-off)
        {
            const float leftW = bevelW * 0.85f;
            const float leftAlpha = isPressed ? 0.08f : (isOn ? 0.20f : 0.16f);
            juce::ColourGradient leftEdgeGrad(
                juce::Colours::white.withAlpha(leftAlpha), capRect.getX(), capRect.getY(),
                juce::Colours::transparentWhite, capRect.getX() + leftW, capRect.getY(),
                false);
            g.setGradientFill(leftEdgeGrad);
            g.fillRect(capRect.withWidth(leftW));
        }

        // Right edge pillowed curve (translucent side roll-off shadow)
        {
            const float rightW = bevelW * 0.85f;
            const float rightAlpha = isOn ? 0.15f : 0.25f;
            juce::ColourGradient rightEdgeGrad(
                juce::Colours::transparentBlack, capRect.getRight() - rightW, capRect.getY(),
                juce::Colours::black.withAlpha(rightAlpha), capRect.getRight(), capRect.getY(),
                false);
            g.setGradientFill(rightEdgeGrad);
            g.fillRect(capRect.withLeft(capRect.getRight() - rightW));
        }

        // Subtle inner pillow dome rim highlight
        const auto domeRect = capRect.reduced(bevelW * 0.40f);
        const float domeRadius = std::max(2.0f, radius - bevelW * 0.32f);
        g.setColour(juce::Colours::white.withAlpha(isPressed ? 0.10f : (isOn ? 0.28f : 0.16f)));
        g.drawRoundedRectangle(domeRect, domeRadius, 0.9f);

        // Press-in shadow along top/left only while mouse/finger is pressed
        if (isPressed)
        {
            g.setColour(juce::Colour(0x55000000));
            g.drawRoundedRectangle(capRect.reduced(0.6f), std::max(2.0f, radius - 0.6f), 1.6f);
        }
    }

    // Crisp outer molded acrylic edge
    g.setColour(juce::Colour(isOn ? 0x88220802 : 0x990C0402));
    g.drawRoundedRectangle(capRect, radius, 0.85f);

    // 2. Legend typography (crisp, balanced, zero clipping across all sizes)
    const juce::String fullText(spec.label);
    juce::StringArray lines;
    lines.addLines(fullText);
    const int lineCount = std::max(1, lines.size());

    const auto textBox = capRect.reduced(cell * 0.09f, cell * 0.09f);
    float fontHeight = cell * (lineCount == 1 ? 0.162f : 0.146f);

    juce::Font font(juce::FontOptions(fontHeight, juce::Font::bold));
    font = font.withHorizontalScale(0.92f);

    float maxLineW = 0.0f;
    juce::GlyphArrangement gaMeasure;
    for (const auto& ln : lines)
    {
        gaMeasure.clear();
        gaMeasure.addLineOfText(font, ln, 0.0f, 0.0f);
        maxLineW = std::max(maxLineW, gaMeasure.getBoundingBox(0, -1, true).getWidth());
    }
    if (maxLineW > textBox.getWidth() && maxLineW > 1.0f)
    {
        fontHeight *= (textBox.getWidth() / maxLineW) * 0.96f;
        font = juce::Font(juce::FontOptions(fontHeight, juce::Font::bold)).withHorizontalScale(0.90f);
    }

    g.setFont(font);
    const float lineStep = fontHeight * 1.06f;
    const float totalTextH = static_cast<float>(lineCount) * lineStep;
    const float startY = textBox.getCentreY() - 0.5f * totalTextH;

    for (int li = 0; li < lineCount; ++li)
    {
        const auto lineRect = juce::Rectangle<float>(
            textBox.getX(),
            startY + static_cast<float>(li) * lineStep,
            textBox.getWidth(),
            lineStep);

        if (pal.darkTextHalo)
        {
            g.setColour(juce::Colour(isOn ? 0xBB4A0602 : 0x55280302));
            g.drawText(lines[li], lineRect.translated(0.0f, 0.8f), juce::Justification::centred, false);
        }

        g.setColour(isOn ? pal.textOn : pal.textOff);
        g.drawText(lines[li], lineRect, juce::Justification::centred, false);
    }
}

} // namespace dx900::synth::ui
