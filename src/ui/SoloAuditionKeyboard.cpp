#include "ui/SoloAuditionKeyboard.hpp"
#include "ui/DX900Theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dx900::synth::ui
{
namespace
{

constexpr std::array<bool, 12> kIsBlackPitchClass = {
    false, // C
    true,  // C#
    false, // D
    true,  // D#
    false, // E
    false, // F
    true,  // F#
    false, // G
    true,  // G#
    false, // A
    true,  // A#
    false  // B
};

// Slight authentic offset of black key centers relative to white key boundaries
double blackKeyCenterOffset(int pitchClass) noexcept
{
    switch (pitchClass)
    {
    case 1:  return -0.06; // C#
    case 3:  return +0.06; // D#
    case 6:  return -0.07; // F#
    case 8:  return  0.00; // G#
    case 10: return +0.07; // A#
    default: return  0.00;
    }
}

} // namespace

void SoloAuditionKeyboard::setKeyStateCallback(KeyStateCallback callback)
{
    onKeyStateChanged_ = std::move(callback);
}

void SoloAuditionKeyboard::setHorizontalSafeInsets(int leftInset, int rightInset)
{
    const int clampedLeft = std::max(0, leftInset);
    const int clampedRight = std::max(0, rightInset);
    if (leftSafeInset_ == clampedLeft && rightSafeInset_ == clampedRight)
    {
        return;
    }
    leftSafeInset_ = clampedLeft;
    rightSafeInset_ = clampedRight;
    rebuildLayout();
    repaint();
}

void SoloAuditionKeyboard::resized()
{
    rebuildLayout();
}

void SoloAuditionKeyboard::rebuildLayout()
{
    whiteKeys_.clear();
    blackKeys_.clear();
    keybedBounds_ = {};
    leftCheekW_ = 0.0f;
    rightCheekW_ = 0.0f;

    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
    {
        return;
    }

    // Use full 3 octaves (C3-C6, 37 keys like DX900 Solo manual) on desktop/tablet landscape,
    // and 2 octaves (C3-C5, 25 keys) on narrower windows so touch targets stay playable.
    octaveCount_ = (bounds.getWidth() >= 640.0f) ? 3 : 2;
    startMidiNote_ = 48; // C3
    endMidiNote_ = startMidiNote_ + octaveCount_ * 12;

    int numWhites = 0;
    for (int note = startMidiNote_; note <= endMidiNote_; ++note)
    {
        if (!kIsBlackPitchClass[static_cast<std::size_t>(note % 12)])
        {
            ++numWhites;
        }
    }
    if (numWhites <= 0)
    {
        return;
    }

    const float baseCheekW = std::clamp(bounds.getWidth() * 0.018f, 10.0f, 18.0f);
    leftCheekW_ = std::max(baseCheekW, static_cast<float>(leftSafeInset_) + 8.0f);
    rightCheekW_ = std::max(baseCheekW, static_cast<float>(rightSafeInset_) + 8.0f);
    const float topRailH = std::clamp(bounds.getHeight() * 0.045f, 6.0f, 10.0f);
    const float bottomLipH = 4.0f;

    keybedBounds_ = juce::Rectangle<float>(
        bounds.getX() + leftCheekW_,
        bounds.getY() + topRailH,
        std::max(40.0f, bounds.getWidth() - leftCheekW_ - rightCheekW_),
        std::max(28.0f, bounds.getHeight() - topRailH - bottomLipH));

    // Playable key proportions (~2.2x taller manual for comfortable touch & aftertouch drag)
    const float whiteW = keybedBounds_.getWidth() / static_cast<float>(numWhites);
    const float blackW = whiteW * 0.58f;
    const float blackH = keybedBounds_.getHeight() * 0.58f;

    int whiteIdx = 0;
    for (int note = startMidiNote_; note <= endMidiNote_; ++note)
    {
        const int pc = note % 12;
        if (!kIsBlackPitchClass[static_cast<std::size_t>(pc)])
        {
            const float x = keybedBounds_.getX() + static_cast<float>(whiteIdx) * whiteW;
            whiteKeys_.push_back(KeyRect{
                note,
                false,
                juce::Rectangle<float>(x, keybedBounds_.getY(), whiteW, keybedBounds_.getHeight())});
            ++whiteIdx;
        }
        else
        {
            const double boundaryX = keybedBounds_.getX()
                + (static_cast<double>(whiteIdx) + blackKeyCenterOffset(pc)) * static_cast<double>(whiteW);
            const float bx = static_cast<float>(boundaryX) - blackW * 0.5f;
            blackKeys_.push_back(KeyRect{
                note,
                true,
                juce::Rectangle<float>(bx, keybedBounds_.getY(), blackW, blackH)});
        }
    }
}

int SoloAuditionKeyboard::hitTestMidiNote(juce::Point<float> pos) const noexcept
{
    for (const auto& k : blackKeys_)
    {
        if (k.bounds.contains(pos))
        {
            return k.midiNote;
        }
    }
    for (const auto& k : whiteKeys_)
    {
        if (k.bounds.contains(pos))
        {
            return k.midiNote;
        }
    }
    return -1;
}

void SoloAuditionKeyboard::updateInteraction(juce::Point<float> pos, bool isInitialPress)
{
    const int hitNote = hitTestMidiNote(pos);
    if (hitNote < 0)
    {
        if (pressedMidiNote_ >= 0)
        {
            pressedMidiNote_ = -1;
            touchPressure_ = 0.0f;
            if (onKeyStateChanged_)
            {
                onKeyStateChanged_(-1, 0.0f);
            }
            repaint();
        }
        return;
    }

    if (isInitialPress || hitNote != pressedMidiNote_)
    {
        pressStartY_ = pos.y;
    }

    // Dragging upward (toward the back of the key) engages DX900 Solo Touch Sensor aftertouch (0..1).
    const float dragSpan = std::clamp(keybedBounds_.getHeight() * 0.42f, 32.0f, 110.0f);
    const float nextTouch = isInitialPress
        ? 0.0f
        : std::clamp((pressStartY_ - pos.y) / dragSpan, 0.0f, 1.0f);

    if (hitNote != pressedMidiNote_ || std::abs(nextTouch - touchPressure_) > 0.005f)
    {
        pressedMidiNote_ = hitNote;
        touchPressure_ = nextTouch;
        if (onKeyStateChanged_)
        {
            onKeyStateChanged_(pressedMidiNote_, touchPressure_);
        }
        repaint();
    }
}

void SoloAuditionKeyboard::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    updateInteraction(e.position, true);
}

