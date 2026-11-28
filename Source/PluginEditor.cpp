#include "PluginEditor.h"

namespace
{
const juce::Colour kBg1 (0xff0b0c10), kBg2 (0xff171922), kGold (0xffd4af6a), kGoldDim (0xff8a7340),
                   kText (0xffe9e4d8), kAlert (0xffff6b5e);
}

DePlosiveEditor::GoldLookAndFeel::GoldLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, kGold);
}

void DePlosiveEditor::GoldLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                                     float a0, float a1, juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (8.f);
    const float d = std::min (r.getWidth(), r.getHeight()), cx = r.getCentreX(), cy = r.getCentreY(), rad = d * 0.5f;
    const float ang = a0 + pos * (a1 - a0);

    g.setGradientFill (juce::ColourGradient (kBg2.brighter (0.1f), cx, cy - rad, kBg1, cx, cy + rad, false));
    g.fillEllipse (cx - rad, cy - rad, d, d);

    juce::Path track, val;
    track.addCentredArc (cx, cy, rad - 3, rad - 3, 0, a0, a1, true);
    val.addCentredArc   (cx, cy, rad - 3, rad - 3, 0, a0, ang, true);
    g.setColour (kGoldDim.withAlpha (0.35f)); g.strokePath (track, juce::PathStrokeType (3.f));
    g.setColour (kGold);                       g.strokePath (val,   juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path tick; tick.addRoundedRectangle (-1.5f, -rad + 9, 3.f, rad * 0.34f, 1.5f);
    g.setColour (kText); g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (cx, cy));
}

void DePlosiveEditor::GoldLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (2.f);
    g.setColour (b.getToggleState() ? kGold : kBg2);
    g.fillRoundedRectangle (r, 8.f);
    g.setColour (kGoldDim); g.drawRoundedRectangle (r, 8.f, 1.2f);
    g.setColour (b.getToggleState() ? kBg1 : kText);
    g.setFont (juce::FontOptions (14.f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

DePlosiveEditor::DePlosiveEditor (DePlosiveAudioProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    auto setup = [this] (Knob& k, const char* id, const char* name)
    {
        k.label.setText (name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (juce::FontOptions (13.f, juce::Font::bold));
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        addAndMakeVisible (k.slider); addAndMakeVisible (k.label);
        k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    };
    setup (cut, "cut", "CUT FREQ"); setup (sens, "sens", "AI SENSITIVITY"); setup (depth, "depth", "DEPTH");
    setup (release, "release", "RELEASE"); setup (mix, "mix", "MIX");
    addAndMakeVisible (listen);
    listenAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "listen", listen);

    constrainer.setMinimumSize (560, 400); constrainer.setFixedAspectRatio (1.5);
    setConstrainer (&constrainer); setResizable (true, true);
    setSize (720, 480);
    startTimerHz (30);
}

DePlosiveEditor::~DePlosiveEditor() { setLookAndFeel (nullptr); }

void DePlosiveEditor::timerCallback()
{
    probHist[(size_t) histPos] = proc.getProbability();
    redHist[(size_t) histPos]  = proc.getReductionDb();
    histPos = (histPos + 1) % kHist;
    repaint();
}

void DePlosiveEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (kBg2, 0, 0, kBg1, 0, (float) getHeight(), false));
    g.fillAll();

    auto b = getLocalBounds().reduced (24);
    g.setColour (kGold);
    g.setFont (juce::FontOptions ((float) getHeight() * 0.07f, juce::Font::bold));
    g.drawText ("DePlosive AI", b.removeFromTop (getHeight() / 11), juce::Justification::centredLeft);
    g.setColour (kGoldDim);
    g.setFont (juce::FontOptions (13.f));
    g.drawText (juce::String::fromUTF8 ("AI plosive remover  -  \xe0\xb8\xa5\xe0\xb8\x9a\xe0\xb9\x80\xe0\xb8\xaa\xe0\xb8\xb5\xe0\xb8\xa2\xe0\xb8\x87\xe0\xb8\xa5\xe0\xb8\xa1\xe0\xb8\x81\xe0\xb8\xa3\xe0\xb8\xb0\xe0\xb9\x81\xe0\xb8\x97\xe0\xb8\x81\xe0\xb9\x84\xe0\xb8\xa1\xe0\xb9\x82\xe0\xb8\x84\xe0\xb8\xa3\xe0\xb9\x82\xe0\xb8\x9f\xe0\xb8\x99  (\xe0\xb8\x9e \xe0\xb8\x9b \xe0\xb8\x9a \xe0\xb8\x95)"),
                b.removeFromTop (20), juce::Justification::centredLeft);

    // detector graph
    auto gr = getLocalBounds().reduced (24).withTrimmedTop (getHeight() / 11 + 28).removeFromTop (getHeight() / 5).toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (gr, 8.f);
    juce::Path pp, rp;
    for (int i = 0; i < kHist; ++i)
    {
        const auto idx = (size_t) ((histPos + i) % kHist);
        const float x = gr.getX() + gr.getWidth() * (float) i / (kHist - 1);
        const float yp = gr.getBottom() - 4 - (gr.getHeight() - 8) * probHist[idx];
        const float yr = gr.getBottom() - 4 - (gr.getHeight() - 8) * juce::jlimit (0.f, 1.f, redHist[idx] / 36.f);
        i == 0 ? pp.startNewSubPath (x, yp) : pp.lineTo (x, yp);
        i == 0 ? rp.startNewSubPath (x, yr) : rp.lineTo (x, yr);
    }
    g.setColour (kGold.withAlpha (0.85f));  g.strokePath (pp, juce::PathStrokeType (1.6f));
    g.setColour (kAlert.withAlpha (0.9f));  g.strokePath (rp, juce::PathStrokeType (1.6f));
    g.setColour (kText.withAlpha (0.6f)); g.setFont (juce::FontOptions (11.f));
    g.drawText ("gold = AI plosive probability    red = gain reduction", gr.reduced (8, 3), juce::Justification::topLeft);
    g.setColour (kText);
    g.drawText (juce::String (proc.getReductionDb(), 1) + " dB", gr.reduced (8, 3), juce::Justification::topRight);
}

void DePlosiveEditor::resized()
{
    auto b = getLocalBounds().reduced (24).withTrimmedTop (getHeight() / 11 + 28 + getHeight() / 5 + 12);
    auto lis = b.removeFromBottom (36);
    listen.setBounds (lis.withSizeKeepingCentre (juce::jmin (320, lis.getWidth()), 32));

    const int w = b.getWidth() / 5;
    Knob* ks[] = { &cut, &sens, &depth, &release, &mix };
    for (auto* k : ks)
    {
        auto c = b.removeFromLeft (w);
        k->label.setBounds (c.removeFromTop (20));
        k->slider.setBounds (c);
    }
}
