#include "Processor.h"
#include <BinaryData.h>

struct Look : LookAndFeel_V4
{
    Look() { setColour (ComboBox::backgroundColourId, Colour (0xff10151d)); setColour (ComboBox::outlineColourId, Colour (0xff3b4859)); }
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override
    {
        auto r = Rectangle<int> (x, y, w, h).toFloat(); auto c = r.getCentre(); const float rad = r.getWidth() / 2, a = a0 + pos * (a1 - a0);
        g.setGradientFill ({ Colour (0xffc4c8cc), c.x, r.getY(), Colour (0xff42474e), c.x, r.getBottom(), false }); g.fillEllipse (r);
        g.setColour (Colour (0xff23a8ff)); g.drawLine ({ c.getPointOnCircumference (rad * .4f, a), c.getPointOnCircumference (rad * .9f, a) }, 4);
    }
    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float p, float, float, Slider::SliderStyle s, Slider&) override
    {
        const bool v = s == Slider::LinearVertical; const float cx = x + w * .5f, cy = y + h * .5f;
        g.setColour (Colour (0xff4a525c));
        g.fillRoundedRectangle (v ? Rectangle<float> (cx - 4, (float) y, 8, (float) h) : Rectangle<float> ((float) x, cy - 4, (float) w, 8), 4);
        g.setColour (Colour (0xff1e9bff));
        if (! v) g.fillRoundedRectangle ((float) x, cy - 4, p - x, 8, 4);
        g.fillRoundedRectangle (v ? Rectangle<float> (cx - 11, p - 8, 22, 16) : Rectangle<float> (p - 7, cy - 15, 14, 30), 3);
    }
};

// The glowing icon is in the skin; this dims it when OFF.
struct Power : ToggleButton
{
    void paintButton (Graphics& g, bool, bool) override { if (! getToggleState()) { g.setColour (Colours::black.withAlpha (.7f)); g.fillEllipse (getLocalBounds().toFloat()); } }
};

struct Panel : Component, ListBoxModel, Timer
{
    Processor& p; Look look; Image skin = ImageCache::getFromMemory (BinaryData::skin_png, BinaryData::skin_pngSize);
    OwnedArray<Component> items; OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca; OwnedArray<AudioProcessorValueTreeState::ButtonAttachment> ba;
    ComboBox presets, panMenu; ListBox list { {}, this }; TextButton prev, next; std::unique_ptr<FileChooser> chooser;
    MidiKeyboardComponent keyboard { p.keys, MidiKeyboardComponent::horizontalKeyboard };
    float meter = 0;

    template <class T> T* add (Rectangle<int> r) { auto* c = new T(); items.add (c); addAndMakeVisible (c); c->setBounds (r); return c; }
    void slider (const String& id, Rectangle<int> r, Slider::SliderStyle style)
    {
        auto* s = add<Slider> (r); s->setSliderStyle (style); s->setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        sa.add (new AudioProcessorValueTreeState::SliderAttachment (p.state, id, *s));
    }
    void knob (const String& id, int x, int y, int r) { slider (id, { x - r, y - r, 2 * r, 2 * r }, Slider::RotaryHorizontalVerticalDrag); }
    void combo (const String& id, Rectangle<int> r)
    {
        auto* c = add<ComboBox> (r); c->addItemList (static_cast<AudioParameterChoice*> (p.state.getParameter (id))->choices, 1);
        ca.add (new AudioProcessorValueTreeState::ComboBoxAttachment (p.state, id, *c));
    }
    void power (const String& id, int x, int y) { ba.add (new AudioProcessorValueTreeState::ButtonAttachment (p.state, id, *add<Power> ({ x - 18, y - 18, 36, 36 }))); }

