#include "ui/EffectSwitchBank.hpp"
#include "ui/DX900Theme.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::ui
{

namespace
{

struct SwitchPalette
{
    juce::Colour topHi;
    juce::Colour topLo;
    juce::Colour skirtHi;
    juce::Colour skirtLo;
    juce::Colour ridge;
    juce::Colour text;
};

SwitchPalette paletteFor(EffectSwitchBank::SwitchColor color, bool isOn) noexcept
{
    switch (color)
    {
        case EffectSwitchBank::SwitchColor::White:
        {
            SwitchPalette p{
                juce::Colour(0xFFEBE5D8),
                juce::Colour(0xFFD6CEBE),
                juce::Colour(0xFFB7AE9B),
                juce::Colour(0xFF908877),
                juce::Colour(0xFFFCF8F2),
                juce::Colour(0xFF1A1715)
            };
            if (isOn)
            {
                p.topHi = p.topHi.darker(0.08f);
                p.topLo = p.topLo.darker(0.10f);
                p.skirtHi = p.skirtHi.darker(0.10f);
                p.skirtLo = p.skirtLo.darker(0.12f);
                p.ridge = p.ridge.darker(0.10f);
            }
            return p;
        }
        case EffectSwitchBank::SwitchColor::Black:
        {
            SwitchPalette p{
                juce::Colour(0xFF2D2A29),
                juce::Colour(0xFF1B1918),
                juce::Colour(0xFF161413),
                juce::Colour(0xFF0A0909),
                juce::Colour(0xFF635D58),
                juce::Colour(0xFFF3EDE2)
            };
            if (isOn)
            {
                p.topHi = p.topHi.darker(0.18f);
                p.topLo = p.topLo.darker(0.18f);
                p.skirtHi = p.skirtHi.darker(0.16f);
                p.skirtLo = p.skirtLo.darker(0.16f);
                p.ridge = juce::Colour(0xFF4B4642);
            }
            return p;
        }
        case EffectSwitchBank::SwitchColor::Green:
        {
            SwitchPalette p{
                juce::Colour(0xFF1E974D),
                juce::Colour(0xFF137338),
                juce::Colour(0xFF0E5A2B),
                juce::Colour(0xFF093D1C),
                juce::Colour(0xFF4FD07D),
                juce::Colour(0xFFF5F1E8)
            };
            if (isOn)
            {
                p.topHi = p.topHi.darker(0.10f);
                p.topLo = p.topLo.darker(0.11f);
                p.skirtHi = p.skirtHi.darker(0.12f);
                p.skirtLo = p.skirtLo.darker(0.14f);
                p.ridge = p.ridge.darker(0.12f);
            }
            return p;
        }
    }
    return {};
}

} // namespace

int EffectSwitchBank::bezelPadForCell(int cellSize) noexcept
{
    return std::clamp(static_cast<int>(std::lround(static_cast<double>(cellSize) * 0.032)), 2, 3);
}

int EffectSwitchBank::skirtHeightForCell(int cellSize) noexcept
{
    return std::max(6, static_cast<int>(std::lround(static_cast<double>(cellSize) * kSkirtOffRatio)));
}

EffectSwitchBank::EffectSwitchBank(juce::AudioProcessorValueTreeState& apvts,
                                   std::vector<SwitchSpec> specs)
    : apvts_(apvts)
{
    setInterceptsMouseClicks(true, false);
    items_.reserve(specs.size());

    for (std::size_t i = 0; i < specs.size(); ++i)
    {
        SwitchItem item;
        item.spec = specs[i];
        items_.push_back(std::move(item));
    }

    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        if (auto* param = apvts_.getParameter(items_[i].spec.paramId))
        {
            items_[i].attachment = std::make_unique<juce::ParameterAttachment>(
                *param,
                [this, i](float newValue)
                {
                    const bool next = (newValue >= 0.5f);
                    if (items_[i].isOn != next)
                    {
                        items_[i].isOn = next;
                        repaint();
                    }
                });
            items_[i].attachment->sendInitialUpdate();
        }
    }
}

bool EffectSwitchBank::isSwitchOn(int index) const noexcept
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
    {
        return false;
    }
    return items_[static_cast<std::size_t>(index)].isOn;
}

