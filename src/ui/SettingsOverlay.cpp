#include "ui/SettingsOverlay.hpp"
#include "plugin/DX900MonoSynthParams.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::ui
{

// ============================================================================
// SettingsLookAndFeel
// ============================================================================

SettingsOverlay::SettingsLookAndFeel::SettingsLookAndFeel()
{
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF232120));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xFFF0E8DA));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF544B44));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xFFD9722C));
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF1F1D1C));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFF0E8DA));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFFD06A28));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xFF161311));
}

void SettingsOverlay::SettingsLookAndFeel::drawComboBox(juce::Graphics& g,
                                                        int width,
                                                        int height,
                                                        bool isButtonDown,
                                                        int buttonX,
                                                        int buttonY,
                                                        int buttonW,
                                                        int buttonH,
                                                        juce::ComboBox& box)
{
    const auto rect = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
    g.setColour(isButtonDown ? juce::Colour(0xFF2D2A28) : juce::Colour(0xFF22201E));
    g.fillRoundedRectangle(rect, 3.0f);

    g.setColour(box.hasKeyboardFocus(true) ? juce::Colour(0xFFD9722C) : juce::Colour(0xFF564D45));
    g.drawRoundedRectangle(rect, 3.0f, 1.0f);

    const float cx = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
    const float cy = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
    juce::Path arrow;
    arrow.addTriangle(cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
    g.setColour(juce::Colour(0xFFD9722C));
    g.fillPath(arrow);
}

void SettingsOverlay::SettingsLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                                            int x,
                                                            int y,
                                                            int width,
                                                            int height,
                                                            float sliderPos,
                                                            float /*minSliderPos*/,
                                                            float /*maxSliderPos*/,
                                                            juce::Slider::SliderStyle /*style*/,
                                                            juce::Slider& slider)
{
    const float trackH = 5.0f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float x0 = static_cast<float>(x) + 4.0f;
    const float x1 = static_cast<float>(x + width) - 4.0f;
    const float clampedPos = std::clamp(sliderPos, x0, x1);

    // Track groove
    g.setColour(juce::Colour(0xFF0E0D0C));
    g.fillRoundedRectangle(x0, cy - trackH * 0.5f, x1 - x0, trackH, trackH * 0.5f);
    g.setColour(juce::Colour(0xFF47403A));
    g.drawRoundedRectangle(x0, cy - trackH * 0.5f, x1 - x0, trackH, trackH * 0.5f, 0.8f);

    // Bipolar fill from center when minimum < 0, otherwise unipolar from left
    const bool bipolar = (slider.getMinimum() < -0.001 && slider.getMaximum() > 0.001);
    const float fillStart = bipolar ? (x0 + x1) * 0.5f : x0;
    const float fillLeft = std::min(fillStart, clampedPos);
    const float fillRight = std::max(fillStart, clampedPos);

    if (bipolar)
    {
        g.setColour(juce::Colour(0xFF7A6E63));
        g.drawLine(fillStart, cy - 6.0f, fillStart, cy + 6.0f, 1.0f);
    }

    if (fillRight - fillLeft > 1.0f)
    {
        g.setColour(juce::Colour(0xFFD9722C));
        g.fillRoundedRectangle(fillLeft, cy - trackH * 0.5f, fillRight - fillLeft, trackH, trackH * 0.5f);
    }

    // Rectangular fader cap styled after the panel sliders
    const float capW = 12.0f;
    const float capH = 16.0f;
    const auto capRect = juce::Rectangle<float>(clampedPos - capW * 0.5f, cy - capH * 0.5f, capW, capH);
    g.setColour(juce::Colour(0xFF171615));
    g.fillRoundedRectangle(capRect, 2.0f);
    g.setColour(juce::Colour(0xFF5B554E));
    g.drawRoundedRectangle(capRect, 2.0f, 1.0f);
    g.setColour(juce::Colour(0xFFE07D34));
    g.fillRect(capRect.getCentreX() - 1.0f, capRect.getY() + 2.5f, 2.0f, capRect.getHeight() - 5.0f);
}

