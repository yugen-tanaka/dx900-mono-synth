#include "ui/UpperSynthControls.hpp"
#include "plugin/DX900MonoSynthParams.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dx900::synth::ui
{

// ============================================================================
// TransposeLeverSwitch
// ============================================================================

TransposeLeverSwitch::TransposeLeverSwitch(juce::AudioProcessorValueTreeState& apvts)
    : apvts_(apvts)
{
    setInterceptsMouseClicks(true, false);

    if (auto* param = apvts_.getParameter(plugin::param_ids::kTranspose))
    {
        attachment_ = std::make_unique<juce::ParameterAttachment>(
            *param,
            [this](float newValue)
            {
                const int next = std::clamp(static_cast<int>(std::lround(newValue)), 0, 2);
                if (positionIndex_ != next)
                {
                    positionIndex_ = next;
                    repaint();
                }
            });
        attachment_->sendInitialUpdate();
    }
}

void TransposeLeverSwitch::resized()
{
    const auto area = getLocalBounds().toFloat();
    const float h = area.getHeight();
    const float w = area.getWidth();

    const float labelH = std::clamp(h * 0.19f, 16.0f, 26.0f);
    const float topPad = std::clamp(h * 0.08f, 6.0f, 14.0f);
    const float slotAvailH = std::max(36.0f, h - labelH - topPad - 6.0f);
    const float slotH = std::clamp(slotAvailH * 0.84f, 34.0f, 92.0f);
    const float slotW = std::clamp(slotH * 0.27f, 10.0f, 24.0f);

    // Center the combined [slot + gap + DOWN label] assembly inside the column width
    const float detFontH = std::clamp(slotH * 0.165f, 8.5f, 13.5f);
    const float approxTextW = std::min(w * 0.45f, detFontH * 3.1f);
    const float gapW = std::clamp(slotW * 0.40f, 4.0f, 9.0f);
    const float totalGroupW = slotW + gapW + approxTextW;
    const float slotX = std::max(area.getX() + 3.0f, area.getCentreX() - totalGroupW * 0.50f);
    const float slotY = area.getY() + topPad + (slotAvailH - slotH) * 0.5f;
    slotBounds_ = juce::Rectangle<float>(slotX, slotY, slotW, slotH);
    labelBounds_ = juce::Rectangle<float>(area.getX() + 2.0f, area.getBottom() - labelH, std::max(4.0f, w - 4.0f), labelH);
}

void TransposeLeverSwitch::commitPosition(int newPos) noexcept
{
    const int clamped = std::clamp(newPos, 0, 2);
    if (clamped == positionIndex_)
    {
        return;
    }
    if (attachment_ != nullptr)
    {
        attachment_->setValueAsCompleteGesture(static_cast<float>(clamped));
    }
    else
    {
        positionIndex_ = clamped;
        repaint();
    }
}

void TransposeLeverSwitch::setPositionFromY(int y) noexcept
{
    if (slotBounds_.isEmpty())
    {
        return;
    }
    const float rel = (static_cast<float>(y) - slotBounds_.getY()) / slotBounds_.getHeight();
    if (rel < 0.36f)
    {
        commitPosition(2); // UP
    }
    else if (rel > 0.64f)
    {
        commitPosition(0); // DOWN
    }
    else
    {
        commitPosition(1); // N
    }
}

void TransposeLeverSwitch::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown())
    {
        setPositionFromY(e.y);
    }
}

void TransposeLeverSwitch::mouseDrag(const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown())
    {
        setPositionFromY(e.y);
    }
}

void TransposeLeverSwitch::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (std::abs(wheel.deltaY) > 0.01f)
    {
        commitPosition(positionIndex_ + (wheel.deltaY > 0.0f ? 1 : -1));
    }
}