void EffectSwitchBank::resized()
{
    const int count = std::max(1, static_cast<int>(items_.size()));
    const auto area = getLocalBounds();
    const int roughCell = std::min(
        area.getWidth() / count,
        static_cast<int>(std::floor(static_cast<double>(area.getHeight()) / (1.0 + kSkirtOffRatio))));
    bezelPad_ = bezelPadForCell(std::max(8, roughCell));

    const int availW = std::max(count, area.getWidth() - 2 * bezelPad_);
    const int availH = std::max(10, area.getHeight() - 2 * bezelPad_);

    cellSize_ = std::max(
        8,
        std::min(
            availW / count,
            static_cast<int>(std::floor(static_cast<double>(availH) / (1.0 + kSkirtOffRatio)))));
    skirtOffH_ = skirtHeightForCell(cellSize_);

    const int rowW = cellSize_ * count;
    const int rowH = cellSize_ + skirtOffH_;
    const int x0 = area.getX() + (area.getWidth() - rowW) / 2;
    const int yTop = area.getY() + (area.getHeight() - rowH) / 2;
    const int yBase = yTop + skirtOffH_;
    rowBounds_ = juce::Rectangle<int>(x0, yBase, rowW, cellSize_);
}

juce::Rectangle<int> EffectSwitchBank::slotBounds(int index) const noexcept
{
    if (index < 0 || index >= static_cast<int>(items_.size()) || cellSize_ <= 0)
    {
        return {};
    }
    return juce::Rectangle<int>(
        rowBounds_.getX() + index * cellSize_,
        rowBounds_.getY() - skirtOffH_,
        cellSize_,
        cellSize_ + skirtOffH_);
}

int EffectSwitchBank::hitTestSlot(juce::Point<int> pos) const noexcept
{
    if (rowBounds_.isEmpty() || cellSize_ <= 0 || items_.empty())
    {
        return -1;
    }
    const auto hitRect = rowBounds_.withTop(rowBounds_.getY() - skirtOffH_);
    if (!hitRect.contains(pos))
    {
        return -1;
    }
    return std::clamp((pos.x - rowBounds_.getX()) / cellSize_, 0, static_cast<int>(items_.size()) - 1);
}

void EffectSwitchBank::mouseMove(const juce::MouseEvent& e)
{
    const int slot = hitTestSlot(e.getPosition());
    if (slot != hoveredSlot_)
    {
        hoveredSlot_ = slot;
        repaint();
    }
}

void EffectSwitchBank::mouseExit(const juce::MouseEvent&)
{
    if (hoveredSlot_ != -1)
    {
        hoveredSlot_ = -1;
        repaint();
    }
}

void EffectSwitchBank::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    const int slot = hitTestSlot(e.getPosition());
    if (slot < 0 || slot >= static_cast<int>(items_.size()))
    {
        return;
    }

    pressedSlot_ = slot;
    auto& item = items_[static_cast<std::size_t>(slot)];
    const bool nextOn = !item.isOn;
    if (item.attachment != nullptr)
    {
        item.attachment->setValueAsCompleteGesture(nextOn ? 1.0f : 0.0f);
    }
    else
    {
        item.isOn = nextOn;
    }
    repaint();
}

void EffectSwitchBank::mouseUp(const juce::MouseEvent&)
{
    if (pressedSlot_ != -1)
    {
        pressedSlot_ = -1;
        repaint();
    }
}

void EffectSwitchBank::paint(juce::Graphics& g)
{
    if (rowBounds_.isEmpty() || cellSize_ <= 0)
    {
        return;
    }

    const float pad = static_cast<float>(bezelPad_);
    const auto cutoutRect = rowBounds_.toFloat().expanded(pad, pad);
    const float cutoutRadius = std::clamp(static_cast<float>(cellSize_) * 0.080f + pad, 4.0f, 8.0f);

    // Subtle warm bottom-lip panel chamfer catchlight
    g.setColour(theme::cutoutChamferHighlight());
    g.drawRoundedRectangle(cutoutRect.translated(0.0f, 1.0f), cutoutRadius, 1.0f);

    // Slim natural routed wood-panel opening (2-3 px rim)
    g.setColour(juce::Colour(0xFF100502));
    g.fillRoundedRectangle(cutoutRect, cutoutRadius);

    // Tight inner top/left shadow
    g.setColour(juce::Colour(0xD8040100));
    g.drawRoundedRectangle(cutoutRect.reduced(0.4f), std::max(2.0f, cutoutRadius - 0.4f), 1.0f);

    // Draw tall (OFF) switches and depressed (ON) switches
    for (int i = 0; i < static_cast<int>(items_.size()); ++i)
    {
        paintSwitchCap(
            g,
            i,
            items_[static_cast<std::size_t>(i)],
            slotBounds(i),
            i == hoveredSlot_,
            i == pressedSlot_);
    }
}