void SettingsOverlay::CloseIconButton::paintButton(juce::Graphics& g,
                                                   bool shouldDrawButtonAsHighlighted,
                                                   bool shouldDrawButtonAsDown)
{
    const auto rect = getLocalBounds().toFloat().reduced(1.0f);
    if (rect.isEmpty())
    {
        return;
    }

    g.setColour(shouldDrawButtonAsDown
                    ? juce::Colour(0xFF1E1713)
                    : (shouldDrawButtonAsHighlighted ? juce::Colour(0x361A1614) : juce::Colour(0x161A1614)));
    g.fillRoundedRectangle(rect, 3.0f);

    g.setColour(juce::Colour(0x991A1614));
    g.drawRoundedRectangle(rect, 3.0f, 1.0f);

    const auto c = rect.getCentre();
    const float r = std::min(rect.getWidth(), rect.getHeight()) * 0.27f;

    juce::Path cross;
    cross.startNewSubPath(c.x - r, c.y - r);
    cross.lineTo(c.x + r, c.y + r);
    cross.startNewSubPath(c.x + r, c.y - r);
    cross.lineTo(c.x - r, c.y + r);

    g.setColour(shouldDrawButtonAsDown ? juce::Colour(0xFFF5ECE0) : juce::Colour(0xFF1A1614));
    g.strokePath(cross, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ============================================================================
// SettingsOverlay
// ============================================================================

SettingsOverlay::SettingsOverlay(juce::AudioProcessorValueTreeState& apvts,
                                 std::function<void()> onDismiss)
    : apvts_(apvts),
      onDismiss_(std::move(onDismiss))
{
    setInterceptsMouseClicks(true, true);
    setLookAndFeel(&lnf_);

    closeButton_.onClick = [this]
    {
        if (onDismiss_)
        {
            onDismiss_();
        }
    };
    addAndMakeVisible(closeButton_);

    const auto styleRowLabel = [this](juce::Label& lbl)
    {
        lbl.setColour(juce::Label::textColourId, juce::Colour(0xFFE7DDD0));
        lbl.setJustificationType(juce::Justification::centredLeft);
        lbl.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        addAndMakeVisible(lbl);
    };

    styleRowLabel(midiChannelLabel_);
    styleRowLabel(touchSourceLabel_);
    styleRowLabel(pitchBendLabel_);
    styleRowLabel(touchSensLabel_);
    styleRowLabel(syntheTuneLabel_);

    populateChoiceBox(midiChannelBox_, plugin::param_ids::kMidiChannel);
    populateChoiceBox(touchSourceBox_, plugin::param_ids::kTouchSource);
    populateChoiceBox(pitchBendBox_, plugin::param_ids::kPitchBendMode);

    midiChannelBox_.setLookAndFeel(&lnf_);
    touchSourceBox_.setLookAndFeel(&lnf_);
    pitchBendBox_.setLookAndFeel(&lnf_);

    addAndMakeVisible(midiChannelBox_);
    addAndMakeVisible(touchSourceBox_);
    addAndMakeVisible(pitchBendBox_);

    configureSlider(touchSensSlider_, touchSensValue_, true);
    configureSlider(syntheTuneSlider_, syntheTuneValue_, false);

    midiChannelAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts_, plugin::param_ids::kMidiChannel, midiChannelBox_);
    touchSourceAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts_, plugin::param_ids::kTouchSource, touchSourceBox_);
    pitchBendAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts_, plugin::param_ids::kPitchBendMode, pitchBendBox_);
    touchSensAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts_, plugin::param_ids::kTouchSensitivity, touchSensSlider_);
    syntheTuneAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts_, plugin::param_ids::kSyntheTune, syntheTuneSlider_);

    touchSensSlider_.onValueChange();
    syntheTuneSlider_.onValueChange();
}

