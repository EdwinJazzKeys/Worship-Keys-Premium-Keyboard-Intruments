#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// Sound folder names. User 1-4 are free slots for your own instruments.
static const StringArray sounds { "Nord Stage Piano","Rhodes EP","Warm Pad","Strings Pad","Bright Grand Piano","Vintage EP",
 "Heavenly Pad","Cinematic Strings","Classic Rhodes","Suitcase EP","Warm Synth Pad","Soft Strings","Soft Piano","Ambient EP",
 "Atmospheric Pad","Ethereal Strings","Grand Piano","Soft Rhodes","Deep Ambient Pad","Cinematic Atmosphere","Electric Piano",
 "Warm Strings","Legato Strings","Church Organ","Ambient Pad","Warm Synth","Atmospheric Synth Pad","User 1","User 2","User 3","User 4" };
static const StringArray presetNames { "Worship Piano 1","Worship Piano 2","Worship Electric","Worship Pad 1","Worship Pad 2","Worship Strings","Worship Organ","Worship Synth" };
static const int presetSounds[8][4] { {0,1,2,3},{4,5,6,7},{8,9,10,11},{12,13,14,15},{16,17,18,19},{16,20,21,22},{16,20,23,24},{16,20,25,26} };
static const float freqs[10] { 31,62,125,250,500,1000,2000,4000,8000,16000 };

