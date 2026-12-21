#include "dsp/DX900MonoSynthTypes.hpp"
#include "plugin/DX900MonoSynthEditor.hpp"
#include "plugin/DX900MonoSynthParams.hpp"
#include "plugin/DX900MonoSynthProcessor.hpp"

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

namespace
{

void savePng(const juce::Image& image, const std::filesystem::path& outPath)
{
    juce::File file(outPath.string());
    if (file.existsAsFile())
    {
        file.deleteFile();
    }
    juce::FileOutputStream stream(file);
    if (!stream.openedOk())
    {
        throw std::runtime_error("Failed to open output PNG: " + outPath.string());
    }
    juce::PNGImageFormat png;
    if (!png.writeImageToStream(image, stream))
    {
        throw std::runtime_error("Failed to encode PNG: " + outPath.string());
    }
}

juce::Image renderEditorHiDpi(juce::AudioProcessorEditor& editor, int scaleFactor)
{
    const int w = editor.getWidth();
    const int h = editor.getHeight();
    juce::Image img(juce::Image::RGB, w * scaleFactor, h * scaleFactor, true);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(static_cast<float>(scaleFactor)));
    editor.paintEntireComponent(g, true);
    return img;
}

void setVoice(dx900::synth::plugin::DX900MonoSynthProcessor& proc, dx900::synth::dsp::VoiceId voice)
{
    proc.setCurrentProgram(static_cast<int>(voice));
}

void setBoolParam(dx900::synth::plugin::DX900MonoSynthProcessor& proc, const char* id, bool val)
{
    if (auto* p = proc.apvts().getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1(val ? 1.0f : 0.0f));
    }
}

void setFloatParam(dx900::synth::plugin::DX900MonoSynthProcessor& proc, const char* id, float val)
{
    if (auto* p = proc.apvts().getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1(val));
    }
}

} // namespace

int main(int argc, char* argv[])
{
    const std::filesystem::path outDir = (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::path("ui_previews");
    std::filesystem::create_directories(outDir);

    const juce::ScopedJuceInitialiser_GUI guiInit;

    dx900::synth::plugin::DX900MonoSynthProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorAndMakeActive());
    if (editor == nullptr)
    {
        std::cerr << "Editor creation failed\n";
        return 1;
    }

    editor->setSize(980, 700);
    constexpr int kScale = 2;

    try
    {
        auto* dxEditor = dynamic_cast<dx900::synth::plugin::DX900MonoSynthEditor*>(editor.get());
        if (dxEditor == nullptr)
        {
            std::cerr << "Unexpected editor type\n";
            return 1;
        }

        // 0. Default Desktop state (980x760, Keyboard ON & OFF)
        editor->setSize(980, 760);
        dxEditor->panel().setSafeAreaInsets({});
        dxEditor->panel().setKeyboardVisible(true);
        dxEditor->panel().setSettingsVisible(false);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_desktop_kbd_on_default.png");

        setVoice(proc, dx900::synth::dsp::VoiceId::Violin);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kTranspose, 2.0f); // UP
        setFloatParam(proc, dx900::synth::plugin::param_ids::kVolume, 0.78f);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kBrilliance, 0.48f);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kPortamento, 0.62f);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kTouchDown, true);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kTouchVibrato, true);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kTouchWow, true);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kHold, true);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kSustain, true);

        setBoolParam(proc, dx900::synth::plugin::param_ids::kSeWind, true);
        setBoolParam(proc, dx900::synth::plugin::param_ids::kSeAstro, true);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kSeVolume, 0.78f);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kSeCutoff, 0.55f);
        setFloatParam(proc, dx900::synth::plugin::param_ids::kSeLfoSpeed, 0.30f);

        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_desktop_kbd_on.png");

        dxEditor->panel().setKeyboardVisible(false);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_desktop_kbd_off.png");

        // 0b. Desktop Settings Overlay (980x760)
        dxEditor->panel().setKeyboardVisible(true);
        dxEditor->panel().setSettingsVisible(true);
        editor->setSize(980, 760);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_desktop_settings.png");
        dxEditor->panel().setSettingsVisible(false);

        // 1. iPad Landscape (1194x834) with simulated OS safe area {24, 0, 20, 0}
        dxEditor->panel().setSafeAreaInsets(juce::BorderSize<int>(24, 0, 20, 0));
        dxEditor->panel().setKeyboardVisible(true);
        editor->setSize(1194, 834);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_ipad_landscape_kbd_on.png");

        dxEditor->panel().setKeyboardVisible(false);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_ipad_landscape_kbd_off.png");

        // 2. iPad Portrait (820x1180) with simulated OS safe area {24, 0, 20, 0}
        dxEditor->panel().setKeyboardVisible(true);
        editor->setSize(820, 1180);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_ipad_portrait_kbd_on.png");

        // 3. Compact AUv3 / Split View (540x460)
        dxEditor->panel().setSafeAreaInsets({});
        dxEditor->panel().setKeyboardVisible(true);
        editor->setSize(540, 460);
        savePng(renderEditorHiDpi(*editor, kScale), outDir / "ui_compact_auv3.png");
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }

    std::cout << "Exported UI previews to " << outDir << "\n";
    return 0;
}