SettingsOverlay::~SettingsOverlay()
{
    midiChannelAtt_.reset();
    touchSourceAtt_.reset();
    pitchBendAtt_.reset();
    touchSensAtt_.reset();
    syntheTuneAtt_.reset();

    midiChannelBox_.setLookAndFeel(nullptr);
    touchSourceBox_.setLookAndFeel(nullptr);
    pitchBendBox_.setLookAndFeel(nullptr);
    touchSensSlider_.setLookAndFeel(nullptr);
    syntheTuneSlider_.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void SettingsOverlay::populateChoiceBox(juce::ComboBox& box, const juce::String& paramId)
{
    box.clear(juce::dontSendNotification);
    if (const auto* param = apvts_.getParameter(paramId))
    {
        const auto strings = param->getAllValueStrings();
        for (int i = 0; i < strings.size(); ++i)
        {
            box.addItem(strings[i], i + 1);
        }
    }
    box.setJustificationType(juce::Justification::centredLeft);
}

void SettingsOverlay::configureSlider(juce::Slider& slider,
                                      juce::Label& readout,
                                      bool isPercent)
{
    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    slider.setLookAndFeel(&lnf_);
    addAndMakeVisible(slider);

    readout.setColour(juce::Label::textColourId, juce::Colour(0xFFE0A064));
    readout.setJustificationType(juce::Justification::centredRight);
    readout.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    addAndMakeVisible(readout);

    slider.onValueChange = [&slider, &readout, isPercent]
    {
        if (isPercent)
        {
            const int pct = static_cast<int>(std::lround(slider.getValue() * 100.0));
            readout.setText(juce::String(pct) + " %", juce::dontSendNotification);
        }
        else
        {
            const double ct = slider.getValue();
            const juce::String sign = (ct > 0.05) ? "+" : "";
            readout.setText(sign + juce::String(ct, 1) + " ct", juce::dontSendNotification);
        }
    };
}

void SettingsOverlay::setSafeAreaInsets(juce::BorderSize<int> insets)
{
    const juce::BorderSize<int> clamped(
        std::max(0, insets.getTop()),
        std::max(0, insets.getLeft()),
        std::max(0, insets.getBottom()),
        std::max(0, insets.getRight()));
    if (safeInsets_ == clamped)
    {
        return;
    }
    safeInsets_ = clamped;
    resized();
    repaint();
}

void SettingsOverlay::resized()
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty())
    {
        return;
    }

    const auto safeBounds = safeInsets_.subtractedFrom(bounds);
    const auto targetArea = safeBounds.isEmpty() ? bounds : safeBounds;

    const int cardW = std::max(220, std::min(targetArea.getWidth() - 28, 440));
    const int cardH = std::max(180, std::min(targetArea.getHeight() - 24, 304));
    cardBounds_ = targetArea.withSizeKeepingCentre(
        std::min(cardW, targetArea.getWidth()),
        std::min(cardH, targetArea.getHeight()));

    const int hdrH = std::clamp(cardH / 10, 26, 32);
    headerBounds_ = cardBounds_.withHeight(hdrH);
    closeButton_.setBounds(
        headerBounds_.getRight() - hdrH - 2,
        headerBounds_.getY() + 3,
        hdrH - 4,
        hdrH - 6);

    auto body = cardBounds_.withTop(headerBounds_.getBottom()).reduced(18, 12);
    const int numRows = 5;
    const int rowGap = std::clamp(body.getHeight() / 28, 5, 10);
    const int rowH = std::max(28, (body.getHeight() - (numRows - 1) * rowGap) / numRows);

    const int labelW = std::clamp(static_cast<int>(std::lround(body.getWidth() * 0.42)), 125, 175);
    const int valueW = 58;

    auto layoutRow = [&](int index, juce::Label& lbl, juce::Component& ctrl, juce::Label* valLbl)
    {
        const int y = body.getY() + index * (rowH + rowGap);
        lbl.setBounds(body.getX(), y, labelW, rowH);
        if (valLbl != nullptr)
        {
            const int ctrlW = std::max(60, body.getWidth() - labelW - valueW - 8);
            ctrl.setBounds(body.getX() + labelW + 4, y + 2, ctrlW, rowH - 4);
            valLbl->setBounds(body.getRight() - valueW, y, valueW, rowH);
        }
        else
        {
            const int ctrlW = std::max(80, body.getWidth() - labelW - 4);
            ctrl.setBounds(body.getX() + labelW + 4, y + 3, ctrlW, rowH - 6);
        }
    };

    layoutRow(0, midiChannelLabel_, midiChannelBox_, nullptr);
    layoutRow(1, touchSourceLabel_, touchSourceBox_, nullptr);
    layoutRow(2, pitchBendLabel_, pitchBendBox_, nullptr);
    layoutRow(3, touchSensLabel_, touchSensSlider_, &touchSensValue_);
    layoutRow(4, syntheTuneLabel_, syntheTuneSlider_, &syntheTuneValue_);
}

