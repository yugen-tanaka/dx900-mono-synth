#include "ui/DX900MonoSynthPanel.hpp"
#include "plugin/DX900MonoSynthParams.hpp"
#include "ui/DX900Theme.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::ui
{

DX900MonoSynthPanel::DX900MonoSynthPanel(juce::AudioProcessorValueTreeState& apvts,
                                         AuditionKeyCallback auditionCallback)
    : apvts_(apvts),
      auditionCallback_(std::move(auditionCallback)),
      upperControls_(apvts),
      voiceBank_(apvts),
      touchEffectBank_(
          apvts,
          {
              {plugin::param_ids::kTouchUp,      "UP",      EffectSwitchBank::SwitchColor::White},
              {plugin::param_ids::kTouchDown,    "DOWN",    EffectSwitchBank::SwitchColor::Black},
              {plugin::param_ids::kTouchVibrato, "VIBRATO", EffectSwitchBank::SwitchColor::Green},
              {plugin::param_ids::kTouchWow,     "WOW",     EffectSwitchBank::SwitchColor::White},
              {plugin::param_ids::kTouchGrowl,   "GROWL",   EffectSwitchBank::SwitchColor::White},
          }),
      effectBank_(
          apvts,
          {
              {plugin::param_ids::kHold,    "HOLD",    EffectSwitchBank::SwitchColor::Black},
              {plugin::param_ids::kRepeat,  "REPEAT",  EffectSwitchBank::SwitchColor::White},
              {plugin::param_ids::kSustain, "SUSTAIN", EffectSwitchBank::SwitchColor::White},
          }),
      settingsOverlay_(apvts, [this] { setSettingsVisible(false); })
{
    (void)apvts_;
    addAndMakeVisible(upperControls_);
    addAndMakeVisible(voiceBank_);
    addAndMakeVisible(touchEffectBank_);
    addAndMakeVisible(effectBank_);
    addAndMakeVisible(auditionKeyboard_);
    addChildComponent(settingsOverlay_);

    if (auditionCallback_)
    {
        auditionKeyboard_.setKeyStateCallback(auditionCallback_);
    }

    upperControls_.setOnToggleKeyboard([this] { setKeyboardVisible(!keyboardVisible_); });
    upperControls_.setOnToggleSettings([this] { setSettingsVisible(!settingsVisible_); });
    upperControls_.setKeyboardShown(keyboardVisible_);
    upperControls_.setSettingsOpen(settingsVisible_);
}

void DX900MonoSynthPanel::setKeyboardVisible(bool visible)
{
    if (keyboardVisible_ == visible)
    {
        return;
    }

    keyboardVisible_ = visible;
    auditionKeyboard_.setVisible(visible);
    upperControls_.setKeyboardShown(visible);

    if (!visible && auditionCallback_)
    {
        auditionCallback_(-1, 0.0f);
    }

    resized();
    repaint();
}

void DX900MonoSynthPanel::setSettingsVisible(bool visible)
{
    if (settingsVisible_ == visible)
    {
        return;
    }

    settingsVisible_ = visible;
    settingsOverlay_.setVisible(visible);
    upperControls_.setSettingsOpen(visible);
    if (visible)
    {
        settingsOverlay_.toFront(true);
    }
    repaint();
}

void DX900MonoSynthPanel::setSafeAreaInsets(juce::BorderSize<int> insets)
{
    const juce::BorderSize<int> clamped(
        std::max(0, insets.getTop()),
        std::max(0, insets.getLeft()),
        std::max(0, insets.getBottom()),
        std::max(0, insets.getRight()));
    if (osSafeInsets_ == clamped)
    {
        return;
    }
    osSafeInsets_ = clamped;
    resized();
    repaint();
}

void DX900MonoSynthPanel::resized()
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty())
    {
        return;
    }

#if JUCE_IOS
    const int topSafe = std::max(osSafeInsets_.getTop(), 10);
#else
    const int topSafe = std::max(osSafeInsets_.getTop(), 6);