void TransposeLeverSwitch::paint(juce::Graphics& g)
{
    if (slotBounds_.isEmpty())
    {
        return;
    }

    const float slotW = slotBounds_.getWidth();
    const float slotH = slotBounds_.getHeight();
    const float pillR = slotW * 0.5f;

    // 1. Recessed stadium slot with dark anodized rim
    g.setColour(juce::Colour(0xFF2D2B29));
    g.fillRoundedRectangle(slotBounds_.expanded(1.5f), pillR + 1.5f);
    g.setColour(juce::Colour(0xFF070706));
    g.fillRoundedRectangle(slotBounds_, pillR);
    g.setColour(juce::Colour(0xAA3F3B37));
    g.drawRoundedRectangle(slotBounds_.expanded(0.5f), pillR + 0.5f, 1.0f);

    // Subtle interior guide groove
    g.setColour(juce::Colour(0xFF131211));
    g.fillRoundedRectangle(slotBounds_.reduced(slotW * 0.25f, slotW * 0.22f), pillR * 0.5f);

    // 2. Right-side detent markings: UP, [N], DOWN
    const float detTopY = slotBounds_.getY() + slotH * 0.20f;
    const float detMidY = slotBounds_.getCentreY();
    const float detBotY = slotBounds_.getBottom() - slotH * 0.20f;

    const float textX = slotBounds_.getRight() + std::clamp(slotW * 0.40f, 4.0f, 9.0f);
    const float rightTextAvail = std::max(14.0f, static_cast<float>(getWidth()) - textX - 2.0f);
    float detFontH = std::clamp(slotH * 0.165f, 8.5f, 13.5f);
    juce::Font detFont(juce::FontOptions(detFontH, juce::Font::bold));
    detFont = detFont.withHorizontalScale(0.88f);
    juce::GlyphArrangement gaDown;
    gaDown.addLineOfText(detFont, "DOWN", 0.0f, 0.0f);
    const float downW = gaDown.getBoundingBox(0, -1, true).getWidth();
    if (downW > rightTextAvail && downW > 1.0f)
    {
        detFontH = std::max(6.5f, detFontH * (rightTextAvail / downW) * 0.94f);
        detFont = juce::Font(juce::FontOptions(detFontH, juce::Font::bold)).withHorizontalScale(0.84f);
    }
    g.setFont(detFont);

    const juce::Colour ivoryWhite(0xFFEFECE4);
    g.setColour(ivoryWhite);
    g.drawText("UP",
               juce::Rectangle<float>(textX, detTopY - detFontH * 0.7f, rightTextAvail, detFontH * 1.4f),
               juce::Justification::centredLeft,
               false);
    g.drawText("DOWN",
               juce::Rectangle<float>(textX, detBotY - detFontH * 0.7f, rightTextAvail, detFontH * 1.4f),
               juce::Justification::centredLeft,
               false);

    // Inverted [N] badge
    const float badgeSize = std::clamp(detFontH * 1.18f, 11.0f, 16.0f);
    const auto nBadge = juce::Rectangle<float>(textX, detMidY - badgeSize * 0.5f, badgeSize, badgeSize);
    g.setColour(ivoryWhite);
    g.fillRoundedRectangle(nBadge, 2.0f);
    g.setColour(juce::Colour(0xFF171615));
    g.drawText("N", nBadge, juce::Justification::centred, false);

    // 3. Brushed chrome cylindrical metal bat lever
    const float pivotX = slotBounds_.getCentreX();
    const float pivotY = detMidY;
    const float tipY = (positionIndex_ == 2) ? detTopY
                     : (positionIndex_ == 0) ? detBotY
                                             : detMidY;
    const float tipR = std::clamp(slotW * 0.36f, 4.5f, 8.5f);
    const float baseR = tipR * 0.80f;

    // Pivot bushing & shadow
    g.setColour(juce::Colour(0xFF1F1E1C));
    g.fillEllipse(pivotX - baseR * 1.15f, pivotY - baseR * 1.15f, baseR * 2.3f, baseR * 2.3f);

    // Lever shaft when angled UP or DOWN
    if (positionIndex_ != 1)
    {
        const float dir = (positionIndex_ == 2) ? -1.0f : 1.0f;
        // Drop shadow into slot
        g.setColour(juce::Colour(0xAA000000));
        g.drawLine(pivotX + 1.2f, pivotY + 2.0f, pivotX + 1.2f, tipY + 2.5f, tipR * 1.5f);

        juce::Path shaft;
        shaft.startNewSubPath(pivotX - baseR * 0.72f, pivotY);
        shaft.lineTo(pivotX + baseR * 0.72f, pivotY);
        shaft.lineTo(pivotX + tipR * 0.92f, tipY);
        shaft.lineTo(pivotX - tipR * 0.92f, tipY);
        shaft.closeSubPath();

        juce::ColourGradient shaftGrad(
            juce::Colour(0xFF6B6F74), pivotX - tipR, pivotY,
            juce::Colour(0xFFDADEE2), pivotX + tipR * 0.35f, pivotY + dir * 4.0f,
            false);
        shaftGrad.addColour(0.75, juce::Colour(0xFF56595E));
        g.setGradientFill(shaftGrad);
        g.fillPath(shaft);
    }
    else
    {
        // Neutral shadow under centered metal bat tip
        g.setColour(juce::Colour(0xBB000000));
        g.fillEllipse(pivotX - tipR * 0.95f, pivotY - tipR * 0.75f + 2.5f, tipR * 1.9f, tipR * 1.9f);
    }

    // Machined circular chrome tip end-cap
    const auto tipRect = juce::Rectangle<float>(
        pivotX - tipR,
        tipY - tipR,
        tipR * 2.0f,
        tipR * 2.0f);
    {
        juce::ColourGradient tipGrad(
            juce::Colour(0xFFFFFFFF),
            tipRect.getCentreX() - tipR * 0.32f,
            tipRect.getCentreY() - tipR * 0.32f,
            juce::Colour(0xFF7B8086),
            tipRect.getRight(),
            tipRect.getBottom(),
            true);
        tipGrad.addColour(0.45, juce::Colour(0xFFD1D5DA));
        g.setGradientFill(tipGrad);
        g.fillEllipse(tipRect);

        g.setColour(juce::Colour(0xAAFFFFFF));
        g.drawEllipse(tipRect.reduced(0.8f), 0.8f);
        g.setColour(juce::Colour(0xCC222426));
        g.drawEllipse(tipRect, 0.9f);
    }

    // 4. Bottom "TRANSPOSE" label (fit safely inside column width)
    float mainFontH = std::clamp(labelBounds_.getHeight() * 0.72f, 9.5f, 16.5f);
    juce::Font mainFont(juce::FontOptions(mainFontH, juce::Font::bold));
    mainFont = mainFont.withHorizontalScale(0.84f);
    juce::GlyphArrangement gaMain;
    gaMain.addLineOfText(mainFont, "TRANSPOSE", 0.0f, 0.0f);
    const float mainW = gaMain.getBoundingBox(0, -1, true).getWidth();
    if (mainW > labelBounds_.getWidth() - 2.0f && mainW > 1.0f)
    {
        mainFontH = std::max(7.5f, mainFontH * ((labelBounds_.getWidth() - 2.0f) / mainW) * 0.96f);
        mainFont = juce::Font(juce::FontOptions(mainFontH, juce::Font::bold)).withHorizontalScale(0.82f);
    }
    g.setFont(mainFont);
    g.setColour(ivoryWhite);
    g.drawText("TRANSPOSE", labelBounds_, juce::Justification::centred, false);
}

// ============================================================================
// VerticalFaderControl (Top = 0.0, Bottom = 1.0)
// ============================================================================

VerticalFaderControl::VerticalFaderControl(juce::AudioProcessorValueTreeState& apvts,
                                           const char* paramId,
                                           juce::String mainLabel,
                                           juce::String bottomRightSubLabel,
                                           juce::Colour grooveColour,
                                           float defaultValue)
    : apvts_(apvts),
      mainLabel_(std::move(mainLabel)),
      subLabel_(std::move(bottomRightSubLabel)),
      grooveColour_(grooveColour),
      defaultValue_(std::clamp(defaultValue, 0.0f, 1.0f)),
      value01_(defaultValue_)
{
    setInterceptsMouseClicks(true, false);

    if (auto* param = apvts_.getParameter(paramId))
    {
        attachment_ = std::make_unique<juce::ParameterAttachment>(
            *param,
            [this](float newValue)
            {
                const float clamped = std::clamp(newValue, 0.0f, 1.0f);
                if (std::abs(value01_ - clamped) > 1.0e-5f)
                {
                    value01_ = clamped;
                    repaint();
                }
            });
        attachment_->sendInitialUpdate();
    }
}