void EffectSwitchBank::paintSwitchCap(juce::Graphics& g,
                                      int index,
                                      const SwitchItem& item,
                                      juce::Rectangle<int> bounds,
                                      bool isHovered,
                                      bool isPressed) const
{
    const float cell = static_cast<float>(bounds.getWidth());
    const float gapHalf = 1.0f; // Exact 2.0 px clearance matching VoiceMatrixBank
    const float radius = std::clamp(cell * 0.080f, 3.0f, 6.5f);
    const float bevelW = std::clamp(cell * 0.105f, 4.0f, 8.5f);

    const float protrudeOff = static_cast<float>(skirtOffH_);
    const float latchTravel = static_cast<float>(cell * kLatchTravelRatio);
    const float pressExtra = static_cast<float>(cell * kPressExtraRatio);
    const float protrude = std::max(
        4.0f,
        (item.isOn ? (protrudeOff - latchTravel) : protrudeOff) - (isPressed ? pressExtra : 0.0f));

    const auto slotRect = bounds.toFloat().reduced(gapHalf, 0.0f);
    const auto topFace = juce::Rectangle<float>(
        slotRect.getX(),
        static_cast<float>(rowBounds_.getY()) - protrude,
        slotRect.getWidth(),
        cell - 1.0f);

    const float skirtBottom = static_cast<float>(rowBounds_.getBottom()) - 0.5f;
    const float skirtTop = topFace.getBottom() - std::min(radius * 1.15f, cell * 0.10f);
    const auto frontSkirt = juce::Rectangle<float>(
        slotRect.getX(),
        skirtTop,
        slotRect.getWidth(),
        std::max(4.0f, skirtBottom - skirtTop));

    const auto pal = paletteFor(item.spec.color, item.isOn);

    // Subtle soft ambient shadow onto the woodgrain behind the protruding top edge above cutout
    {
        const float cutoutTopY = static_cast<float>(rowBounds_.getY() - bezelPad_);
        if (topFace.getY() < cutoutTopY)
        {
            const auto shadowRect = juce::Rectangle<float>(
                topFace.getX() - 1.0f,
                topFace.getY() - 1.2f,
                topFace.getWidth() + 2.0f,
                cutoutTopY - topFace.getY() + 2.0f);
            g.setColour(juce::Colour(item.isOn ? 0x36060201 : 0x52060201));
            g.fillRoundedRectangle(shadowRect, radius);
        }
    }

    // 1. Front vertical side face (always visible; shorter when latched ON, taller when OFF)
    {
        juce::Colour sHi = pal.skirtHi;
        juce::Colour sLo = pal.skirtLo;
        if (isHovered && !item.isOn)
        {
            sHi = sHi.brighter(0.08f);
        }

        juce::Path skirtPath;
        skirtPath.addRoundedRectangle(frontSkirt, radius);
        juce::Graphics::ScopedSaveState clipSkirt(g);
        g.reduceClipRegion(skirtPath);

        juce::ColourGradient skirtGrad(
            sHi, frontSkirt.getTopLeft(),
            sLo, frontSkirt.getBottomLeft(),
            false);
        g.setGradientFill(skirtGrad);
        g.fillRect(frontSkirt);

        // Subtle side shading on the extruded front apron
        juce::ColourGradient sideShade(
            juce::Colours::white.withAlpha(0.10f), frontSkirt.getX(), frontSkirt.getY(),
            juce::Colours::black.withAlpha(0.22f), frontSkirt.getRight(), frontSkirt.getY(),
            false);
        g.setGradientFill(sideShade);
        g.fillRect(frontSkirt);

        g.setColour(juce::Colours::white.withAlpha(item.isOn ? 0.08f : 0.14f));
        g.drawRoundedRectangle(frontSkirt.reduced(0.4f), std::max(1.5f, radius - 0.4f), 0.75f);
    }

    // 2. Square top face with 4-edge pillowed rounding (identical visual DNA to VoiceMatrixBank)
    {
        juce::Path topPath;
        topPath.addRoundedRectangle(topFace, radius);
        juce::Graphics::ScopedSaveState clipTop(g);
        g.reduceClipRegion(topPath);

        juce::Colour tHi = pal.topHi;
        juce::Colour tLo = pal.topLo;
        if (isHovered)
        {
            tHi = tHi.brighter(0.07f);
            tLo = tLo.brighter(0.06f);
        }

        juce::ColourGradient faceGrad(
            tHi, topFace.getTopLeft(),
            tLo, topFace.getBottomLeft(),
            false);
        g.setGradientFill(faceGrad);
        g.fillRect(topFace);

        // Top edge pillow highlight
        {
            const float topAlpha = item.isOn ? 0.14f : 0.28f;
            juce::ColourGradient topEdge(
                juce::Colours::white.withAlpha(topAlpha), topFace.getX(), topFace.getY(),
                juce::Colours::transparentWhite, topFace.getX(), topFace.getY() + bevelW,
                false);
            g.setGradientFill(topEdge);
            g.fillRect(topFace.withHeight(bevelW));
        }

        // Bottom edge pillow roll-off
        {
            const float botAlpha = item.isOn ? 0.24f : 0.28f;
            juce::ColourGradient botEdge(
                juce::Colours::transparentBlack, topFace.getX(), topFace.getBottom() - bevelW,
                juce::Colours::black.withAlpha(botAlpha), topFace.getX(), topFace.getBottom(),
                false);
            g.setGradientFill(botEdge);
            g.fillRect(topFace.withTop(topFace.getBottom() - bevelW));
        }

        // Left & right edge pillow shading
        {
            const float sideW = bevelW * 0.85f;
            juce::ColourGradient leftEdge(
                juce::Colours::white.withAlpha(item.isOn ? 0.10f : 0.16f), topFace.getX(), topFace.getY(),
                juce::Colours::transparentWhite, topFace.getX() + sideW, topFace.getY(),
                false);
            g.setGradientFill(leftEdge);
            g.fillRect(topFace.withWidth(sideW));

            juce::ColourGradient rightEdge(
                juce::Colours::transparentBlack, topFace.getRight() - sideW, topFace.getY(),
                juce::Colours::black.withAlpha(0.24f), topFace.getRight(), topFace.getY(),
                false);
            g.setGradientFill(rightEdge);
            g.fillRect(topFace.withLeft(topFace.getRight() - sideW));
        }

        // Inner pillow dome highlight
        const auto domeRect = topFace.reduced(bevelW * 0.40f);
        const float domeRadius = std::max(1.5f, radius - bevelW * 0.32f);
        g.setColour(juce::Colours::white.withAlpha(item.isOn ? 0.11f : 0.18f));
        g.drawRoundedRectangle(domeRect, domeRadius, 0.85f);

        // Side-wall cast shadow from taller (OFF) neighbors when latched ON
        if (item.isOn)
        {
            const float sideShadowW = std::max(3.0f, cell * 0.06f);
            if (index > 0 && !items_[static_cast<std::size_t>(index - 1)].isOn)
            {
                juce::ColourGradient leftAO(
                    juce::Colour(0x66000000), topFace.getX(), topFace.getY(),
                    juce::Colours::transparentBlack, topFace.getX() + sideShadowW, topFace.getY(),
                    false);
                g.setGradientFill(leftAO);
                g.fillRect(topFace.withWidth(sideShadowW));
            }
            if (index + 1 < static_cast<int>(items_.size()) && !items_[static_cast<std::size_t>(index + 1)].isOn)
            {
                juce::ColourGradient rightAO(
                    juce::Colours::transparentBlack, topFace.getRight() - sideShadowW, topFace.getY(),
                    juce::Colour(0x66000000), topFace.getRight(), topFace.getY(),
                    false);
                g.setGradientFill(rightAO);
                g.fillRect(topFace.withLeft(topFace.getRight() - sideShadowW));
            }
        }
    }

    // Crisp specular ridge separating top face from extruded front side face
    {
        const float ridgeY = topFace.getBottom() - 0.7f;
        g.setColour(pal.ridge.withAlpha(item.isOn ? 0.65f : 0.85f));
        g.drawLine(
            topFace.getX() + radius * 0.55f,
            ridgeY,
            topFace.getRight() - radius * 0.55f,
            ridgeY,
            std::clamp(cell * 0.022f, 1.0f, 1.7f));
    }

    // Outer molded border
    g.setColour(juce::Colour(0xAA080302));
    g.drawRoundedRectangle(topFace, radius, 0.85f);

    // 3. Legend text (bold uppercase sans-serif)
    const juce::String label(item.spec.label);
    const auto textBox = topFace.reduced(cell * 0.08f, cell * 0.08f);
    float fontHeight = cell * 0.165f;
    juce::Font font(juce::FontOptions(fontHeight, juce::Font::bold));
    font = font.withHorizontalScale(0.90f);

    juce::GlyphArrangement ga;
    ga.addLineOfText(font, label, 0.0f, 0.0f);
    const float textW = ga.getBoundingBox(0, -1, true).getWidth();
    if (textW > textBox.getWidth() && textW > 1.0f)
    {
        fontHeight *= (textBox.getWidth() / textW) * 0.95f;
        font = juce::Font(juce::FontOptions(fontHeight, juce::Font::bold)).withHorizontalScale(0.88f);
    }

    g.setFont(font);
    g.setColour(pal.text);
    g.drawText(label, textBox, juce::Justification::centred, false);
}

} // namespace dx900::synth::ui