#endif
    const int leftSafe = std::max(0, osSafeInsets_.getLeft());
    const int rightSafe = std::max(0, osSafeInsets_.getRight());

    int bottomSafe = 0;
    int woodBottomSafe = 0;
    if (keyboardVisible_)
    {
#if JUCE_IOS
        const int minBottomSafe = std::clamp(static_cast<int>(std::lround(bounds.getHeight() * 0.042)), 26, 40);
#else
        const int minBottomSafe = std::clamp(static_cast<int>(std::lround(bounds.getHeight() * 0.036)), 20, 32);
#endif
        bottomSafe = (osSafeInsets_.getBottom() > 0)
            ? std::max(osSafeInsets_.getBottom() + 10, minBottomSafe)
            : minBottomSafe;
    }
    else
    {
        woodBottomSafe = std::max(0, osSafeInsets_.getBottom());
    }

    effectiveSafeInsets_ = juce::BorderSize<int>(
        topSafe,
        leftSafe,
        keyboardVisible_ ? bottomSafe : woodBottomSafe,
        rightSafe);

    const int usableH = std::max(200, bounds.getHeight() - topSafe - bottomSafe);
    int kbdH = 0;
    if (keyboardVisible_)
    {
        const int desiredKbdH = std::clamp(
            static_cast<int>(std::lround(static_cast<double>(bounds.getHeight()) * 0.325)),
            118,
            256);
        const int minPanelH = std::min(usableH - 108, 232);
        kbdH = std::clamp(desiredKbdH, 108, std::max(108, usableH - minPanelH));
    }

    const int panelAreaH = std::max(200, usableH - kbdH);
    const int minUpperH = keyboardVisible_
        ? std::min(114, static_cast<int>(std::lround(static_cast<double>(panelAreaH) * 0.45)))
        : 114;
    const int upperH = std::clamp(
        static_cast<int>(std::lround(static_cast<double>(panelAreaH) * (keyboardVisible_ ? 0.37 : 0.32))),
        minUpperH,
        keyboardVisible_ ? 215 : 230);
    const int woodTop = bounds.getY() + topSafe + upperH;
    const int woodH = std::max(80, panelAreaH - upperH);
    const int woodBottom = woodTop + woodH;

    upperControls_.setHorizontalSafeInsets(leftSafe, rightSafe);
    upperControls_.setBounds(bounds.getX(), bounds.getY() + topSafe, bounds.getWidth(), upperH);

    // 1. Upper-middle front panel deck: 2x8 16-voice matrix
    const int sideMargin = std::max(20, static_cast<int>(std::lround(bounds.getWidth() * 0.06)))
        + std::max(leftSafe, rightSafe);
    const int bankAreaW = std::max(160, bounds.getWidth() - 2 * sideMargin);
    const int usableWoodH = std::max(80, woodH - woodBottomSafe);

    const int maxVoiceCellFromW = std::max(8, (bankAreaW - 6) / VoiceMatrixBank::kColumns);
    const int naturalVoiceH = maxVoiceCellFromW * VoiceMatrixBank::kRows + 6;
    const int bankAreaH = std::max(56, std::min(static_cast<int>(std::lround(usableWoodH * 0.50)), naturalVoiceH));

    // Estimate total panel-deck vertical assembly so spare vertical height (e.g. Keyboard OFF / Portrait) centers naturally
    const float estVoiceCell = static_cast<float>(std::min(maxVoiceCellFromW, std::max(8, (bankAreaH - 6) / VoiceMatrixBank::kRows)));
    const float estSynthRule = 2.0f + std::clamp(estVoiceCell * 0.30f, 9.0f, 22.0f) + std::clamp(estVoiceCell * 0.24f, 8.0f, 20.0f);
    const int estEffCell = std::max(8, static_cast<int>(std::floor(estVoiceCell * static_cast<float>(VoiceMatrixBank::kColumns) / 9.0f)));
    const int estEffTotalH = estEffCell + EffectSwitchBank::skirtHeightForCell(estEffCell) + 2 * EffectSwitchBank::bezelPadForCell(estEffCell);
    const int estEffRule = std::clamp(static_cast<int>(std::lround(estVoiceCell * 0.40f)), 15, 30);
    const int estGroupH = bankAreaH + static_cast<int>(std::lround(estSynthRule)) + estEffTotalH + estEffRule;

    const int minTopPad = std::max(8, static_cast<int>(std::lround(usableWoodH * 0.045)));
    const int bottomMargin = std::max(6, static_cast<int>(std::lround(usableWoodH * 0.035))) + woodBottomSafe;
    const int spareVertical = std::max(0, usableWoodH - bottomMargin - minTopPad - estGroupH);
    const int bankTopOffset = minTopPad + spareVertical / 2;

    voiceBank_.setBounds(
        bounds.getX() + sideMargin,
        woodTop + bankTopOffset,
        bankAreaW,
        bankAreaH);

    // 2. Align upper controls & lower effect banks cleanly to the 2x8 voice bank span
    const auto voiceLocal = voiceBank_.getMatrixBounds();
    if (!voiceLocal.isEmpty())
    {
        const auto voiceInPanel = voiceLocal.translated(voiceBank_.getX(), voiceBank_.getY());
        upperControls_.setContentHorizontalRange(voiceInPanel.getX(), voiceInPanel.getRight());

        const float voiceCell = static_cast<float>(voiceInPanel.getWidth()) / static_cast<float>(VoiceMatrixBank::kColumns);
        const float synthLabelY = static_cast<float>(voiceInPanel.getBottom())
            + static_cast<float>(voiceBank_.getBezelPad())
            + std::clamp(voiceCell * 0.30f, 9.0f, 22.0f);

        const int effectsTop = static_cast<int>(std::lround(
            synthLabelY + std::clamp(voiceCell * 0.24f, 8.0f, 20.0f)));
        const int labelReserve = std::clamp(static_cast<int>(std::lround(voiceCell * 0.40f)), 15, 30);
        const int maxRowTotalH = std::max(28, woodBottom - bottomMargin - labelReserve - effectsTop);
        const int maxEffectCellFromH = static_cast<int>(std::floor(
            static_cast<double>(maxRowTotalH) / (1.0 + EffectSwitchBank::kSkirtOffRatio)));

        const int effectCell = std::max(
            8,
            std::min(voiceInPanel.getWidth() / 9, maxEffectCellFromH));
        const int pad = EffectSwitchBank::bezelPadForCell(effectCell);
        const int skirtH = EffectSwitchBank::skirtHeightForCell(effectCell);
        const int totalH = effectCell + skirtH + 2 * pad;

        const int touchW = 5 * effectCell + 2 * pad;
        const int effW = 3 * effectCell + 2 * pad;

        touchEffectBank_.setBounds(
            voiceInPanel.getX() - pad,
            effectsTop,
            touchW,
            totalH);
        effectBank_.setBounds(
            voiceInPanel.getRight() + pad - effW,
            effectsTop,
            effW,
            totalH);
    }

    if (keyboardVisible_)
    {
        auditionKeyboard_.setHorizontalSafeInsets(leftSafe, rightSafe);
        auditionKeyboard_.setBounds(
            bounds.getX(),
            woodBottom,
            bounds.getWidth(),
            kbdH);
    }

    settingsOverlay_.setSafeAreaInsets(effectiveSafeInsets_);
    settingsOverlay_.setBounds(bounds);
}