void VerticalFaderControl::resized()
{
    const auto area = getLocalBounds().toFloat();
    const float h = area.getHeight();
    const float w = area.getWidth();

    const float labelH = std::clamp(h * 0.19f, 16.0f, 26.0f);
    const float subReserve = std::clamp(h * 0.08f, 8.0f, 14.0f);
    const float topPad = std::clamp(h * 0.07f, 6.0f, 12.0f);

    const float trackH = std::max(38.0f, h - labelH - subReserve - topPad - 4.0f);
    const float slotW = std::clamp(trackH * 0.085f, 6.0f, 10.0f);

    trackBounds_ = juce::Rectangle<float>(
        area.getCentreX() - slotW * 0.5f,
        area.getY() + topPad,
        slotW,
        trackH);
    mainLabelBounds_ = juce::Rectangle<float>(area.getX(), area.getBottom() - labelH, w, labelH);
}

float VerticalFaderControl::yToValue01(float y) const noexcept
{
    const float knobH = std::clamp(trackBounds_.getHeight() * 0.20f, 14.0f, 22.0f);
    const float travelTop = trackBounds_.getY() + knobH * 0.52f;
    const float travelBot = trackBounds_.getBottom() - knobH * 0.52f;
    const float span = std::max(1.0f, travelBot - travelTop);
    return std::clamp((y - travelTop) / span, 0.0f, 1.0f);
}

void VerticalFaderControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    isDragging_ = true;
    const float nextVal = yToValue01(static_cast<float>(e.y));
    if (attachment_ != nullptr)
    {
        attachment_->beginGesture();
        attachment_->setValueAsPartOfGesture(nextVal);
    }
    else
    {
        value01_ = nextVal;
        repaint();
    }
}

void VerticalFaderControl::mouseDrag(const juce::MouseEvent& e)
{
    if (!isDragging_)
    {
        return;
    }
    const float nextVal = yToValue01(static_cast<float>(e.y));
    if (attachment_ != nullptr)
    {
        attachment_->setValueAsPartOfGesture(nextVal);
    }
    else
    {
        value01_ = nextVal;
        repaint();
    }
}

void VerticalFaderControl::mouseUp(const juce::MouseEvent&)
{
    if (isDragging_)
    {
        isDragging_ = false;
        if (attachment_ != nullptr)
        {
            attachment_->endGesture();
        }
    }
}

void VerticalFaderControl::mouseDoubleClick(const juce::MouseEvent&)
{
    if (attachment_ != nullptr)
    {
        attachment_->setValueAsCompleteGesture(defaultValue_);
    }
    else
    {
        value01_ = defaultValue_;
        repaint();
    }
}

void VerticalFaderControl::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (std::abs(wheel.deltaY) > 1.0e-4f)
    {
        // Wheel down (negative deltaY) moves slider downward toward larger value (1.0)
        const float nextVal = std::clamp(value01_ - wheel.deltaY * 0.12f, 0.0f, 1.0f);
        if (attachment_ != nullptr)
        {
            attachment_->setValueAsCompleteGesture(nextVal);
        }
        else
        {
            value01_ = nextVal;
            repaint();
        }
    }
}

void VerticalFaderControl::paint(juce::Graphics& g)
{
    if (trackBounds_.isEmpty())
    {
        return;
    }

    const float trackH = trackBounds_.getHeight();
    const float cx = trackBounds_.getCentreX();
    const float slotW = trackBounds_.getWidth();

    const float knobH = std::clamp(trackH * 0.20f, 14.0f, 22.0f);
    const float knobW = std::clamp(trackH * 0.44f, 28.0f, 46.0f);
    const float travelTop = trackBounds_.getY() + knobH * 0.52f;
    const float travelBot = trackBounds_.getBottom() - knobH * 0.52f;
    const float travelSpan = std::max(1.0f, travelBot - travelTop);

    const juce::Colour ivoryWhite(0xFFEFECE4);

    // 1. Five graduated horizontal white scale ticks on both sides (thin at top -> thick at bottom)
    const float tickLen = std::clamp(knobW * 0.56f, 14.0f, 26.0f);
    const float tickGap = slotW * 0.72f;
    constexpr std::array<float, 5> kTickThickness = {1.15f, 1.75f, 2.40f, 3.15f, 4.00f};

    g.setColour(ivoryWhite);
    for (std::size_t i = 0; i < 5u; ++i)
    {
        const float t = static_cast<float>(i) * 0.25f;
        const float ty = travelTop + t * travelSpan;
        const float th = kTickThickness[i];

        g.fillRect(cx - tickGap - tickLen, ty - th * 0.5f, tickLen, th);
        g.fillRect(cx + tickGap, ty - th * 0.5f, tickLen, th);
    }

    // Sub-label ("BRIGHT" / "LONG") nestled cleanly below bottom-right scale bar
    if (subLabel_.isNotEmpty())
    {
        const float subH = std::clamp(trackH * 0.105f, 8.5f, 11.5f);
        juce::Font subFont(juce::FontOptions(subH, juce::Font::bold));
        subFont = subFont.withHorizontalScale(0.86f);
        g.setFont(subFont);
        g.setColour(ivoryWhite);
        const float subY = travelBot + kTickThickness[4] * 0.5f + 2.0f;
        g.drawText(
            subLabel_,
            juce::Rectangle<float>(cx + tickGap * 0.5f, subY, tickLen + 14.0f, subH * 1.25f),
            juce::Justification::centredLeft,
            false);
    }

    // 2. Recessed black vertical slider slot
    g.setColour(juce::Colour(0xFF060605));
    g.fillRoundedRectangle(trackBounds_, slotW * 0.5f);
    g.setColour(juce::Colour(0x553C3936));
    g.drawRoundedRectangle(trackBounds_, slotW * 0.5f, 0.8f);

    // 3. 3D black molded rectangular fader cap with shallow color-coded center groove
    const float knobCY = travelTop + value01_ * travelSpan;
    const auto knobRect = juce::Rectangle<float>(
        cx - knobW * 0.5f,
        knobCY - knobH * 0.5f,
        knobW,
        knobH);
    const float capRadius = 2.4f;

    // Soft cast drop shadow below cap
    g.setColour(juce::Colour(0xB8000000));
    g.fillRoundedRectangle(knobRect.translated(0.0f, 3.0f), capRadius);

    // Matte black molded cap body
    {
        juce::ColourGradient capGrad(
            juce::Colour(0xFF282625), knobRect.getTopLeft(),
            juce::Colour(0xFF0E0D0D), knobRect.getBottomLeft(),
            false);
        capGrad.addColour(0.42, juce::Colour(0xFF1A1918));
        g.setGradientFill(capGrad);
        g.fillRoundedRectangle(knobRect, capRadius);

        // Top bevel specular highlight
        g.setColour(juce::Colour(0x38FFFFFF));
        g.drawLine(
            knobRect.getX() + 2.0f,
            knobRect.getY() + 1.0f,
            knobRect.getRight() - 2.0f,
            knobRect.getY() + 1.0f,
            1.0f);

        // Crisp outer molded edge
        g.setColour(juce::Colour(0xFF050505));
        g.drawRoundedRectangle(knobRect, capRadius, 0.9f);
    }

    // Shallow horizontal recessed color-coded center groove (Orange / Yellow / White)
    {
        const float grooveH = std::clamp(knobH * 0.19f, 2.6f, 3.6f);
        const auto grooveRect = juce::Rectangle<float>(
            knobRect.getX() + 1.5f,
            knobRect.getCentreY() - grooveH * 0.5f + knobH * 0.08f,
            knobRect.getWidth() - 3.0f,
            grooveH);

        // Upper groove shadow wall
        g.setColour(juce::Colour(0xCC040404));
        g.fillRect(grooveRect.withHeight(1.1f).translated(0.0f, -0.9f));

        // Color inlay inside groove
        g.setColour(grooveColour_);
        g.fillRoundedRectangle(grooveRect, 0.8f);

        // Subtle bright lower rim of groove
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.drawLine(
            grooveRect.getX() + 1.0f,
            grooveRect.getBottom() + 0.4f,
            grooveRect.getRight() - 1.0f,
            grooveRect.getBottom() + 0.4f,
            0.7f);
    }

    // 4. Bottom main label (fit cleanly without truncation across desktop & compact widths)
    float mainFontH = std::clamp(mainLabelBounds_.getHeight() * 0.72f, 9.5f, 16.5f);
    juce::Font mainFont(juce::FontOptions(mainFontH, juce::Font::bold));
    mainFont = mainFont.withHorizontalScale(0.84f);
    juce::GlyphArrangement gaMain;
    gaMain.addLineOfText(mainFont, mainLabel_, 0.0f, 0.0f);
    const float mainW = gaMain.getBoundingBox(0, -1, true).getWidth();
    const float availW = std::max(4.0f, mainLabelBounds_.getWidth() - 4.0f);
    if (mainW > availW && mainW > 1.0f)
    {
        mainFontH = std::max(7.5f, mainFontH * (availW / mainW) * 0.96f);
        mainFont = juce::Font(juce::FontOptions(mainFontH, juce::Font::bold)).withHorizontalScale(0.82f);
    }
    g.setFont(mainFont);
    g.setColour(ivoryWhite);
    g.drawText(mainLabel_, mainLabelBounds_.reduced(2.0f, 0.0f), juce::Justification::centred, false);
}