    Panel (Processor& pr) : p (pr)
    {
        setLookAndFeel (&look); setSize (1672, 941);
        for (int i = 0; i < 4; ++i)
        {
            const int y = std::array<int, 4> { 258, 317, 375, 434 }[(size_t) i]; const String id = "vol" + String (i);
            combo ("sound" + String (i), { 468, y, 172, 44 }); slider (id, { 646, y, 92, 44 }, Slider::LinearHorizontal);
            for (int d = 0; d < 2; ++d) { auto* b = add<TextButton> ({ 816, y + 4 + d * 18, 18, 18 }); b->setAlpha (0); b->onClick = [this, id, d] { p.set (id, p.get (id) + (d ? -.5f : .5f)); }; }
        }
        const char* fx[] { "rev", "dly", "eq" };
        for (int i = 0; i < 3; ++i) { const int x = 891 + i * 198; combo (String (fx[i]) + "Type", { x, 263, 146, 36 }); knob (String (fx[i]) + "Amt", x + 72, 385, 33); power (String (fx[i]) + "On", x + 14, 223); }
        knob ("pan", 1561, 385, 33); power ("panOn", 1495, 223);
        addAndMakeVisible (panMenu); panMenu.setBounds (1485, 263, 146, 36); panMenu.addItemList ({ "Left", "Center", "Right" }, 1);
        panMenu.setSelectedId (2, dontSendNotification); panMenu.onChange = [this] { p.set ("pan", (float) panMenu.getSelectedId() - 2); };
        knob ("master", 158, 639, 36);
        for (int i = 0; i < 10; ++i) slider ("geq" + String (i), { 320 + i * 53, 580, 48, 100 }, Slider::LinearVertical);
        power ("filOn", 912, 556); combo ("filType", { 977, 578, 175, 33 }); knob ("cutoff", 972, 657, 24); knob ("reso", 1098, 657, 24);
        power ("envOn", 1226, 556); int x = 1258;
        for (auto* id : { "attack", "decay", "sustain", "release" }) { knob (id, x, 650, 24); x += 106; }

        addAndMakeVisible (presets); presets.setBounds (36, 219, 266, 42); presets.addItemList (presetNames, 1);
        presets.addItem ("Save preset...", 100); presets.addItem ("Load preset...", 101);
        presets.onChange = [this] { const int id = presets.getSelectedId(); if (id >= 100) file (id == 100); else if (id > 0) choose (id - 1); };
        addAndMakeVisible (list); list.setBounds (28, 274, 279, 232); list.setRowHeight (29); list.setColour (ListBox::backgroundColourId, Colour (0xff07090d));
        for (auto* b : { &prev, &next }) { addAndMakeVisible (b); b->setAlpha (0); }
        prev.setBounds (29, 173, 40, 34); next.setBounds (268, 173, 40, 34);
        prev.onClick = [this] { choose ((current() + 7) % 8); }; next.onClick = [this] { choose ((current() + 1) % 8); };
        addAndMakeVisible (keyboard); keyboard.setBounds (22, 740, 1628, 180);
        keyboard.setAvailableRange (29, 108); keyboard.setLowestVisibleKey (29); keyboard.setKeyWidth (1628.0f / 47); keyboard.setScrollButtonsVisible (false);
        show (current()); startTimerHz (30);
    }
    ~Panel() override { setLookAndFeel (nullptr); }
    int current() { return (int) p.state.state.getProperty ("preset", 0); }
    void show (int n) { presets.setSelectedId (n + 1, dontSendNotification); list.selectRow (n); }
    void choose (int n) { p.applyPreset (n); show (n); }
    void file (bool save)
    {
        chooser = std::make_unique<FileChooser> (save ? "Save preset" : "Load preset", Processor::folder().getParentDirectory(), "*.wkpreset");
        chooser->launchAsync (save ? FileBrowserComponent::saveMode : (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles), [this, save] (const FileChooser& fc)
        {
            auto f = fc.getResult(); show (current());
            if (f == File()) return;
            MemoryBlock m;
            if (save) { p.getStateInformation (m); f.withFileExtension ("wkpreset").replaceWithData (m.getData(), m.getSize()); }
            else if (f.loadFileAsData (m)) p.setStateInformation (m.getData(), (int) m.getSize());
        });
    }
    int getNumRows() override { return 8; }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool sel) override
    {
        if (sel) g.fillAll (Colour (0xff0a7cff));
        g.setColour (Colours::white); g.setFont (20.0f); g.drawText (presetNames[row], 24, 0, w - 24, h, Justification::centredLeft);
    }
    void listBoxItemClicked (int row, const MouseEvent&) override { choose (row); }
    void timerCallback() override { meter = jmax (p.level.load(), meter * .85f); repaint (20, 538, 22, 182); repaint (738, 255, 78, 230); }
    void paint (Graphics& g) override
    {
        g.drawImage (skin, getLocalBounds().toFloat());
        g.setColour (Colour (0xff0b0f15));
        for (int y : { 258, 317, 375, 434 }) { g.fillRect (643, y, 98, 44); g.fillRect (740, y + 6, 76, 32); }
        g.fillRect (308, 575, 556, 138); g.fillRect (22, 540, 17, 178);
        g.setColour (Colours::white); g.setFont (18.0f);
        for (int i = 0; i < 4; ++i) g.drawText (String (p.get ("vol" + String (i)), 1) + " dB", 740, std::array<int, 4> { 258, 317, 375, 434 }[(size_t) i], 76, 44, Justification::centred);
        const char* names[] { "31", "62", "125", "250", "500", "1K", "2K", "4K", "8K", "16K" };
        for (int i = 0; i < 10; ++i) g.drawText (names[i], 320 + i * 53, 690, 48, 22, Justification::centred);
        const float h = jlimit (0.f, 1.f, (Decibels::gainToDecibels (meter, -60.f) + 60) / 60) * 176;
        g.setColour (Colours::limegreen); g.fillRect (24.f, 717 - h, 13.f, h);
    }
};

struct Editor : AudioProcessorEditor
{
    Panel panel;
    Editor (Processor& p) : AudioProcessorEditor (p), panel (p)
    {
        addAndMakeVisible (panel); setResizable (true, true); setResizeLimits (836, 471, 2508, 1412);
        getConstrainer()->setFixedAspectRatio (1672.0 / 941.0); setSize (1254, 706);
    }
    void resized() override { panel.setTransform (AffineTransform::scale (getWidth() / 1672.0f)); }
};
AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