void DX900MonoSynthPanel::drawSectionRule(juce::Graphics& g,
                                          juce::Rectangle<int> rowInPanel,
                                          int bezelPad,
                                          float cellSize,
                                          const juce::String& title)
{
    if (rowInPanel.isEmpty())
    {
        return;
    }

    const float labelY = static_cast<float>(rowInPanel.getBottom())
        + static_cast<float>(bezelPad)
        + std::clamp(cellSize * 0.30f, 9.0f, 22.0f);

    const float fontSize = std::clamp(cellSize * 0.23f, 10.5f, 17.5f);
    juce::Font labelFont(juce::FontOptions(fontSize, juce::Font::bold));
    labelFont = labelFont.withExtraKerningFactor(0.08f);
    g.setFont(labelFont);

    juce::GlyphArrangement ga;
    ga.addLineOfText(labelFont, title, 0.0f, 0.0f);
    const float titleW = ga.getBoundingBox(0, -1, true).getWidth();
    const float gapPad = std::max(6.0f, fontSize * 0.55f);

    const float leftX = static_cast<float>(rowInPanel.getX()) + 3.0f;
    const float rightX = static_cast<float>(rowInPanel.getRight()) - 3.0f;
    const float centerX = static_cast<float>(rowInPanel.getCentreX());

    g.setColour(juce::Colour(0xFFEDE4D4));

    const float lineThickness = std::clamp(cellSize * 0.023f, 1.1f, 1.9f);
    const float leftLineEnd = centerX - 0.5f * titleW - gapPad;
    const float rightLineStart = centerX + 0.5f * titleW + gapPad;

    if (leftLineEnd > leftX + 4.0f)
    {
        g.drawLine(leftX, labelY, leftLineEnd, labelY, lineThickness);
    }
    if (rightX > rightLineStart + 4.0f)
    {
        g.drawLine(rightLineStart, labelY, rightX, labelY, lineThickness);
    }

    const auto titleRect = juce::Rectangle<float>(
        centerX - 0.5f * titleW - 4.0f,
        labelY - fontSize * 0.65f,
        titleW + 8.0f,
        fontSize * 1.3f);
    g.drawText(title, titleRect, juce::Justification::centred, false);
}