class Processor : public AudioProcessor, private Timer
{
public:
    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        auto f = [&](String id, float lo, float hi, float d) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, id, lo, hi, d)); };
        auto c = [&](String id, StringArray s, int d) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, id, s, d)); };
        auto b = [&](String id) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, id, true)); };
        const float db[4] { -3, -6, -8, -10 };
        for (int i = 0; i < 4; ++i) { c ("sound" + String (i), sounds, i); f ("vol" + String (i), -60, 6, db[i]); }
        for (int i = 0; i < 10; ++i) f ("geq" + String (i), -12, 12, 0);
        f ("master", -60, 6, -6);
        b ("revOn"); c ("revType", { "Hall","Room","Church","Cathedral","Ambient","Large Hall" }, 0); f ("revAmt", 0, 1, .3f);
        b ("dlyOn"); c ("dlyType", { "1/4 Note","1/8 Note","1/4 Dotted","1/8 Dotted","Stereo Delay" }, 0); f ("dlyAmt", 0, 1, .15f);
        b ("eqOn"); c ("eqType", { "Modern","Warm","Bright" }, 0); f ("eqAmt", 0, 1, .3f);
        b ("panOn"); f ("pan", -1, 1, 0);
        b ("filOn"); c ("filType", { "Low Pass","High Pass","Band Pass" }, 0); f ("cutoff", 0, 1, 1); f ("reso", .3f, 6, .7f);
        b ("envOn"); f ("attack", .001f, 5, .005f); f ("decay", .01f, 5, 1); f ("sustain", 0, 1, 1); f ("release", .01f, 8, .6f);
        return l;
    }

    Processor() : AudioProcessor (BusesProperties().withOutput ("Out", AudioChannelSet::stereo())), state (*this, nullptr, "WK", layout())
    {
        formats.registerBasicFormats();
        for (auto& s : synth) for (int i = 0; i < 24; ++i) s.addVoice (new SamplerVoice());
        for (auto& s : sounds) folder().getChildFile (s).createDirectory();
        timerCallback(); startTimerHz (10);
    }
    ~Processor() override { stopTimer(); }

    static File folder() { return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Worship Keys/Samples"); }
    float get (const String& id) const { return state.getRawParameterValue (id)->load(); }
    void set (const String& id, float v) { auto* p = state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }
    void applyPreset (int n)
    {
        for (auto* p : getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
        for (int i = 0; i < 4; ++i) set ("sound" + String (i), (float) presetSounds[n][i]);
        if (n == 3 || n == 4 || n == 5) { set ("attack", .4f); set ("release", 2.5f); set ("revAmt", .5f); }
        state.state.setProperty ("preset", n, nullptr);
    }

    // Message thread only: file loading never happens in the audio callback.
    void load (int layer, int sound)
    {
        std::map<int, File> files; // file name = MIDI root note, e.g. 60.wav
        for (auto& f : folder().getChildFile (sounds[sound]).findChildFiles (File::findFiles, false, "*.wav"))
            files[f.getFileNameWithoutExtension().getIntValue()] = f;
        ReferenceCountedArray<SynthesiserSound> fresh;
        for (auto it = files.begin(); it != files.end(); ++it)
        {
            auto next = std::next (it);
            int lo = it == files.begin() ? 0 : (std::prev (it)->first + it->first) / 2 + 1;
            int hi = next == files.end() ? 127 : (it->first + next->first) / 2;
            BigInteger notes; notes.setRange (lo, hi - lo + 1, true);
            if (std::unique_ptr<AudioFormatReader> r { formats.createReaderFor (it->second) })
                fresh.add (new SamplerSound (it->second.getFileName(), *r, notes, it->first, .005, .6, 30.0));
        }
        synth[layer].clearSounds();
        for (auto* s : fresh) synth[layer].addSound (s);
    }
    void timerCallback() override
    {
        for (int i = 0; i < 4; ++i)
            if (int s = (int) get ("sound" + String (i)); s != loaded[i]) load (i, loaded[i] = s);
    }

    void prepareToPlay (double sr, int n) override
    {
        rate = sr; dsp::ProcessSpec spec { sr, (uint32) n, 2 };
        for (auto& s : synth) s.setCurrentPlaybackSampleRate (sr);
        temp.setSize (2, n);
        for (int i = 0; i < 12; ++i) { *eq[i].state = dsp::IIR::ArrayCoefficients<float>::makePeakFilter (sr, 1000.f, 1.f, 1.f); eq[i].prepare (spec); }
        filter.prepare (spec); reverb.prepare (spec);
        delay.setMaximumDelayInSamples ((int) (sr * 4)); delay.prepare (spec);
    }
    void releaseResources() override {}

    void processBlock (AudioBuffer<float>& out, MidiBuffer& midi) override
    {
        ScopedNoDenormals nd; const int n = out.getNumSamples(); out.clear();
        keys.processNextMidiBuffer (midi, 0, n, true);
        const bool env = get ("envOn") > .5f;
        ADSR::Parameters a { env ? get ("attack") : .002f, env ? get ("decay") : .1f, env ? get ("sustain") : 1.f, env ? get ("release") : .15f };
        for (int l = 0; l < 4; ++l)
        {
            for (int i = 0; i < synth[l].getNumSounds(); ++i)
                if (auto* s = dynamic_cast<SamplerSound*> (synth[l].getSound (i).get())) s->setEnvelopeParameters (a);
            temp.setSize (2, n, false, false, true); temp.clear();
            synth[l].renderNextBlock (temp, midi, 0, n);
            for (int ch = 0; ch < 2; ++ch) out.addFrom (ch, 0, temp, ch, 0, n, Decibels::decibelsToGain (get ("vol" + String (l)), -60.f));
        }
        dsp::AudioBlock<float> block (out); dsp::ProcessContextReplacing<float> ctx (block);
        if (get ("filOn") > .5f)
        {
            filter.setType ((dsp::StateVariableTPTFilterType) std::array<int, 3> { 0, 2, 1 }[(size_t) get ("filType")]);
            filter.setCutoffFrequency (jmin ((float) rate * .45f, 20.f * std::pow (1000.f, get ("cutoff"))));
            filter.setResonance (get ("reso")); filter.process (ctx);
        }
        using C = dsp::IIR::ArrayCoefficients<float>;
        for (int i = 0; i < 10; ++i)
        {
            *eq[i].state = C::makePeakFilter (rate, freqs[i], 1.4f, Decibels::decibelsToGain (get ("geq" + String (i))));
            eq[i].process (ctx);
        }
        if (get ("eqOn") > .5f)
        {
            const int t = (int) get ("eqType"); const float amt = get ("eqAmt") * 8.f;
            *eq[10].state = C::makeLowShelf (rate, 200.f, .7f, Decibels::decibelsToGain (amt * std::array<float, 3> { .4f, .8f, -.3f }[(size_t) t]));
            *eq[11].state = C::makeHighShelf (rate, 5000.f, .7f, Decibels::decibelsToGain (amt * std::array<float, 3> { .6f, -.6f, 1.f }[(size_t) t]));
            eq[10].process (ctx); eq[11].process (ctx);
        }
        if (get ("dlyOn") > .5f)
        {
            double bpm = 72;
            if (auto* ph = getPlayHead()) if (auto p = ph->getPosition()) if (auto b = p->getBpm()) bpm = *b;
            const int t = (int) get ("dlyType");
            const float beats = std::array<float, 5> { 1, .5f, 1.5f, .75f, 1 }[(size_t) t];
            const float time = jmin ((float) (rate * 3.9), (float) (rate * 60.0 / jmax (30.0, bpm)) * beats);
            for (int i = 0; i < n; ++i)
            {
                float d[2];
                for (int ch = 0; ch < 2; ++ch) d[ch] = delay.popSample (ch, time * (t == 4 && ch == 1 ? .75f : 1.f));
                for (int ch = 0; ch < 2; ++ch)
                {
                    delay.pushSample (ch, out.getSample (ch, i) + d[ch] * .35f);
                    out.addSample (ch, i, d[ch] * get ("dlyAmt"));
                }
            }
        }
        if (get ("revOn") > .5f)
        {
            const int t = (int) get ("revType"); const float amt = get ("revAmt");
            reverb.setParameters ({ std::array<float, 6> { .7f,.35f,.8f,.9f,.85f,.95f }[(size_t) t], std::array<float, 6> { .5f,.6f,.45f,.35f,.25f,.4f }[(size_t) t], amt * .4f, .5f, 1.f });
            reverb.process (ctx);
        }
        if (get ("panOn") > .5f) { out.applyGain (0, 0, n, jmin (1.f, 1.f - get ("pan"))); out.applyGain (1, 0, n, jmin (1.f, 1.f + get ("pan"))); }
        out.applyGain (Decibels::decibelsToGain (get ("master"), -60.f));
        level = out.getMagnitude (0, n);
    }

    void getStateInformation (MemoryBlock& m) override { if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, m); }
    void setStateInformation (const void* d, int size) override { if (auto x = getXmlFromBinary (d, size)) state.replaceState (ValueTree::fromXml (*x)); }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "Worship Keys"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}

    AudioProcessorValueTreeState state;
    MidiKeyboardState keys;
    std::atomic<float> level { 0 };
private:
    AudioFormatManager formats; Synthesiser synth[4]; int loaded[4] { -1,-1,-1,-1 };
    AudioBuffer<float> temp; double rate = 44100;
    dsp::ProcessorDuplicator<dsp::IIR::Filter<float>, dsp::IIR::Coefficients<float>> eq[12];
    dsp::StateVariableTPTFilter<float> filter; dsp::Reverb reverb; dsp::DelayLine<float> delay;
};