// ============================================================================
// SoundEffectVoiceBank (2x2 Cobalt-Blue Illuminated SW-51 Pushbuttons)
// ============================================================================

SoundEffectVoiceBank::SoundEffectVoiceBank(juce::AudioProcessorValueTreeState& apvts)
{
    setInterceptsMouseClicks(true, false);

    slots_[0].paramId = plugin::param_ids::kSeWind;
    slots_[0].label = "WIND";
    slots_[1].paramId = plugin::param_ids::kSeWave;
    slots_[1].label = "WAVE";
    slots_[2].paramId = plugin::param_ids::kSeAstro;
    slots_[2].label = "ASTRO";
    slots_[3].paramId = plugin::param_ids::kSeThunder;
    slots_[3].label = "THUNDER";

    for (std::size_t i = 0; i < slots_.size(); ++i)
    {
        if (auto* param = apvts.getParameter(slots_[i].paramId))
        {
            slots_[i].attachment = std::make_unique<juce::ParameterAttachment>(
                *param,
                [this, i](float newValue)
                {
                    const bool next = (newValue >= 0.5f);
                    if (slots_[i].isOn != next)
                    {
                        slots_[i].isOn = next;
                        repaint();
                    }
                });
            slots_[i].attachment->sendInitialUpdate();
        }
    }
}

bool SoundEffectVoiceBank::isSlotOn(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= static_cast<int>(slots_.size()))
    {
        return false;
    }
    return slots_[static_cast<std::size_t>(slotIndex)].isOn;
}

void SoundEffectVoiceBank::resized()
{
    const auto area = getLocalBounds();
    if (area.isEmpty())
    {
        matrixBounds_ = {};
        return;
    }

    // Reserve top/bottom alignment matching the adjacent sliders' travel region & bottom label band
    const float h = static_cast<float>(area.getHeight());
    const float labelH = std::clamp(h * 0.19f, 16.0f, 26.0f);
    const float subReserve = std::clamp(h * 0.08f, 8.0f, 14.0f);
    const float topPad = std::clamp(h * 0.07f, 6.0f, 12.0f);
    const float trackH = std::max(38.0f, h - labelH - subReserve - topPad - 4.0f);

    bezelPad_ = std::clamp(static_cast<int>(std::lround(trackH * 0.035f)), 2, 3);
    const int availW = std::max(16, area.getWidth() - 2 * bezelPad_ - 4);
    const int availH = std::max(16, static_cast<int>(std::lround(trackH * 0.90f)) - 2 * bezelPad_);

    cellH_ = std::max(8, availH / 2);
    // Slightly wide rectangular acrylic cap (~1.18-1.32:1) so "THUNDER" stays crisp on 1 line even at compact widths
    const double maxAspect = (cellH_ < 24) ? 1.32 : 1.18;
    cellW_ = std::max(8, std::min(availW / 2, static_cast<int>(std::lround(static_cast<double>(cellH_) * maxAspect))));
    cellH_ = std::max(8, std::min(cellH_, static_cast<int>(std::lround(static_cast<double>(cellW_) / 1.05))));

    const int bankW = cellW_ * 2;
    const int bankH = cellH_ * 2;
    const int x0 = area.getX() + (area.getWidth() - bankW) / 2;
    const int y0 = area.getY() + static_cast<int>(std::lround(topPad + (trackH - static_cast<float>(bankH)) * 0.50f));
    matrixBounds_ = juce::Rectangle<int>(x0, y0, bankW, bankH);
}

juce::Rectangle<int> SoundEffectVoiceBank::slotBounds(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= 4 || cellW_ <= 0 || cellH_ <= 0)
    {
        return {};
    }
    const int row = slotIndex / 2;
    const int col = slotIndex % 2;
    return juce::Rectangle<int>(
        matrixBounds_.getX() + col * cellW_,
        matrixBounds_.getY() + row * cellH_,
        cellW_,
        cellH_);
}

