// An offline host for the shipping formats. All signals are generated here.
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace juce;
static void require(bool value, const String& why) {
    if (!value) throw std::runtime_error(why.toStdString());
}

struct Transport final : AudioPlayHead {
    int64 cursor = 0;
    Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setIsPlaying(true);
        info.setTimeInSamples(cursor);
        info.setTimeInSeconds(cursor / 48000.);
        info.setBpm(207.);
        info.setPpqPosition(cursor * 207. / (48000. * 60));
        info.setTimeSignature(TimeSignature{4, 4});
        return info;
    }
};

int main(int argc, char** argv) try {
    require(argc == 2, "Pass a VST3 path or AU identifier");
    ScopedJuceInitialiser_GUI gui;
    Transport transport;
    AudioPluginFormatManager formats;
   #if JUCE_MAC
    if (String(argv[1]).startsWith("AudioUnit:"))
        formats.addFormat(std::make_unique<AudioUnitPluginFormat>());
    else
   #endif
        formats.addFormat(std::make_unique<VST3PluginFormat>());
    OwnedArray<PluginDescription> types;
    formats.getFormat(0)->findAllTypesForFile(types, String(argv[1]));
    require(types.size() == 1, "Expected one plug-in");
    auto& d = *types[0];
    std::cout << d.name << " " << d.version << " " << d.pluginFormatName << std::endl;
    require(!d.isInstrument && d.name.contains("Fusion") && d.version == "1.0.0", "Product metadata");
    String error;
    auto fx = formats.createPluginInstance(d, 48000, 256, error);
    require(fx != nullptr, "Load failed " + error);
    auto layout = fx->getBusesLayout();
    std::cout << "Input buses " << layout.inputBuses.size() << " Output buses "
              << layout.outputBuses.size() << " MIDI " << int(fx->acceptsMidi()) << std::endl;
    require(layout.inputBuses.size() == 2 && layout.outputBuses.size() == 1, "Sidechain bus missing");
    layout.inputBuses.getReference(0) = layout.inputBuses.getReference(1) =
        layout.outputBuses.getReference(0) = AudioChannelSet::stereo();
    require(fx->setBusesLayout(layout), "Could not enable the stereo key");
    fx->setPlayHead(&transport);
    fx->setNonRealtime(true);
    fx->setRateAndBufferSizeDetails(48000, 256);
    fx->prepareToPlay(48000, 256);
    require(fx->getTotalNumInputChannels() == 4 && fx->getTotalNumOutputChannels() == 2, "Audio layout");
    require(fx->hasEditor(), "Editor missing");
    for (int i = 0; i < 2; ++i) {
        std::unique_ptr<AudioProcessorEditor> editor(fx->createEditorAndMakeActive());
        require(editor && editor->getWidth() >= 880 && editor->getHeight() >= 580, "Editor bounds");
        std::cout << "Editor " << editor->getWidth() << " x " << editor->getHeight() << std::endl;
        fx->editorBeingDeleted(editor.get());
    }
    auto set = [&](String label, float value) {
        for (auto* p : fx->getParameters()) {
            if (p->getName(64) != label) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost(value);
            p->endChangeGesture();
            return;
        }
        throw std::runtime_error("Missing parameter " + label.toStdString());
    };
    constexpr int frames = 14592;
    std::vector<float> results;
    auto render = [&](bool key, bool active, bool midi = false) {
        fx->reset();
        int changed = 0;
        std::vector<float> output;
        const std::array<int, 6> blocks{256, 113, 127, 3, 224, 64};
        for (int start = 0, index = 0; start < frames; ++index) {
            transport.cursor = start;
            int n = std::min(frames - start, blocks[size_t(index) % blocks.size()]);
            AudioBuffer<float> buffer(4, n);
            MidiBuffer events;
            if (midi && start == 0) events.addEvent(MidiMessage::noteOn(1, 36, 0.9f), 0);
            AudioBuffer<float> original(2, n);
            for (int j = 0; j < n; ++j) {
                const double t = (start + j) / 48000.;
                const double dt = t - 15. / 207.;
                const float wave = float(.20 * std::cos(MathConstants<double>::twoPi * 55 * dt + .27));
                for (int c = 0; c < 2; ++c) {
                    const float x = dt < 0 ? 0.f : -wave * (c ? .88f : .91f) * float(std::min(1., dt / .0007));
                    original.setSample(c, j, x);
                    buffer.setSample(c, j, x);
                    buffer.setSample(c + 2, j, key && t < .135 ? (start + j < 2 ? .25f : wave) : 0.f);
                }
            }
            fx->processBlock(buffer, events);
            require(fx->getLatencySamples() == 0, "Unexpected PDC");
            for (int j = 0; j < n; ++j) for (int c = 0; c < 2; ++c) {
                const float y = buffer.getSample(c, j);
                require(std::isfinite(y) && std::abs(y) < 1.f, "Unsafe output");
                if (y != original.getSample(c, j)) {
                    require(active && start + j < 48000 * 30. / 207., "Unexpected edit outside B1");
                    ++changed;
                }
                output.push_back(y);
            }
            start += n;
        }
        std::cout << "Key " << key << " MIDI " << midi << " modified samples " << changed << std::endl;
        require(!active || changed > 500, "Expected an audible change");
        results.insert(results.end(), output.begin(), output.end());
        return output;
    };
    render(true, false);  // empty initial curve
    set("Phase Centre", 20.f / 105.f);
    set("Phase Width Unit", 1.f);
    set("Phase Radius", 2.5f / 23.5f);
    set("Phase", .5f);
    set("Phase Angle", .75f);
    set("Phase Mix", 1.f);
    render(false, false);
    auto reference = render(true, true);
    MemoryBlock state;
    fx->getStateInformation(state);
    require(state.getSize() > 0, "Missing state");
    set("Phase", 0.f);
    render(true, false);
    fx->setStateInformation(state.getData(), int(state.getSize()));
    require(render(true, true) == reference, "State recall differs");
    set("Phase", 1.f);
    render(true, true);
    set("Phase", 0.f);
    set("Space", 1.f);
    set("Space Amount", 1.f);
    render(true, true);
    set("Space", 0.f);
    set("Phase", .5f);
    set("Trigger", .5f);
    render(false, true, true);
    fx->releaseResources();
    fx->setPlayHead(nullptr);
    auto target = File::getCurrentWorkingDirectory().getChildFile(d.pluginFormatName + ".f32");
    require(target.replaceWithData(results.data(), results.size() * sizeof(float)), "Render output");
    std::cout << "PASS" << std::endl;
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