void SettingsOverlay::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
    {
        return;
    }

    // Dim backdrop over woodgrain & chassis
    g.setColour(juce::Colour(0xB8080504));
    g.fillRect(bounds);

    if (cardBounds_.isEmpty())
    {
        return;
    }

    const auto cardF = cardBounds_.toFloat();
    const auto hdrF = headerBounds_.toFloat();

    // Soft modal drop shadow
    g.setColour(juce::Colour(0x8A000000));
    g.fillRoundedRectangle(cardF.translated(0.0f, 6.0f), 6.0f);

    // Charcoal brushed-anodized card matching UpperSynthControls
    {
        juce::ColourGradient bgGrad(
            juce::Colour(0xFF211F1E), cardF.getTopLeft(),
            juce::Colour(0xFF151413), cardF.getBottomLeft(),
            false);
        g.setGradientFill(bgGrad);
        g.fillRoundedRectangle(cardF, 5.0f);
    }

    // Burnt-orange SETTINGS title bar
    {
        juce::Path hdrPath;
        hdrPath.addRoundedRectangle(
            hdrF.getX(), hdrF.getY(), hdrF.getWidth(), hdrF.getHeight(),
            5.0f, 5.0f,
            true, true, false, false);

        juce::ColourGradient barGrad(
            juce::Colour(0xFFD9722C), hdrF.getTopLeft(),
            juce::Colour(0xFFC86220), hdrF.getBottomLeft(),
            false);
        g.setGradientFill(barGrad);
        g.fillPath(hdrPath);

        g.setColour(juce::Colour(0xFF0A0908));
        g.drawLine(hdrF.getX(), hdrF.getBottom(), hdrF.getRight(), hdrF.getBottom(), 1.5f);

        g.setFont(juce::Font(juce::FontOptions(14.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xFF1A1614));
        g.drawText(
            "SETTINGS",
            hdrF.reduced(34.0f, 0.0f),
            juce::Justification::centred,
            false);
    }

    // Thin warm divider lines between rows
    g.setColour(juce::Colour(0x24EDE4D4));
    const int numRows = 5;
    const auto body = cardBounds_.withTop(headerBounds_.getBottom()).reduced(18, 12);
    const int rowGap = std::clamp(body.getHeight() / 28, 5, 10);
    const int rowH = std::max(28, (body.getHeight() - (numRows - 1) * rowGap) / numRows);
    for (int i = 0; i < numRows - 1; ++i)
    {
        const float divY = static_cast<float>(body.getY() + (i + 1) * rowH + i * rowGap)
            + static_cast<float>(rowGap) * 0.5f;
        g.drawLine(
            static_cast<float>(body.getX()),
            divY,
            static_cast<float>(body.getRight()),
            divY,
            1.0f);
    }

    // Outer metallic burnt-orange accent border
    g.setColour(juce::Colour(0xFFC86220));
    g.drawRoundedRectangle(cardF.reduced(0.5f), 5.0f, 1.4f);
}

void SettingsOverlay::mouseDown(const juce::MouseEvent& e)
{
    if (!cardBounds_.contains(e.getPosition()))
    {
        if (onDismiss_)
        {
            onDismiss_();
        }
    }
}

} // namespace dx900::synth::ui