int SoundEffectVoiceBank::hitTestSlot(juce::Point<int> pos) const noexcept
{
    if (!matrixBounds_.contains(pos) || cellW_ <= 0 || cellH_ <= 0)
    {
        return -1;
    }
    const int col = std::clamp((pos.x - matrixBounds_.getX()) / cellW_, 0, 1);
    const int row = std::clamp((pos.y - matrixBounds_.getY()) / cellH_, 0, 1);
    return row * 2 + col;
}

void SoundEffectVoiceBank::mouseMove(const juce::MouseEvent& e)
{
    const int slot = hitTestSlot(e.getPosition());
    if (slot != hoveredSlot_)
    {
        hoveredSlot_ = slot;
        repaint();
    }
}

void SoundEffectVoiceBank::mouseExit(const juce::MouseEvent&)
{
    if (hoveredSlot_ != -1)
    {
        hoveredSlot_ = -1;
        repaint();
    }
}

void SoundEffectVoiceBank::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    const int slot = hitTestSlot(e.getPosition());
    if (slot < 0 || slot >= 4)
    {
        return;
    }

    pressedSlot_ = slot;
    auto& st = slots_[static_cast<std::size_t>(slot)];
    const bool next = !st.isOn;
    if (st.attachment != nullptr)
    {
        st.attachment->setValueAsCompleteGesture(next ? 1.0f : 0.0f);
    }
    else
    {
        st.isOn = next;
    }
    repaint();
}

void SoundEffectVoiceBank::mouseUp(const juce::MouseEvent&)
{
    if (pressedSlot_ != -1)
    {
        pressedSlot_ = -1;
        repaint();
    }
}

void SoundEffectVoiceBank::paint(juce::Graphics& g)
{
    if (matrixBounds_.isEmpty() || cellW_ <= 0 || cellH_ <= 0)
    {
        return;
    }

    const float pad = static_cast<float>(bezelPad_);
    const auto cutoutRect = matrixBounds_.toFloat().expanded(pad, pad);
    const float cutoutRadius = std::clamp(static_cast<float>(cellH_) * 0.09f + pad, 3.5f, 7.0f);

    // Subtle chassis rim catchlight and recessed dark pocket
    g.setColour(juce::Colour(0x38FFFFFF));
    g.drawRoundedRectangle(cutoutRect.translated(0.0f, 0.8f), cutoutRadius, 0.9f);
    g.setColour(juce::Colour(0xFF060709));
    g.fillRoundedRectangle(cutoutRect, cutoutRadius);

    for (int i = 0; i < 4; ++i)
    {
        paintButtonCap(
            g,
            slots_[static_cast<std::size_t>(i)],
            slotBounds(i),
            i == hoveredSlot_,
            i == pressedSlot_);
    }

    // Subtle blue backlight bloom around any illuminated switch
    const float haloExpand = std::max(3.5f, static_cast<float>(cellH_) * 0.10f);
    for (int i = 0; i < 4; ++i)
    {
        if (!slots_[static_cast<std::size_t>(i)].isOn)
        {
            continue;
        }
        const auto activeRect = slotBounds(i).toFloat();
        const auto glowRect = activeRect.expanded(haloExpand);
        juce::ColourGradient halo(
            juce::Colour(0x5A3D9BFF),
            glowRect.getCentreX(),
            glowRect.getCentreY(),
            juce::Colours::transparentBlack,
            glowRect.getX(),
            glowRect.getY(),
            true);
        g.setGradientFill(halo);
        g.fillRoundedRectangle(glowRect, 5.0f);
    }
}

