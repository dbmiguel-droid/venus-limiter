#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Curve.h"

using APVTS = juce::AudioProcessorValueTreeState;

class VenusProcessor : public juce::AudioProcessor
{
public:
    APVTS state { *this, nullptr, "VENUS", layout() };
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

    VenusProcessor() : AudioProcessor (BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        auto f = [&l] (const char* id, const char* name, float lo, float hi, float def)
        {
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                   juce::NormalisableRange<float> (lo, hi, 0.1f), def));
        };
        auto t = [&l] (const char* id, const char* name, bool def)
        {
            l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
        };
        f ("input", "Input", -6.0f, 12.0f, 0.0f);
        f ("effect", "Effect", 0.0f, 100.0f, 0.0f);
        f ("curve", "Curve", -50.0f, 50.0f, 0.0f);
        f ("output", "Output", -12.0f, 0.0f, 0.0f);
        t ("clip", "Clip 0 dB", true);
        t ("split", "Band Split", false);
        t ("in", "In", true);
        return l;
    }

    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }

    void prepareToPlay (double sr, int block) override
    {
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
        for (auto* flt : { &lowF, &highF })
        {
            flt->prepare (spec);
            flt->setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            flt->reset();
        }
        lowF.setCutoffFrequency (240.0f);
        highF.setCutoffFrequency ((float) juce::jmin (2400.0, sr * 0.45));
        for (auto* s : { &inG, &outG, &fx, &crv }) s->reset (sr, 0.02);
        setTargets();
        for (auto* s : { &inG, &outG, &fx, &crv }) s->setCurrentAndTargetValue (s->getTargetValue());
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        const auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buf.getNumSamples(), ch = juce::jmin (2, buf.getNumChannels());
        const bool clip = get ("clip") > 0.5f, split = get ("split") > 0.5f, on = get ("in") > 0.5f;
        setTargets();
        float pi = 0.0f, po = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const float gi = inG.getNextValue(), go = outG.getNextValue();
            const float w = fx.getNextValue(), c = crv.getNextValue();
            for (int k = 0; k < ch; ++k)
            {
                const float raw = buf.getSample (k, i);
                const float lim = clip ? 1.0f : 2.0f;
                const float x = juce::jlimit (-lim, lim, raw * gi);
                // Los filtros corren siempre para evitar clics al activar Band Split
                const float low = lowF.processSample (k, x);
                const float high = x - highF.processSample (k, x);
                const float wet = split ? inflate (low, c) + inflate (x - low - high, c) + inflate (high, c)
                                        : inflate (x, c);
                float y = (x + w * (wet - x)) * go;
                if (clip) y = juce::jlimit (-1.0f, 1.0f, y);
                if (! on) y = raw;
                buf.setSample (k, i, y);
                pi = juce::jmax (pi, std::abs (on ? x : raw));
                po = juce::jmax (po, std::abs (y));
            }
        }
        inPeak.store (juce::jmax (inPeak.load(), pi));
        outPeak.store (juce::jmax (outPeak.load(), po));
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VENUS LIMITER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* d, int size) override
    {
        if (auto xml = getXmlFromBinary (d, size))
            if (xml->hasTagName (state.state.getType()))
                state.replaceState (juce::ValueTree::fromXml (*xml));
    }

private:
    void setTargets()
    {
        inG.setTargetValue (juce::Decibels::decibelsToGain (get ("input")));
        outG.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
        fx.setTargetValue (get ("effect") / 100.0f);
        crv.setTargetValue (get ("curve"));
    }
    juce::dsp::StateVariableTPTFilter<float> lowF, highF;
    juce::SmoothedValue<float> inG, outG, fx, crv;
};