void DX900MonoSynthPanel::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty())
    {
        return;
    }

    g.fillAll(theme::panelBackground());

    const int topBezelH = upperControls_.getY() - bounds.getY();
    if (topBezelH > 0)
    {
        g.setColour(juce::Colour(0xFF161514));
        g.fillRect(bounds.getX(), bounds.getY(), bounds.getWidth(), topBezelH);
        g.setColour(juce::Colour(0xFF0A0908));
        g.drawLine(
            static_cast<float>(bounds.getX()),
            static_cast<float>(upperControls_.getY()) - 0.5f,
            static_cast<float>(bounds.getRight()),
            static_cast<float>(upperControls_.getY()) - 0.5f,
            1.0f);
    }

    if (keyboardVisible_ && auditionKeyboard_.getBottom() < bounds.getBottom())
    {
        const auto plinth = bounds.withTop(auditionKeyboard_.getBottom()).toFloat();
        juce::ColourGradient plinthGrad(
            juce::Colour(0xFF141110), plinth.getTopLeft(),
            juce::Colour(0xFF0E0C0B), plinth.getBottomLeft(),
            false);
        g.setGradientFill(plinthGrad);
        g.fillRect(plinth);

        const float leftW = auditionKeyboard_.leftCheekWidth();
        const float rightW = auditionKeyboard_.rightCheekWidth();
        const std::array<juce::Rectangle<float>, 2> cheeks = {
            plinth.withWidth(leftW),
            plinth.withLeft(plinth.getRight() - rightW)
        };
        for (const auto& cheek : cheeks)
        {
            if (cheek.isEmpty())
            {
                continue;
            }
            juce::ColourGradient cheekGrad(
                juce::Colour(0xFF3E190E), cheek.getTopLeft(),
                juce::Colour(0xFF250D07), cheek.getBottomLeft(),
                false);
            g.setGradientFill(cheekGrad);
            g.fillRect(cheek);
            g.setColour(juce::Colour(0xFF0A0605));
            g.drawRect(cheek, 1.0f);
        }

        g.setColour(juce::Colour(0x30FFFFFF));
        g.drawLine(plinth.getX(), plinth.getY() + 0.5f, plinth.getRight(), plinth.getY() + 0.5f, 1.0f);
        g.setColour(juce::Colour(0xFF0A0807));
        g.drawLine(plinth.getX(), plinth.getY() + 1.5f, plinth.getRight(), plinth.getY() + 1.5f, 1.0f);
    }

    const auto voiceLocal = voiceBank_.getMatrixBounds();
    if (!voiceLocal.isEmpty())
    {
        const auto voiceInPanel = voiceLocal.translated(voiceBank_.getX(), voiceBank_.getY());
        const float voiceCell = static_cast<float>(voiceInPanel.getWidth()) / static_cast<float>(VoiceMatrixBank::kColumns);
        drawSectionRule(g, voiceInPanel, voiceBank_.getBezelPad(), voiceCell, "SYNTHESIZER");
    }

    const auto touchLocal = touchEffectBank_.getRowBounds();
    if (!touchLocal.isEmpty())
    {
        const auto touchInPanel = touchLocal.translated(touchEffectBank_.getX(), touchEffectBank_.getY());
        drawSectionRule(
            g,
            touchInPanel,
            touchEffectBank_.getBezelPad(),
            static_cast<float>(touchEffectBank_.getCellSize()),
            "TOUCH EFFECT");
    }

    const auto effLocal = effectBank_.getRowBounds();
    if (!effLocal.isEmpty())
    {
        const auto effInPanel = effLocal.translated(effectBank_.getX(), effectBank_.getY());
        drawSectionRule(
            g,
            effInPanel,
            effectBank_.getBezelPad(),
            static_cast<float>(effectBank_.getCellSize()),
            "EFFECT");
    }
}

} // namespace dx900::synth::ui