void SoundEffectVoiceBank::paintButtonCap(juce::Graphics& g,
                                          const SlotState& slot,
                                          juce::Rectangle<int> bounds,
                                          bool isHovered,
                                          bool isPressed) const
{
    const float minDim = static_cast<float>(std::min(bounds.getWidth(), bounds.getHeight()));
    const float gapHalf = 1.0f;
    const float pressInset = isPressed ? std::clamp(minDim * 0.015f, 0.7f, 1.3f) : 0.0f;
    const auto capRect = bounds.toFloat().reduced(gapHalf + pressInset);

    const float radius = std::clamp(minDim * 0.09f, 2.5f, 5.5f);
    const float bevelW = std::clamp(minDim * 0.12f, 3.5f, 7.5f);

    if (!isPressed)
    {
        g.setColour(juce::Colour(0x7502050E));
        g.fillRoundedRectangle(capRect.translated(0.0f, 1.0f), radius);
    }

    juce::Path capPath;
    capPath.addRoundedRectangle(capRect, radius);

    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(capPath);

        if (slot.isOn)
        {
            juce::ColourGradient bulbGrad(
                juce::Colour(0xFF8CC8FF), capRect.getCentreX(), capRect.getCentreY(),
                juce::Colour(0xFF1545B8), capRect.getX(), capRect.getBottom(),
                true);
            bulbGrad.addColour(0.35, juce::Colour(0xFF4494FF));
            bulbGrad.addColour(0.70, juce::Colour(0xFF2368EC));
            g.setGradientFill(bulbGrad);
            g.fillRect(capRect);
        }
        else
        {
            juce::Colour topCol(0xFF2356C2);
            juce::Colour botCol(0xFF173D96);
            if (isHovered)
            {
                topCol = topCol.brighter(0.12f);
                botCol = botCol.brighter(0.10f);
            }
            juce::ColourGradient faceGrad(
                topCol, capRect.getTopLeft(),
                botCol, capRect.getBottomLeft(),
                false);
            g.setGradientFill(faceGrad);
            g.fillRect(capRect);
        }

        // 4-edge pillowed bevel shading matching VoiceMatrixBank acrylic caps
        {
            const float topAlpha = isPressed ? 0.14f : (slot.isOn ? 0.38f : 0.24f);
            juce::ColourGradient topEdge(
                juce::Colours::white.withAlpha(topAlpha), capRect.getX(), capRect.getY(),
                juce::Colours::transparentWhite, capRect.getX(), capRect.getY() + bevelW,
                false);
            g.setGradientFill(topEdge);
            g.fillRect(capRect.withHeight(bevelW));
        }
        {
            const float botAlpha = slot.isOn ? 0.16f : 0.30f;
            juce::ColourGradient botEdge(
                juce::Colours::transparentBlack, capRect.getX(), capRect.getBottom() - bevelW,
                juce::Colours::black.withAlpha(botAlpha), capRect.getX(), capRect.getBottom(),
                false);
            g.setGradientFill(botEdge);
            g.fillRect(capRect.withTop(capRect.getBottom() - bevelW));
        }
        {
            const float leftW = bevelW * 0.85f;
            const float leftAlpha = isPressed ? 0.08f : (slot.isOn ? 0.20f : 0.15f);
            juce::ColourGradient leftEdge(
                juce::Colours::white.withAlpha(leftAlpha), capRect.getX(), capRect.getY(),
                juce::Colours::transparentWhite, capRect.getX() + leftW, capRect.getY(),
                false);
            g.setGradientFill(leftEdge);
            g.fillRect(capRect.withWidth(leftW));
        }
        {
            const float rightW = bevelW * 0.85f;
            const float rightAlpha = slot.isOn ? 0.14f : 0.24f;
            juce::ColourGradient rightEdge(
                juce::Colours::transparentBlack, capRect.getRight() - rightW, capRect.getY(),
                juce::Colours::black.withAlpha(rightAlpha), capRect.getRight(), capRect.getY(),
                false);
            g.setGradientFill(rightEdge);
            g.fillRect(capRect.withLeft(capRect.getRight() - rightW));
        }

        const auto domeRect = capRect.reduced(bevelW * 0.40f);
        const float domeRadius = std::max(1.5f, radius - bevelW * 0.30f);
        g.setColour(juce::Colours::white.withAlpha(isPressed ? 0.10f : (slot.isOn ? 0.30f : 0.16f)));
        g.drawRoundedRectangle(domeRect, domeRadius, 0.85f);

        if (isPressed)
        {
            g.setColour(juce::Colour(0x55000000));
            g.drawRoundedRectangle(capRect.reduced(0.6f), std::max(1.5f, radius - 0.6f), 1.4f);
        }
    }

    g.setColour(juce::Colour(slot.isOn ? 0x88061438 : 0x99030A1C));
    g.drawRoundedRectangle(capRect, radius, 0.85f);

    // Crisp uppercase white legend centered inside the blue cap (never truncates even at 480px width)
    const auto textBox = capRect.reduced(capRect.getWidth() * 0.05f, capRect.getHeight() * 0.10f);
    float fontHeight = minDim * 0.235f;
    juce::Font font(juce::FontOptions(fontHeight, juce::Font::bold));
    font = font.withHorizontalScale(0.90f);

    juce::GlyphArrangement ga;
    ga.addLineOfText(font, slot.label, 0.0f, 0.0f);
    const float textW = ga.getBoundingBox(0, -1, true).getWidth();
    const float targetW = textBox.getWidth() * 0.94f;
    if (textW > targetW && textW > 1.0f)
    {
        fontHeight = std::max(4.5f, fontHeight * (targetW / textW));
        font = juce::Font(juce::FontOptions(fontHeight, juce::Font::bold)).withHorizontalScale(0.84f);
        ga.clear();
        ga.addLineOfText(font, slot.label, 0.0f, 0.0f);
        const float adjustedW = ga.getBoundingBox(0, -1, true).getWidth();
        if (adjustedW > targetW && adjustedW > 1.0f)
        {
            font = font.withHorizontalScale(std::max(0.66f, 0.84f * (targetW / adjustedW)));
        }
    }

    g.setFont(font);
    g.setColour(juce::Colour(slot.isOn ? 0xD804123C : 0x66061438));
    g.drawText(slot.label, textBox.translated(0.0f, 0.8f), juce::Justification::centred, false);
    g.setColour(slot.isOn ? juce::Colours::white : juce::Colour(0xFFF2F5FA));
    g.drawText(slot.label, textBox, juce::Justification::centred, false);
}

// ============================================================================
// UpperSynthControls Container
// ============================================================================

UpperSynthControls::UpperSynthControls(juce::AudioProcessorValueTreeState& apvts)
    : seVolumeFader_(
          apvts,
          plugin::param_ids::kSeVolume,
          "VOLUME",
          "",
          juce::Colour(0xFFE8742E), // Orange groove
          0.70f),
      seVoiceBank_(apvts),
      seCutoffFader_(
          apvts,
          plugin::param_ids::kSeCutoff,
          "CUT OFF",
          "HIGH",
          juce::Colour(0xFFF2EFE9), // White groove
          0.50f),
      seLfoSpeedFader_(
          apvts,
          plugin::param_ids::kSeLfoSpeed,
          "L.F.O. SPEED",
          "FAST",
          juce::Colour(0xFFF2EFE9), // White groove
          0.35f),
      transposeSwitch_(apvts),
      volumeFader_(
          apvts,
          plugin::param_ids::kVolume,
          "VOLUME",
          "",
          juce::Colour(0xFFE8742E), // Orange groove
          0.8f),
      brillianceFader_(
          apvts,
          plugin::param_ids::kBrilliance,
          "BRILLIANCE",
          "BRIGHT",
          juce::Colour(0xFFEBC634), // Yellow groove
          0.5f),
      portamentoFader_(
          apvts,
          plugin::param_ids::kPortamento,
          "PORTAMENTO",
          "LONG",
          juce::Colour(0xFFF2EFE9), // White groove
          0.0f),
      keyboardButton_(HeaderIconButton::IconKind::Keyboard, "Toggle Audition Keyboard"),
      settingsButton_(HeaderIconButton::IconKind::Gear, "Open Settings")
{
    addAndMakeVisible(seVolumeFader_);
    addAndMakeVisible(seVoiceBank_);
    addAndMakeVisible(seCutoffFader_);
    addAndMakeVisible(seLfoSpeedFader_);

    addAndMakeVisible(transposeSwitch_);
    addAndMakeVisible(volumeFader_);
    addAndMakeVisible(brillianceFader_);
    addAndMakeVisible(portamentoFader_);

    keyboardButton_.setActive(true);
    keyboardButton_.onClick = [this]
    {
        if (onToggleKeyboard_)
        {
            onToggleKeyboard_();
        }
    };
    settingsButton_.onClick = [this]
    {
        if (onToggleSettings_)
        {
            onToggleSettings_();
        }
    };

    addAndMakeVisible(keyboardButton_);
    addAndMakeVisible(settingsButton_);
}

HeaderIconButton::HeaderIconButton(IconKind kind, const juce::String& name)
    : juce::Button(name),
      kind_(kind)
{
}

void HeaderIconButton::setActive(bool active) noexcept
{
    if (active_ != active)
    {
        active_ = active;
        repaint();
    }
}