void SoloAuditionKeyboard::mouseDrag(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
    {
        return;
    }
    updateInteraction(e.position, false);
}

void SoloAuditionKeyboard::mouseUp(const juce::MouseEvent& /*e*/)
{
    if (pressedMidiNote_ >= 0 || touchPressure_ > 0.0f)
    {
        pressedMidiNote_ = -1;
        touchPressure_ = 0.0f;
        if (onKeyStateChanged_)
        {
            onKeyStateChanged_(-1, 0.0f);
        }
        repaint();
    }
}

void SoloAuditionKeyboard::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty() || keybedBounds_.isEmpty())
    {
        return;
    }

    // 1. Dark anodized keyslip frame & brown cabinet cheek blocks
    g.setColour(juce::Colour(0xFF141110));
    g.fillRect(bounds);

    const auto leftCheek = juce::Rectangle<float>(
        bounds.getX(), bounds.getY(),
        keybedBounds_.getX() - bounds.getX(), bounds.getHeight());
    const auto rightCheek = juce::Rectangle<float>(
        keybedBounds_.getRight(), bounds.getY(),
        bounds.getRight() - keybedBounds_.getRight(), bounds.getHeight());

    for (const auto& cheek : {leftCheek, rightCheek})
    {
        juce::ColourGradient cheekGrad(
            theme::cheekBlockTop(), cheek.getTopLeft(),
            theme::cheekBlockBottom(), cheek.getBottomLeft(),
            false);
        g.setGradientFill(cheekGrad);
        g.fillRect(cheek);
        g.setColour(juce::Colour(0xFF0A0605));
        g.drawRect(cheek, 1.0f);
    }

    // Clean dark anodized keybed rail above keys (no red felt strip)
    const float railH = std::clamp(keybedBounds_.getY() - bounds.getY(), 5.0f, 10.0f);
    g.setColour(juce::Colour(0xFF141110));
    g.fillRect(keybedBounds_.getX(), bounds.getY(), keybedBounds_.getWidth(), railH);
    g.setColour(juce::Colour(0xFF0A0807));
    g.drawLine(keybedBounds_.getX(), keybedBounds_.getY() - 0.5f, keybedBounds_.getRight(), keybedBounds_.getY() - 0.5f, 1.0f);

    // 2. White keys (warm organ ivory, slight beveled front lip)
    const float lipH = std::clamp(keybedBounds_.getHeight() * 0.052f, 5.0f, 11.0f);
    const float whiteW = whiteKeys_.empty() ? 24.0f : whiteKeys_.front().bounds.getWidth();
    const float keyFontH = std::clamp(whiteW * 0.30f, 9.5f, 13.5f);
    const juce::Font octaveFont(juce::FontOptions(keyFontH, juce::Font::bold));

    for (const auto& k : whiteKeys_)
    {
        const bool isPressed = (k.midiNote == pressedMidiNote_);
        const float dip = isPressed ? 2.0f : 0.0f;
        auto r = k.bounds.reduced(0.6f, 0.0f);
        r.setTop(r.getY() + dip);

        const juce::Colour topCol = isPressed
            ? juce::Colour(0xFFEED3B0).interpolatedWith(juce::Colour(0xFFE08C3E), touchPressure_ * 0.50f)
            : juce::Colour(0xFFF6F2E9);
        const juce::Colour botCol = isPressed
            ? juce::Colour(0xFFDDBB90).interpolatedWith(juce::Colour(0xFFD4762C), touchPressure_ * 0.60f)
            : juce::Colour(0xFFE5DFD2);

        const auto faceRect = r.withHeight(std::max(8.0f, r.getHeight() - lipH));
        const auto frontLipRect = juce::Rectangle<float>(r.getX(), faceRect.getBottom(), r.getWidth(), lipH);

        juce::ColourGradient faceGrad(topCol, faceRect.getTopLeft(), botCol, faceRect.getBottomLeft(), false);
        g.setGradientFill(faceGrad);
        g.fillRoundedRectangle(faceRect, 1.8f);

        g.setColour(isPressed ? juce::Colour(0xFFAC987D) : juce::Colour(0xFFC5BDAF));
        g.fillRoundedRectangle(frontLipRect, 1.4f);

        // Top key shadow under upper rail
        g.setColour(juce::Colour(0x45000000));
        g.fillRect(faceRect.getX(), faceRect.getY(), faceRect.getWidth(), isPressed ? 3.5f : 2.0f);

        // Subtle key divider border
        g.setColour(juce::Colour(0xFF3E3832));
        g.drawRoundedRectangle(r, 1.6f, 0.8f);

        // Octave label on each C key
        if (k.midiNote % 12 == 0)
        {
            const int octave = (k.midiNote / 12) - 1;
            g.setFont(octaveFont);
            g.setColour(isPressed ? juce::Colour(0xFF281910) : juce::Colour(0xFF6B6359));
            g.drawText(
                "C" + juce::String(octave),
                faceRect.withTop(faceRect.getBottom() - keyFontH - 2.0f),
                juce::Justification::centredBottom,
                false);
        }
    }

    // 3. Black keys (matte beveled ebony organ sharps)
    for (const auto& k : blackKeys_)
    {
        const bool isPressed = (k.midiNote == pressedMidiNote_);
        const float dip = isPressed ? 1.5f : 0.0f;
        const auto r = k.bounds.withTop(k.bounds.getY() + dip);

        // Keybed cast shadow
        g.setColour(juce::Colour(isPressed ? 0x3A000000 : 0x62000000));
        g.fillRoundedRectangle(r.translated(1.2f, 2.0f), 2.0f);

        const juce::Colour topCol = isPressed
            ? juce::Colour(0xFF47372E).interpolatedWith(juce::Colour(0xFFC76E28), touchPressure_ * 0.55f)
            : juce::Colour(0xFF353230);
        const juce::Colour botCol = isPressed
            ? juce::Colour(0xFF251E19)
            : juce::Colour(0xFF141312);

        juce::ColourGradient bodyGrad(topCol, r.getTopLeft(), botCol, r.getBottomLeft(), false);
        g.setGradientFill(bodyGrad);
        g.fillRoundedRectangle(r, 2.0f);

        // Front beveled tip ramp typical of vintage organ sharps
        const float tipH = std::max(4.5f, r.getHeight() * 0.14f);
        const auto tipRect = juce::Rectangle<float>(
            r.getX() + 1.2f,
            r.getBottom() - tipH,
            std::max(2.0f, r.getWidth() - 2.4f),
            tipH - 1.0f);
        g.setColour(isPressed ? juce::Colour(0xFF5A4538) : juce::Colour(0xFF494542));
        g.fillRoundedRectangle(tipRect, 1.2f);

        g.setColour(juce::Colour(0xFF0A0908));
        g.drawRoundedRectangle(r, 2.0f, 0.9f);
    }
}

} // namespace dx900::synth::ui