struct VenusLook : juce::LookAndFeel_V4
{
    const juce::Colour gold { 0xffd9b36c };
    VenusLook()
    {
        setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff24262e));
        setColour (juce::TextButton::buttonOnColourId, gold);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    }
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider&) override
    {
        auto r = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (8.0f);
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        juce::Path back, val;
        back.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, a1, true);
        val.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, ang, true);
        g.setColour (juce::Colour (0xff33353f));
        g.strokePath (back, juce::PathStrokeType (4.0f));
        g.setColour (gold);
        g.strokePath (val, juce::PathStrokeType (4.0f));
        const float k = rad - 8.0f;
        g.setGradientFill ({ juce::Colour (0xff4a4d59), c.x, c.y - k, juce::Colour (0xff15161b), c.x, c.y + k, false });
        g.fillEllipse (c.x - k, c.y - k, k * 2.0f, k * 2.0f);
        g.setColour (juce::Colours::white);
        g.drawLine ({ c.getPointOnCircumference (k * 0.4f, ang), c.getPointOnCircumference (k * 0.9f, ang) }, 3.0f);
    }
};

class VenusEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VenusEditor (VenusProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&look);
        const char* ids[] = { "input", "effect", "curve", "output" };
        for (int i = 0; i < 4; ++i)
        {
            auto& s = knobs[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
            addAndMakeVisible (s);
            sa[i] = std::make_unique<APVTS::SliderAttachment> (p.state, ids[i], s);
        }
        const char* bids[] = { "in", "clip", "split" };
        const char* names[] = { "IN", "CLIP 0 dB", "BAND SPLIT" };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (names[i]);
            b.setClickingTogglesState (true);
            addAndMakeVisible (b);
            ba[i] = std::make_unique<APVTS::ButtonAttachment> (p.state, bids[i], b);
        }
        setSize (640, 340);
        startTimerHz (30);
    }
    ~VenusEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill ({ juce::Colour (0xff20222b), 0.0f, 0.0f, juce::Colour (0xff0c0d11), 0.0f, 340.0f, false });
        g.fillAll();
        g.setColour (look.gold);
        g.setFont (juce::Font (juce::FontOptions (28.0f, juce::Font::bold)));
        g.drawText ("VENUS LIMITER", 0, 14, getWidth(), 34, juce::Justification::centred);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (6.0f), 10.0f, 1.5f);

        const char* labels[] = { "INPUT", "EFFECT", "CURVE", "OUTPUT" };
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        for (int i = 0; i < 4; ++i)
            g.drawText (labels[i], 70 + i * 125, 80, 125, 20, juce::Justification::centred);

        drawMeter (g, 28, inLevel, "IN");
        drawMeter (g, getWidth() - 46, outLevel, "OUT");
    }
    void resized() override
    {
        for (int i = 0; i < 4; ++i) knobs[i].setBounds (70 + i * 125, 105, 125, 140);
        for (int i = 0; i < 3; ++i) buttons[i].setBounds (140 + i * 125, 275, 110, 32);
    }

private:
    void drawMeter (juce::Graphics& g, int x, float level, const char* name)
    {
        const float db = juce::Decibels::gainToDecibels (level, -48.0f);
        const int lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * 24.0f);
        for (int i = 0; i < 24; ++i)
        {
            auto col = i >= 22 ? juce::Colours::red : i >= 18 ? juce::Colours::orange : juce::Colours::limegreen;
            g.setColour (i < lit ? col : col.withAlpha (0.12f));
            g.fillRect (x, 270 - i * 8, 18, 6);
        }
        g.setColour (juce::Colours::white);
        g.drawText (name, x - 8, 284, 34, 18, juce::Justification::centred);
    }
    void timerCallback() override
    {
        inLevel = juce::jmax (proc.inPeak.exchange (0.0f), inLevel * 0.85f);
        outLevel = juce::jmax (proc.outPeak.exchange (0.0f), outLevel * 0.85f);
        repaint();
    }

    VenusProcessor& proc;
    VenusLook look;
    juce::Slider knobs[4];
    juce::TextButton buttons[3];
    std::unique_ptr<APVTS::SliderAttachment> sa[4];
    std::unique_ptr<APVTS::ButtonAttachment> ba[3];
    float inLevel = 0.0f, outLevel = 0.0f;
};

juce::AudioProcessorEditor* VenusProcessor::createEditor() { return new VenusEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VenusProcessor(); }