void HeaderIconButton::paintButton(juce::Graphics& g,
                                   bool shouldDrawButtonAsHighlighted,
                                   bool shouldDrawButtonAsDown)
{
    const auto r = getLocalBounds().toFloat().reduced(1.0f);
    if (r.isEmpty())
    {
        return;
    }

    const float minDim = std::min(r.getWidth(), r.getHeight());
    const float strokeW = std::clamp(minDim * 0.05f, 1.1f, 1.8f);

    const juce::Colour bg = shouldDrawButtonAsDown
        ? juce::Colour(0xFF1A1614)
        : (active_
               ? juce::Colour(0xFF28201B)
               : (shouldDrawButtonAsHighlighted ? juce::Colour(0x451A1614) : juce::Colour(0x221A1614)));
    g.setColour(bg);
    g.fillRoundedRectangle(r, 4.0f);

    g.setColour(active_ ? juce::Colour(0xFF120F0D) : juce::Colour(0x881A1614));
    g.drawRoundedRectangle(r, 4.0f, 1.0f);

    const juce::Colour ink = active_
        ? juce::Colour(0xFFF2C28E)
        : (shouldDrawButtonAsHighlighted ? juce::Colour(0xFF0E0C0A) : juce::Colour(0xFF1E1713));
    g.setColour(ink);

    if (kind_ == IconKind::Keyboard)
    {
        const auto kbdBox = r.reduced(r.getWidth() * 0.14f, r.getHeight() * 0.17f);
        g.drawRoundedRectangle(kbdBox, 1.4f, strokeW);
        const int numCols = 4;
        const float colW = kbdBox.getWidth() / static_cast<float>(numCols);
        for (int i = 1; i < numCols; ++i)
        {
            const float x = kbdBox.getX() + static_cast<float>(i) * colW;
            g.drawLine(x, kbdBox.getY(), x, kbdBox.getBottom(), std::max(0.9f, strokeW * 0.85f));
        }
        // Two tiny black sharp blocks
        const float sharpW = std::max(2.0f, colW * 0.56f);
        const float sharpH = kbdBox.getHeight() * 0.54f;
        for (int s : {1, 2})
        {
            const float cx = kbdBox.getX() + static_cast<float>(s) * colW;
            g.fillRect(cx - sharpW * 0.5f, kbdBox.getY(), sharpW, sharpH);
        }
    }
    else
    {
        const auto c = r.getCentre();
        const float outerR = std::min(r.getWidth(), r.getHeight()) * 0.36f;
        const float innerR = outerR * 0.68f;
        const float holeR = outerR * 0.30f;

        juce::Path gearPath;
        constexpr int kTeeth = 8;
        constexpr float kPi = 3.14159265f;
        for (int i = 0; i < kTeeth; ++i)
        {
            const float baseA = static_cast<float>(i) * (2.0f * kPi / static_cast<float>(kTeeth));
            const float a0 = baseA - 0.14f;
            const float a1 = baseA + 0.14f;
            const float a2 = baseA + (kPi / static_cast<float>(kTeeth)) - 0.14f;
            const float a3 = baseA + (kPi / static_cast<float>(kTeeth)) + 0.14f;

            const auto pt = [c](float rad, float ang)
            {
                return juce::Point<float>(c.x + rad * std::cos(ang), c.y + rad * std::sin(ang));
            };

            if (i == 0)
            {
                gearPath.startNewSubPath(pt(outerR, a0));
            }
            else
            {
                gearPath.lineTo(pt(outerR, a0));
            }
            gearPath.lineTo(pt(outerR, a1));
            gearPath.lineTo(pt(innerR, a2));
            gearPath.lineTo(pt(innerR, a3));
        }
        gearPath.closeSubPath();
        g.fillPath(gearPath);

        g.setColour(bg.isTransparent() ? juce::Colour(0xFFD06A28) : bg);
        g.fillEllipse(c.x - holeR, c.y - holeR, holeR * 2.0f, holeR * 2.0f);
    }
}

void UpperSynthControls::setOnToggleKeyboard(std::function<void()> callback)
{
    onToggleKeyboard_ = std::move(callback);
}

void UpperSynthControls::setOnToggleSettings(std::function<void()> callback)
{
    onToggleSettings_ = std::move(callback);
}

void UpperSynthControls::setKeyboardShown(bool shown) noexcept
{
    keyboardButton_.setActive(shown);
}

void UpperSynthControls::setSettingsOpen(bool open) noexcept
{
    settingsButton_.setActive(open);
}

void UpperSynthControls::setContentHorizontalRange(int leftX, int rightX) noexcept
{
    contentLeftX_ = leftX;
    contentRightX_ = rightX;
    resized();
}

void UpperSynthControls::setHorizontalSafeInsets(int leftInset, int rightInset) noexcept
{
    const int clampedLeft = std::max(0, leftInset);
    const int clampedRight = std::max(0, rightInset);
    if (leftSafeInset_ == clampedLeft && rightSafeInset_ == clampedRight)
    {
        return;
    }
    leftSafeInset_ = clampedLeft;
    rightSafeInset_ = clampedRight;
    resized();
    repaint();
}

