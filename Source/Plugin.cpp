#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/Preamp.h"

using APVTS = juce::AudioProcessorValueTreeState;

static APVTS::ParameterLayout layout() {
    APVTS::ParameterLayout l;
    auto f = [&] (const char* id, const char* name, float lo, float hi, float def) {
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi), def)); };
    auto b = [&] (const char* id, const char* name, bool def) {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    b ("on", "Preamp On", true); b ("mic", "Mic (+12 dB)", false); b ("hpfOn", "HPF", true); b ("noise", "Analog Noise", false);
    f ("input", "Input Gain (dB)", -20, 20, 0); f ("output", "Output Gain (dB)", -20, 20, 0);
    f ("drive", "Analog Drive", 0, 1, 0.25f); f ("trafo", "Transformer Color", 0, 1, 0.3f);
    f ("harm", "Harmonic Saturation", 0, 1, 0.5f); f ("even", "Even Harmonics", 0, 1, 0.3f);
    f ("low", "Low Character (dB)", -6, 6, 0); f ("high", "High Character (dB)", -6, 6, 0);
    f ("hpfHz", "HPF Freq (Hz)", 20, 300, 80);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "os", 1 }, "Oversampling",
             juce::StringArray { "1x", "2x", "4x", "8x" }, 2));
    return l;
}

class MixVocal final : public juce::AudioProcessor {
public:
    MixVocal() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                  .withOutput ("Out", juce::AudioChannelSet::stereo())),
                 state (*this, nullptr, "MIXVOCAL", layout()) {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override {
        const auto o = l.getMainOutputChannelSet();
        return o == l.getMainInputChannelSet() && (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo());
    }
    void prepareToPlay (double sr, int block) override {
        maxBlock = juce::jmax (1, block);
        work.setSize (2, maxBlock);
        pull();
        preamp.prepare ({ sr, (juce::uint32) maxBlock, (juce::uint32) getTotalNumOutputChannels() });
        setLatencySamples (preamp.latency());
    }
    void releaseResources() override {}
    bool supportsDoublePrecisionProcessing() const override { return true; }

    void processBlock (juce::AudioBuffer<double>& buf, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals nd; pull();
        juce::dsp::AudioBlock<double> all (buf);
        for (size_t pos = 0; pos < all.getNumSamples(); pos += (size_t) maxBlock)   // bloques mayores que lo anunciado
            preamp.process (all.getSubBlock (pos, juce::jmin ((size_t) maxBlock, all.getNumSamples() - pos)));
    }
    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals nd; pull();
        const int chans = juce::jmin (2, buf.getNumChannels());
        for (int pos = 0; pos < buf.getNumSamples(); pos += maxBlock) {
            const int n = juce::jmin (maxBlock, buf.getNumSamples() - pos);
            for (int c = 0; c < chans; ++c)
                for (int i = 0; i < n; ++i) work.setSample (c, i, buf.getSample (c, pos + i));
            preamp.process (juce::dsp::AudioBlock<double> (work).getSubsetChannelBlock (0, (size_t) chans).getSubBlock (0, (size_t) n));
            for (int c = 0; c < chans; ++c)
                for (int i = 0; i < n; ++i) buf.setSample (c, pos + i, (float) work.getSample (c, i));
        }
    }

    // Editor genérico provisional: la interfaz definitiva es la fase 7
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MIX VOCAL"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& d) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* d, int n) override {
        if (auto xml = getXmlFromBinary (d, n))
            if (xml->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*xml));
    }
private:
    void pull() {
        auto v = [this] (const char* id) { return (double) state.getRawParameterValue (id)->load(); };
        preamp.params = { v ("on") > 0.5, v ("mic") > 0.5, v ("hpfOn") > 0.5, v ("noise") > 0.5,
                          v ("input"), v ("output"), v ("drive"), v ("trafo"), v ("harm"), v ("even"),
                          v ("low"), v ("high"), v ("hpfHz"), (int) v ("os") };
    }
    APVTS state;
    mv::Preamp preamp;
    juce::AudioBuffer<double> work;
    int maxBlock = 512;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MixVocal(); }
