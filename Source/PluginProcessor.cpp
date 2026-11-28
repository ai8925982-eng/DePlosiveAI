#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DePlosiveAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "cut", 1 },   "Cut Frequency",
                 NormalisableRange<float> (40.f, 500.f, 1.f, 0.5f), 160.f, AudioParameterFloatAttributes().withLabel ("Hz")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sens", 1 },  "AI Sensitivity",
                 NormalisableRange<float> (0.f, 1.f, 0.01f), 0.5f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Reduction Depth",
                 NormalisableRange<float> (0.f, 36.f, 0.1f), 18.f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                 NormalisableRange<float> (10.f, 300.f, 1.f, 0.6f), 60.f, AudioParameterFloatAttributes().withLabel ("ms")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 },   "Mix",
                 NormalisableRange<float> (0.f, 1.f, 0.01f), 1.f));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "listen", 1 }, "Listen (removed sound)", false));
    return { p.begin(), p.end() };
}

DePlosiveAudioProcessor::DePlosiveAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool DePlosiveAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && o == l.getMainInputChannelSet();
}

void DePlosiveAudioProcessor::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    setLatencySamples (engine.latencySamples());
}

void DePlosiveAudioProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buf.getNumSamples();
    const int ch = buf.getNumChannels();

    engine.setParams (*apvts.getRawParameterValue ("cut"),   *apvts.getRawParameterValue ("sens"),
                      *apvts.getRawParameterValue ("depth"), *apvts.getRawParameterValue ("release"),
                      *apvts.getRawParameterValue ("mix"),   *apvts.getRawParameterValue ("listen") > 0.5f);

    engine.process (buf.getWritePointer (0), ch > 1 ? buf.getWritePointer (1) : nullptr, n);
}

juce::AudioProcessorEditor* DePlosiveAudioProcessor::createEditor() { return new DePlosiveEditor (*this); }

void DePlosiveAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DePlosiveAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DePlosiveAudioProcessor(); }