void UpperSynthControls::resized()
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty())
    {
        return;
    }

    // Decouple header height from component height so toggling the keyboard ON/OFF never shifts header buttons
    headerHeight_ = std::clamp(static_cast<float>(bounds.getWidth()) * 0.036f, 25.0f, 38.0f);
    headerHeight_ = std::min(headerHeight_, std::max(24.0f, static_cast<float>(bounds.getHeight()) * 0.30f));

    const int hdrH = static_cast<int>(std::lround(headerHeight_));
    const int btnH = std::max(21, hdrH - 5);
    const int gearW = btnH + 6;
    const int kbdW = btnH + 14;
    const int btnGap = std::clamp(hdrH / 3, 8, 12);

    const int baseSidePad = std::max(14, static_cast<int>(std::lround(bounds.getWidth() * 0.024)));
    const int leftEdgePad = baseSidePad + leftSafeInset_;
    const int rightEdgePad = baseSidePad + rightSafeInset_;
    const int rightBtnInset = std::max(rightEdgePad, std::clamp(bounds.getWidth() / 36, 18, 32) + rightSafeInset_);

    settingsButton_.setBounds(
        bounds.getRight() - rightBtnInset - gearW,
        bounds.getY() + (hdrH - btnH) / 2,
        gearW,
        btnH);
    keyboardButton_.setBounds(
        settingsButton_.getX() - btnGap - kbdW,
        bounds.getY() + (hdrH - btnH) / 2,
        kbdW,
        btnH);

    const int contentTop = hdrH + 4;
    const int contentH = std::max(56, bounds.getHeight() - contentTop - 4);

    const int totalUsableW = std::max(280, bounds.getWidth() - leftEdgePad - rightEdgePad);
    const int sectionGap = std::clamp(static_cast<int>(std::lround(bounds.getWidth() * 0.018)), 10, 22);

    // Split upper strip into SOUND EFFECT (left, ~52% for 3 sliders + wider 2x2 bank) and SYNTHESIZER (right, ~48%)
    const int splitW = totalUsableW - sectionGap;
    const int seSpanW = static_cast<int>(std::lround(static_cast<double>(splitW) * 0.525));
    const int synSpanW = std::max(140, splitW - seSpanW);

    seLeftX_ = bounds.getX() + leftEdgePad;
    seRightX_ = seLeftX_ + seSpanW;
    synLeftX_ = seRightX_ + sectionGap;
    synRightX_ = synLeftX_ + synSpanW;
    sectionDividerX_ = seRightX_ + sectionGap / 2;

    // SOUND EFFECT: 3 slider columns (weight 1.0 each) + 2x2 button column (weight 1.35)
    const double seUnit = static_cast<double>(seSpanW) / 4.35;
    const int seColW = static_cast<int>(std::floor(seUnit));
    const int seBtnW = std::max(seColW, seSpanW - 3 * seColW);

    seVolumeFader_.setBounds(seLeftX_, contentTop, seColW, contentH);
    seVoiceBank_.setBounds(seLeftX_ + seColW, contentTop, seBtnW, contentH);
    seCutoffFader_.setBounds(seLeftX_ + seColW + seBtnW, contentTop, seColW, contentH);
    seLfoSpeedFader_.setBounds(seLeftX_ + 2 * seColW + seBtnW, contentTop, seSpanW - (2 * seColW + seBtnW), contentH);

    // SYNTHESIZER: 4 evenly spaced columns immediately to the right of SOUND EFFECT (TRANSPOSE sits leftmost)
    const int synColW = synSpanW / 4;
    transposeSwitch_.setBounds(synLeftX_, contentTop, synColW, contentH);
    volumeFader_.setBounds(synLeftX_ + synColW, contentTop, synColW, contentH);
    brillianceFader_.setBounds(synLeftX_ + 2 * synColW, contentTop, synColW, contentH);
    portamentoFader_.setBounds(synLeftX_ + 3 * synColW, contentTop, synSpanW - 3 * synColW, contentH);
}

void UpperSynthControls::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
    {
        return;
    }

    // 1. Matte anodized charcoal-black upper chassis background
    {
        juce::ColourGradient bgGrad(
            juce::Colour(0xFF1D1C1B), bounds.getTopLeft(),
            juce::Colour(0xFF131312), bounds.getBottomLeft(),
            false);
        g.setGradientFill(bgGrad);
        g.fillRect(bounds);
    }

    // 2. Vintage burnt-orange top header bar with crisp section divider between SOUND EFFECT & SYNTHESIZER
    const auto headerRect = bounds.withHeight(headerHeight_);
    {
        juce::ColourGradient barGrad(
            juce::Colour(0xFFD9722C), headerRect.getTopLeft(),
            juce::Colour(0xFFC86220), headerRect.getBottomLeft(),
            false);
        g.setGradientFill(barGrad);
        g.fillRect(headerRect);

        // Dark top/bottom framing hairlines of the orange strip
        g.setColour(juce::Colour(0xFF0B0A09));
        g.drawLine(0.0f, headerRect.getBottom(), bounds.getRight(), headerRect.getBottom(), 1.5f);

        // Vertical section break inside orange header bar
        const float divX = static_cast<float>(sectionDividerX_);
        g.fillRect(divX - 1.5f, headerRect.getY(), 3.0f, headerRect.getHeight());

        const float headerFontH = std::clamp(headerHeight_ * 0.54f, 12.0f, 18.0f);
        juce::Font headerFont(juce::FontOptions(headerFontH, juce::Font::bold));
        headerFont = headerFont.withHorizontalScale(0.92f).withExtraKerningFactor(0.05f);
        g.setFont(headerFont);
        g.setColour(juce::Colour(0xFF1A1614));

        const auto seHeaderBox = juce::Rectangle<float>(
            static_cast<float>(seLeftX_),
            headerRect.getY(),
            std::max(60.0f, divX - static_cast<float>(seLeftX_) - 4.0f),
            headerRect.getHeight());
        g.drawText("SOUND EFFECT", seHeaderBox, juce::Justification::centred, false);

        const float maxSynRight = std::min(static_cast<float>(synRightX_), static_cast<float>(keyboardButton_.getX()) - 8.0f);
        const auto synHeaderBox = juce::Rectangle<float>(
            divX + 4.0f,
            headerRect.getY(),
            std::max(60.0f, maxSynRight - (divX + 4.0f)),
            headerRect.getHeight());

        juce::Font synFont = headerFont;
        juce::GlyphArrangement gaSyn;
        gaSyn.addLineOfText(synFont, "SYNTHESIZER", 0.0f, 0.0f);
        const float synTextW = gaSyn.getBoundingBox(0, -1, true).getWidth();
        const float synAvailW = std::max(40.0f, synHeaderBox.getWidth() - 4.0f);
        if (synTextW > synAvailW && synTextW > 1.0f)
        {
            const float scaledH = std::max(9.0f, headerFontH * (synAvailW / synTextW) * 0.96f);
            synFont = juce::Font(juce::FontOptions(scaledH, juce::Font::bold))
                          .withHorizontalScale(0.88f)
                          .withExtraKerningFactor(0.04f);
        }
        g.setFont(synFont);
        g.drawText("SYNTHESIZER", synHeaderBox, juce::Justification::centred, false);

        // Burnt-orange vertical section divider line between SOUND EFFECT and TRANSPOSE
        g.setColour(juce::Colour(0xFFD06A28));
        g.drawLine(divX, headerRect.getBottom(), divX, bounds.getBottom(), 1.6f);
    }

    // 3. Crisp transition shadow onto the rosewood woodgrain deck below
    g.setColour(juce::Colour(0xFF0A0604));
    g.drawLine(0.0f, bounds.getBottom() - 1.0f, bounds.getRight(), bounds.getBottom() - 1.0f, 2.0f);
}

} // namespace dx900::synth::ui
