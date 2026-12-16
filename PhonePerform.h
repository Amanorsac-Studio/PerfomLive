// ============================================================================
//  PhonePerform.h -- PERFORM on a phone held upright, and the remote's screen.
//
//  Owner (a drawn screen, Nov 2026): one upright column -- transport, scenes,
//  the deck grid with a launch button per row, click / guide, the pads -- and
//  "u may hide some stuff that show with a toggle... the mobile and ipad
//  versions can also act as remote".
//
//  The screen never touches the app's engine. It is drawn from a PerformState
//  (a plain snapshot) and everything a finger does leaves as a Command. So the
//  same screen serves two jobs:
//
//      on the phone itself   the app fills the state and runs the commands
//      as a remote           the state arrives from a computer on the same
//                            Wi-Fi and the commands are sent to it
//                            (PhoneRemote.h)
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include "Glass.h"

namespace ezphone
{

/** --phone-upright: the upright phone screen in a desktop window, for testing. */
inline bool& forceUpright() { static bool force = false; return force; }

//==============================================================================
/** What the screen shows. Small, flat, and safe to send as text. */
struct PerformState
{
    static constexpr int kRows = 8, kCols = 4, kKeys = 12, kScenes = 8;

    juce::String project, meter, padPack, fxSet;
    bool playing { false }, metronome { false }, click { false }, guide { false };
    double bpm { 120.0 };
    float master { 1.0f }, padGain { 1.0f };    // 0 .. 1.5
    int scene { -1 }, bank { 0 }, page { 0 };
    bool allRows { false };

    bool sceneFilled[kScenes] {};
    juce::String sceneName[kScenes];

    juce::String colName[kCols];
    juce::uint32 colColour[kCols] {};

    struct Row
    {
        juce::String label;
        bool active { false }, queued { false };
        bool loaded[kCols] {}, on[kCols] {};
        juce::String name[kCols];
    };
    Row rows[kRows];

    bool padLoaded[kKeys] {}, padOn[kKeys] {}, fxLoaded[kKeys] {}, fxOn[kKeys] {};
    juce::String fxName[kKeys];

    //-- as text ---------------------------------------------------------------
    juce::String toJson() const
    {
        auto* o = new juce::DynamicObject();
        juce::var root (o);
        o->setProperty ("project", project);  o->setProperty ("meter", meter);
        o->setProperty ("padPack", padPack);  o->setProperty ("fxSet", fxSet);
        o->setProperty ("playing", playing);  o->setProperty ("metronome", metronome);
        o->setProperty ("click", click);      o->setProperty ("guide", guide);
        o->setProperty ("bpm", bpm);          o->setProperty ("master", master);
        o->setProperty ("padGain", padGain);  o->setProperty ("scene", scene);
        o->setProperty ("bank", bank);        o->setProperty ("page", page);
        o->setProperty ("allRows", allRows);

        juce::Array<juce::var> sc;
        for (int i = 0; i < kScenes; ++i)
        {
            auto* s = new juce::DynamicObject();
            s->setProperty ("f", sceneFilled[i]); s->setProperty ("n", sceneName[i]);
            sc.add (juce::var (s));
        }
        o->setProperty ("scenes", sc);

        juce::Array<juce::var> cols;
        for (int c = 0; c < kCols; ++c)
        {
            auto* s = new juce::DynamicObject();
            s->setProperty ("n", colName[c]); s->setProperty ("c", (juce::int64) colColour[c]);
            cols.add (juce::var (s));
        }
        o->setProperty ("cols", cols);

        juce::Array<juce::var> rs;
        for (int r = 0; r < kRows; ++r)
        {
            auto* s = new juce::DynamicObject();
            s->setProperty ("l", rows[r].label); s->setProperty ("a", rows[r].active); s->setProperty ("q", rows[r].queued);
            juce::Array<juce::var> cells;
            for (int c = 0; c < kCols; ++c)
            {
                auto* cell = new juce::DynamicObject();
                cell->setProperty ("l", rows[r].loaded[c]); cell->setProperty ("o", rows[r].on[c]); cell->setProperty ("n", rows[r].name[c]);
                cells.add (juce::var (cell));
            }
            s->setProperty ("cells", cells);
            rs.add (juce::var (s));
        }
        o->setProperty ("rows", rs);

        juce::Array<juce::var> pads, fx;
        for (int k = 0; k < kKeys; ++k)
        {
            pads.add ((padLoaded[k] ? 1 : 0) | (padOn[k] ? 2 : 0));
            auto* f = new juce::DynamicObject();
            f->setProperty ("s", (fxLoaded[k] ? 1 : 0) | (fxOn[k] ? 2 : 0)); f->setProperty ("n", fxName[k]);
            fx.add (juce::var (f));
        }
        o->setProperty ("pads", pads);
        o->setProperty ("fx", fx);
        return juce::JSON::toString (root, true);
    }

    /** Reads a state sent by a computer. Everything is bounded: a name is cut
        to 48 characters, a number is clamped, a list is read only as far as
        the screen has room for. Returns false when the text isn't a state. */
    static bool fromJson (const juce::String& text, PerformState& out)
    {
        if (text.length() > 60000) return false;
        const auto root = juce::JSON::parse (text);
        if (! root.isObject() || ! root.hasProperty ("rows")) return false;

        auto str = [] (const juce::var& v) { return v.toString().substring (0, 48); };
        PerformState s;
        s.project = str (root["project"]);  s.meter = str (root["meter"]);
        s.padPack = str (root["padPack"]);  s.fxSet = str (root["fxSet"]);
        s.playing = (bool) root["playing"]; s.metronome = (bool) root["metronome"];
        s.click = (bool) root["click"];     s.guide = (bool) root["guide"];
        const double bpm = (double) root["bpm"];
        s.bpm = std::isfinite (bpm) ? juce::jlimit (20.0, 400.0, bpm) : 120.0;
        auto gain = [] (const juce::var& v) { const double g = (double) v; return std::isfinite (g) ? (float) juce::jlimit (0.0, 1.5, g) : 1.0f; };
        s.master = gain (root["master"]);   s.padGain = gain (root["padGain"]);
        s.scene = juce::jlimit (-1, kScenes - 1, (int) root["scene"]);
        s.bank = juce::jlimit (0, 1, (int) root["bank"]);
        s.page = juce::jlimit (0, 1, (int) root["page"]);
        s.allRows = (bool) root["allRows"];

        if (auto* a = root["scenes"].getArray())
            for (int i = 0; i < juce::jmin (kScenes, a->size()); ++i)
            { s.sceneFilled[i] = (bool) (*a)[i]["f"]; s.sceneName[i] = str ((*a)[i]["n"]); }
        if (auto* a = root["cols"].getArray())
            for (int c = 0; c < juce::jmin (kCols, a->size()); ++c)
            { s.colName[c] = str ((*a)[c]["n"]); s.colColour[c] = (juce::uint32) (juce::int64) (*a)[c]["c"]; }
        if (auto* a = root["rows"].getArray())
            for (int r = 0; r < juce::jmin (kRows, a->size()); ++r)
            {
                const auto& v = (*a)[r];
                s.rows[r].label = str (v["l"]).substring (0, 6);
                s.rows[r].active = (bool) v["a"]; s.rows[r].queued = (bool) v["q"];
                if (auto* cells = v["cells"].getArray())
                    for (int c = 0; c < juce::jmin (kCols, cells->size()); ++c)
                    {
                        s.rows[r].loaded[c] = (bool) (*cells)[c]["l"];
                        s.rows[r].on[c] = (bool) (*cells)[c]["o"];
                        s.rows[r].name[c] = str ((*cells)[c]["n"]);
                    }
            }
        if (auto* a = root["pads"].getArray())
            for (int k = 0; k < juce::jmin (kKeys, a->size()); ++k)
            { const int f = (int) (*a)[k]; s.padLoaded[k] = (f & 1) != 0; s.padOn[k] = (f & 2) != 0; }
        if (auto* a = root["fx"].getArray())
            for (int k = 0; k < juce::jmin (kKeys, a->size()); ++k)
            { const int f = (int) (*a)[k]["s"]; s.fxLoaded[k] = (f & 1) != 0; s.fxOn[k] = (f & 2) != 0; s.fxName[k] = str ((*a)[k]["n"]); }
        out = s;
        return true;
    }
};

//==============================================================================
/** One thing a finger asked for. The names are a fixed list (isKnown); the
    app clamps a and b to what it has before acting. */
struct Command
{
    juce::String name;
    int a { 0 }, b { 0 };
    double v { 0.0 };

    static bool isKnown (const juce::String& n)
    {
        static const juce::StringArray names { "play", "stop", "tempo", "tap", "meter", "metronome", "master",
                                               "scene", "sceneSave", "bank", "rows", "page", "cell", "row",
                                               "click", "guide", "pad", "padGain", "fx" };
        return names.contains (n);
    }

    juce::String toJson() const
    {
        auto* o = new juce::DynamicObject();
        juce::var root (o);
        o->setProperty ("cmd", name); o->setProperty ("a", a); o->setProperty ("b", b); o->setProperty ("v", v);
        return juce::JSON::toString (root, true);
    }

    static bool fromVar (const juce::var& root, Command& out)
    {
        if (! root.isObject()) return false;
        Command c;
        c.name = root["cmd"].toString().substring (0, 16);
        if (! isKnown (c.name)) return false;
        c.a = juce::jlimit (-1, 64, (int) root["a"]);
        c.b = juce::jlimit (-1, 64, (int) root["b"]);
        const double v = (double) root["v"];
        c.v = std::isfinite (v) ? juce::jlimit (-100.0, 100.0, v) : 0.0;
        out = c;
        return true;
    }
};

//==============================================================================
/** The upright PERFORM screen. */
class PortraitView : public juce::Component
{
public:
    enum Tab { tabPerform = 0, tabPlayback, tabLibrary, tabMixer, tabMore };

    std::function<void (const Command&)> onCommand;
    std::function<void (int tab)> onTab;          // a bottom tab was tapped (tabMore: open the menu)
    std::function<void()> onSettings;             // the cog
    std::function<void()> onLayoutChanged;        // a section was shown or hidden: save it

    bool showScenes { true }, showGuideRow { true }, showStrip { true };
    bool remoteMode { false };                    // driving a computer: say so, and name it
    juce::String remoteName;

    PortraitView() { setOpaque (true); }

    void setState (const PerformState& s) { state = s; repaint(); }
    const PerformState& getState() const { return state; }

    /** The page shown above the bottom tabs when the tab isn't PERFORM (the
        phone's own Playback screen); nullptr shows a short note instead. */
    void setTab (int tab, juce::Component* page, const juce::String& note)
    {
        if (pageComponent != nullptr && pageComponent != page) pageComponent->setVisible (false);
        currentTab = tab; pageComponent = page; pageNote = note;
        if (pageComponent != nullptr) { addAndMakeVisible (*pageComponent); }
        resized();
        repaint();
    }
    int tab() const { return currentTab; }

    /** The menu behind the "sections" button: what this screen shows. */
    void addLayoutItems (juce::PopupMenu& m)
    {
        m.addSectionHeader ("Show on this screen");
        m.addItem ("Scenes", true, showScenes, [this] { showScenes = ! showScenes; layoutChanged(); });
        m.addItem ("Click and guide", true, showGuideRow, [this] { showGuideRow = ! showGuideRow; layoutChanged(); });
        m.addItem ("Pads and FX", true, showStrip, [this] { showStrip = ! showStrip; layoutChanged(); });
    }

    void resized() override
    {
        layout();
        if (pageComponent != nullptr) { pageComponent->setBounds (pageArea); pageComponent->setVisible (currentTab != tabPerform); }
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        layout();
        ezglass::backdrop (g, *this);

        paintNav (g);
        if (currentTab != tabPerform)
        {
            if (pageComponent == nullptr)
            {
                g.setColour (dim());
                g.setFont (font (16.0f));
                g.drawFittedText (pageNote, pageArea.reduced (28), juce::Justification::centred, 6);
            }
            return;
        }

        // brand, project, cog
        {
            auto r = header;
            g.setFont (font (22.0f, true).withExtraKerningFactor (0.03f));
            const int pw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), "PERFORM");
            g.setColour (juce::Colours::white);
            g.drawText ("PERFORM", r.getX(), r.getY() + 2, pw + 4, 24, juce::Justification::centredLeft, false);
            g.setColour (accent());
            g.drawText ("LIVE", r.getX() + pw + 1, r.getY() + 2, 80, 24, juce::Justification::centredLeft, false);
            g.setColour (remoteMode ? green() : dim());
            g.setFont (font (13.0f));
            g.drawText (remoteMode ? "Remote for " + (remoteName.isNotEmpty() ? remoteName : juce::String ("a computer")) + "  -  " + state.project
                                   : state.project,
                        r.getX(), r.getY() + 26, r.getWidth() - 50, 18, juce::Justification::centredLeft, true);
            button (g, cog, false);
            drawCog (g, cog.toFloat().reduced (9.0f));
        }

        // transport
        card (g, transport);
        fill (g, play, state.playing ? green() : green().withAlpha (0.85f), 7.0f);
        { juce::Path p; auto c = play.toFloat().getCentre(); p.addTriangle (c.x - 6.0f, c.y - 8.0f, c.x - 6.0f, c.y + 8.0f, c.x + 9.0f, c.y); g.setColour (juce::Colours::white); g.fillPath (p); }
        button (g, stop, false);
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (stop.toFloat().withSizeKeepingCentre (12.0f, 12.0f), 2.0f);
        g.setFont (font (27.0f, true));
        g.drawText (juce::String (state.bpm, 1), bpmArea.withTrimmedBottom (12), juce::Justification::centred, false);
        g.setColour (dim());
        g.setFont (font (11.0f));
        g.drawText ("BPM", bpmArea.withTrimmedTop (bpmArea.getHeight() - 15), juce::Justification::centred, false);
        textButton (g, minus, juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), false, 18.0f);
        textButton (g, plus, "+", false, 18.0f);
        textButton (g, tap, "TAP", false, 13.0f);

        // meter, metronome, volume
        card (g, second);
        textButton (g, meter, state.meter, false, 14.0f);
        button (g, metro, state.metronome);
        drawMetronome (g, metro.toFloat().withSizeKeepingCentre (16.0f, 18.0f));
        drawSpeaker (g, juce::Rectangle<float> ((float) masterSlider.getX() - 26.0f, (float) second.getCentreY() - 8.0f, 18.0f, 16.0f));
        slider (g, masterSlider, state.master / 1.5f, true);
        g.setColour (juce::Colours::white);
        g.setFont (font (12.5f));
        g.drawText (juce::String (juce::roundToInt (state.master * 100.0f)) + "%", masterSlider.getRight() + 6, second.getY(), 44, second.getHeight(), juce::Justification::centredRight, false);

        // scenes
        if (showScenes)
        {
            label (g, scenesLabel, "SCENES");
            for (int p = 0; p < 2; ++p)
            {
                g.setColour (p == scenePage ? accent() : border());
                g.fillEllipse ((float) scenesLabel.getRight() - 30.0f + (float) p * 14.0f, (float) scenesLabel.getCentreY() - 3.0f, 6.0f, 6.0f);
            }
            for (int i = 0; i < 4; ++i)
            {
                const int idx = scenePage * 4 + i;
                const bool on = idx == state.scene;
                fill (g, sceneButton[i], on ? accent() : cardColour(), 7.0f);
                if (! on) outline (g, sceneButton[i], 7.0f);
                g.setColour (on || state.sceneFilled[idx] ? juce::Colours::white : dim().withAlpha (0.55f));
                g.setFont (font (state.sceneName[idx].isNotEmpty() ? 12.5f : 16.0f, true));
                g.drawText (state.sceneName[idx].isNotEmpty() ? state.sceneName[idx] : juce::String (idx + 1), sceneButton[i].reduced (4, 0), juce::Justification::centred, true);
            }
        }

        // decks
        g.setColour (juce::Colours::white);
        g.setFont (font (15.0f, true));
        g.drawText ("DECKS", decksHeader.withWidth (70), juce::Justification::centredLeft, false);
        g.setColour (dim());
        g.setFont (font (11.0f, true));
        g.drawText ("BANK", bankA.getX() - 46, decksHeader.getY(), 40, decksHeader.getHeight(), juce::Justification::centredRight, false);
        outline (g, bankA.getUnion (bankB), 7.0f);
        for (int b = 0; b < 2; ++b)
        {
            const auto& r = b == 0 ? bankA : bankB;
            const bool on = state.bank == b && ! state.allRows;
            if (on) fill (g, r, accent(), 6.0f);
            g.setColour (on ? juce::Colours::white : dim());
            g.setFont (font (13.0f, true));
            g.drawText (b == 0 ? "A" : "B", r, juce::Justification::centred, false);
        }
        textButton (g, rowsButton, juce::String (state.allRows ? "8 ROWS" : "4 ROWS") + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe")), false, 11.5f);

        for (int c = 0; c < PerformState::kCols; ++c)
        {
            auto r = colLabel[c];
            g.setColour (juce::Colours::white);
            g.setFont (font (12.5f, true));
            g.drawText (state.colName[c].isNotEmpty() ? state.colName[c] : "D" + juce::String (state.page * 4 + c + 1), r.withTrimmedBottom (5), juce::Justification::centred, true);
            g.setColour (state.colColour[c] != 0 ? juce::Colour (state.colColour[c]) : accent());
            g.fillRoundedRectangle (r.toFloat().removeFromBottom (3.0f).reduced ((float) r.getWidth() * 0.2f, 0.0f), 1.5f);
        }

        const int first = firstRow(), count = rowCount();
        for (int i = 0; i < count; ++i)
        {
            const auto& row = state.rows[first + i];
            for (int c = 0; c < PerformState::kCols; ++c)
            {
                const auto r = cellRect[i][c];
                const juce::Colour col = state.colColour[c] != 0 ? juce::Colour (state.colColour[c]) : accent();
                if (row.loaded[c])
                {
                    const bool sounding = row.on[c] && row.active && state.playing;
                    fill (g, r, row.on[c] ? col.withAlpha (sounding ? 0.55f : 0.26f) : cardColour(), 7.0f);
                    ezglass::rim (g, r.toFloat().reduced (0.5f), 7.0f, 1.0f, row.on[c] ? col : juce::Colours::transparentBlack, sounding ? 1.6f : 1.0f);
                    g.setColour (row.on[c] ? juce::Colours::white : dim().withAlpha (0.6f));
                    g.setFont (font (r.getHeight() < 34 ? 10.0f : 11.0f, true));
                    g.drawFittedText (row.name[c], r.reduced (3, 2), juce::Justification::centred, r.getHeight() < 34 ? 1 : 2, 0.8f);
                }
                else
                {
                    fill (g, r, cardColour(), 7.0f);
                    outline (g, r, 7.0f);
                    g.setColour (dim().withAlpha (0.7f));
                    const auto ctr = r.toFloat().getCentre();
                    g.fillRect (ctr.x - 5.0f, ctr.y - 0.6f, 10.0f, 1.2f);
                    g.fillRect (ctr.x - 0.6f, ctr.y - 5.0f, 1.2f, 10.0f);
                }
            }
            const auto r = launchRect[i];
            fill (g, r, cardColour(), 7.0f);
            ezglass::rim (g, r.toFloat().reduced (0.5f), 7.0f, 1.0f, row.active ? green() : (row.queued ? amber() : juce::Colours::transparentBlack),
                          row.active || row.queued ? 1.6f : 1.0f);
            if (row.active) { g.setColour (green()); g.fillRoundedRectangle (juce::Rectangle<float> ((float) r.getX(), (float) r.getY() + 3.0f, 3.5f, (float) r.getHeight() - 6.0f), 1.5f); }
            g.setColour (juce::Colours::white);
            const bool shortRow = r.getHeight() < 38;
            g.setFont (font (shortRow ? 11.5f : 13.5f, true));
            if (shortRow) g.drawText (row.label, r, juce::Justification::centred, false);
            else
            {
                g.drawText (row.label, r.withTrimmedBottom (r.getHeight() / 2 - 2), juce::Justification::centred, false);
                juce::Path p; const float cx = (float) r.getCentreX(), cy = (float) r.getY() + (float) r.getHeight() * 0.7f;
                p.addTriangle (cx - 4.0f, cy - 5.5f, cx - 4.0f, cy + 5.5f, cx + 6.0f, cy);
                g.fillPath (p);
            }
        }

        // click, guide, sections
        if (showGuideRow)
        {
            toggle (g, clickToggle, "CLICK", state.click);
            toggle (g, guideToggle, "GUIDE", state.guide);
        }
        button (g, sections, false);
        drawSliders (g, sections.toFloat().withSizeKeepingCentre (20.0f, 16.0f));

        // pads / fx
        if (showStrip)
        {
            g.setColour (border());
            g.fillRect (strip.getX(), strip.getY(), strip.getWidth(), 1);
            for (int t = 0; t < 2; ++t)
            {
                const auto& r = t == 0 ? padsTab : fxTab;
                const bool on = (stripTab == t);
                g.setColour (on ? juce::Colours::white : dim());
                g.setFont (font (14.0f, true));
                g.drawText (t == 0 ? "PADS" : "FX", r, juce::Justification::centred, false);
                if (on) { g.setColour (accent()); g.fillRoundedRectangle (r.toFloat().removeFromBottom (2.5f), 1.2f); }
            }
            g.setColour (juce::Colours::white);
            g.setFont (font (13.5f));
            const auto pack = stripTab == 0 ? state.padPack : state.fxSet;
            g.drawText (pack.isNotEmpty() ? pack : juce::String (stripTab == 0 ? "No pads loaded" : "No FX loaded"),
                        packArea.withTrimmedRight (stripTab == 0 ? padSlider.getWidth() + 14 : 0), juce::Justification::centredLeft, true);
            if (stripTab == 0) slider (g, padSlider, state.padGain / 1.5f, false);

            static const char* keys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            for (int k = 0; k < 12; ++k)
            {
                const bool loaded = stripTab == 0 ? state.padLoaded[k] : state.fxLoaded[k];
                const bool on = stripTab == 0 ? state.padOn[k] : state.fxOn[k];
                fill (g, keyRect[k], on ? accent() : cardColour(), 7.0f);
                if (! on) outline (g, keyRect[k], 7.0f);
                g.setColour (on ? juce::Colours::white : (loaded ? juce::Colours::white : dim().withAlpha (0.45f)));
                if (stripTab == 0) { g.setFont (font (15.0f, true)); g.drawText (keys[k], keyRect[k], juce::Justification::centred, false); }
                else
                {
                    g.setFont (font (10.5f, true));
                    g.drawFittedText (state.fxName[k].isNotEmpty() ? state.fxName[k] : juce::String (k + 1), keyRect[k].reduced (3, 1), juce::Justification::centred, 2, 0.8f);
                }
            }
        }
    }

    //==========================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = 0;
        downAt = juce::Time::getMillisecondCounter();
        if (currentTab != tabPerform) return;
        if (masterSlider.expanded (10, 14).contains (e.getPosition())) { dragging = 1; dragSlider (e.x); }
        else if (showStrip && stripTab == 0 && padSlider.expanded (8, 12).contains (e.getPosition())) { dragging = 2; dragSlider (e.x); }
    }

    void mouseDrag (const juce::MouseEvent& e) override { if (dragging != 0) dragSlider (e.x); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging != 0) { dragging = 0; return; }
        if (e.getDistanceFromDragStart() > 14) return;   // a slide, not a tap
        const auto p = e.getPosition();
        const bool held = juce::Time::getMillisecondCounter() - downAt > 550;

        for (int t = 0; t < 5; ++t)
            if (navRect[t].contains (p)) { if (onTab) onTab (t); return; }
        if (currentTab != tabPerform) return;

        if (cog.contains (p))        { if (onSettings) onSettings(); return; }
        if (play.contains (p))       { send ("play"); return; }
        if (stop.contains (p))       { send ("stop"); return; }
        if (minus.contains (p))      { send ("tempo", 0, 0, -1.0); return; }
        if (plus.contains (p))       { send ("tempo", 0, 0, 1.0); return; }
        if (tap.contains (p))        { send ("tap"); return; }
        if (meter.contains (p))      { showMeterMenu(); return; }
        if (metro.contains (p))      { send ("metronome"); return; }
        if (showScenes)
        {
            if (scenesLabel.withTrimmedLeft (scenesLabel.getWidth() - 60).contains (p)) { scenePage = 1 - scenePage; repaint(); return; }
            for (int i = 0; i < 4; ++i)
                if (sceneButton[i].contains (p)) { send (held ? "sceneSave" : "scene", scenePage * 4 + i); return; }
        }
        if (bankA.contains (p))      { send ("bank", 0); return; }
        if (bankB.contains (p))      { send ("bank", 1); return; }
        if (rowsButton.contains (p)) { showRowsMenu(); return; }
        for (int c = 0; c < PerformState::kCols; ++c)
            if (colLabel[c].contains (p)) { send ("page", 1 - state.page); return; }
        const int first = firstRow(), count = rowCount();
        for (int i = 0; i < count; ++i)
        {
            if (launchRect[i].contains (p)) { send ("row", first + i); return; }
            for (int c = 0; c < PerformState::kCols; ++c)
                if (cellRect[i][c].contains (p)) { send ("cell", first + i, state.page * 4 + c); return; }
        }
        if (showGuideRow)
        {
            if (clickToggle.contains (p)) { send ("click"); return; }
            if (guideToggle.contains (p)) { send ("guide"); return; }
        }
        if (sections.contains (p))
        {
            juce::PopupMenu m;
            addLayoutItems (m);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (sections)));
            return;
        }
        if (showStrip)
        {
            if (padsTab.contains (p)) { stripTab = 0; repaint(); return; }
            if (fxTab.contains (p))   { stripTab = 1; repaint(); return; }
            for (int k = 0; k < 12; ++k)
                if (keyRect[k].contains (p)) { send (stripTab == 0 ? "pad" : "fx", k); return; }
        }
    }

private:
    //-- look ------------------------------------------------------------------
    static juce::Colour cardColour() { return juce::Colour (0xff171829); }
    static juce::Colour border()     { return juce::Colour (0xff2c2e48); }
    static juce::Colour accent()     { return juce::Colour (0xff7c5cf5); }
    static juce::Colour green()      { return juce::Colour (0xff22c55e); }
    static juce::Colour amber()      { return juce::Colour (0xfff5a524); }
    static juce::Colour dim()        { return juce::Colour (0xffa3a6c2); }
    static juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }

    static void fill (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c, float radius)
    {
        const auto f = r.toFloat();
        // the app's card colour means "clear glass"; anything else is a colour with light on it
        g.setColour (c == cardColour() ? juce::Colour (0xffc9c5ff).withAlpha (0.095f) : c);
        g.fillRoundedRectangle (f, radius);
        ezglass::sheen (g, f, radius, 0.85f);
    }
    static void outline (juce::Graphics& g, juce::Rectangle<int> r, float radius) { ezglass::rim (g, r.toFloat().reduced (0.5f), radius); }
    static void card (juce::Graphics& g, juce::Rectangle<int> r) { ezglass::pane (g, r.toFloat(), 12.0f); }
    static void button (juce::Graphics& g, juce::Rectangle<int> r, bool on) { ezglass::key (g, r.toFloat().reduced (0.5f), 9.0f, on ? accent() : cardColour(), false, false); }
    static void textButton (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, bool on, float size)
    {
        button (g, r, on);
        g.setColour (juce::Colours::white);
        g.setFont (font (size, true));
        g.drawText (t, r, juce::Justification::centred, false);
    }
    static void label (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colours::white);
        g.setFont (font (13.0f, true));
        g.drawText (t, r, juce::Justification::centredLeft, false);
    }
    static void toggle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, bool on)
    {
        fill (g, r, cardColour(), 7.0f); outline (g, r, 7.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (12.5f, true));
        g.drawText (t, r.withTrimmedLeft (12).withTrimmedRight (44), juce::Justification::centredLeft, false);
        auto sw = juce::Rectangle<float> ((float) r.getRight() - 42.0f, (float) r.getCentreY() - 9.0f, 32.0f, 18.0f);
        g.setColour (on ? accent() : border());
        g.fillRoundedRectangle (sw, 9.0f);
        g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.75f));
        g.fillEllipse (on ? sw.getRight() - 16.0f : sw.getX() + 2.0f, sw.getY() + 2.0f, 14.0f, 14.0f);
    }
    static void slider (juce::Graphics& g, juce::Rectangle<int> r, float frac, bool knob)
    {
        frac = juce::jlimit (0.0f, 1.0f, frac);
        auto track = juce::Rectangle<float> ((float) r.getX(), (float) r.getCentreY() - 2.5f, (float) r.getWidth(), 5.0f);
        g.setColour (border());
        g.fillRoundedRectangle (track, 2.5f);
        g.setColour (accent());
        g.fillRoundedRectangle (track.withWidth (track.getWidth() * frac), 2.5f);
        if (knob) { g.setColour (juce::Colours::white); g.fillEllipse (track.getX() + track.getWidth() * frac - 7.0f, track.getCentreY() - 7.0f, 14.0f, 14.0f); }
    }
    static void drawCog (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::white);
        const auto c = r.getCentre();
        const float ro = r.getWidth() * 0.5f, ri = ro * 0.72f;
        for (int i = 0; i < 8; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 8.0f;
            juce::Path tooth; tooth.addRoundedRectangle (-ro * 0.2f, -ro, ro * 0.4f, ro * 0.5f, 1.0f);
            g.fillPath (tooth, juce::AffineTransform::rotation (a).translated (c.x, c.y));
        }
        g.fillEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f);
        g.setColour (cardColour());
        g.fillEllipse (c.x - ri * 0.42f, c.y - ri * 0.42f, ri * 0.84f, ri * 0.84f);
    }
    static void drawMetronome (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath (r.getX(), r.getBottom());
        p.lineTo (r.getX() + r.getWidth() * 0.3f, r.getY());
        p.lineTo (r.getX() + r.getWidth() * 0.7f, r.getY());
        p.lineTo (r.getRight(), r.getBottom());
        p.closeSubPath();
        p.startNewSubPath (r.getCentreX(), r.getBottom() - 3.0f);
        p.lineTo (r.getX() + r.getWidth() * 0.78f, r.getY() + 3.0f);
        g.setColour (juce::Colours::white);
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    static void drawSpeaker (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath (r.getX(), r.getY() + r.getHeight() * 0.33f);
        p.lineTo (r.getX() + r.getWidth() * 0.25f, r.getY() + r.getHeight() * 0.33f);
        p.lineTo (r.getX() + r.getWidth() * 0.55f, r.getY());
        p.lineTo (r.getX() + r.getWidth() * 0.55f, r.getBottom());
        p.lineTo (r.getX() + r.getWidth() * 0.25f, r.getY() + r.getHeight() * 0.67f);
        p.lineTo (r.getX(), r.getY() + r.getHeight() * 0.67f);
        p.closeSubPath();
        g.setColour (juce::Colours::white);
        g.fillPath (p);
        juce::Path arc;
        arc.addCentredArc (r.getX() + r.getWidth() * 0.55f, r.getCentreY(), r.getWidth() * 0.3f, r.getHeight() * 0.3f, 0.0f, 0.5f, 2.64f, true);
        g.strokePath (arc, juce::PathStrokeType (1.5f));
    }
    static void drawSliders (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::white);
        const float knobs[3] = { 0.68f, 0.3f, 0.55f };
        for (int i = 0; i < 3; ++i)
        {
            const float y = r.getY() + r.getHeight() * (float) i / 2.0f;
            g.fillRect (r.getX(), y - 0.7f, r.getWidth(), 1.4f);
            const float x = r.getX() + r.getWidth() * knobs[i];
            g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
            g.setColour (cardColour());
            g.fillEllipse (x - 1.4f, y - 1.4f, 2.8f, 2.8f);
            g.setColour (juce::Colours::white);
        }
    }

    void paintNav (juce::Graphics& g)
    {
        ezglass::bar (g, nav, false);
        static const char* names[5] = { "Perform", "Playback", "Library", "Mixer", "More" };
        for (int t = 0; t < 5; ++t)
        {
            const bool on = t == currentTab;
            const auto r = navRect[t];
            const juce::Colour c = on ? accent() : juce::Colours::white;
            auto icon = juce::Rectangle<float> ((float) r.getCentreX() - 11.0f, (float) r.getY() + 9.0f, 22.0f, 18.0f);
            g.setColour (c);
            if (t == tabPerform)
            {
                if (on) g.fillRoundedRectangle (icon, 4.0f); else g.drawRoundedRectangle (icon, 4.0f, 1.5f);
                juce::Path p; p.addTriangle (icon.getCentreX() - 3.0f, icon.getCentreY() - 4.5f, icon.getCentreX() - 3.0f, icon.getCentreY() + 4.5f, icon.getCentreX() + 5.0f, icon.getCentreY());
                g.setColour (on ? juce::Colours::white : c);
                g.fillPath (p);
            }
            else if (t == tabPlayback)
            {
                for (int i = 0; i < 2; ++i)
                {
                    juce::Path p; const float x = icon.getX() + 1.0f + (float) i * 10.0f;
                    p.addTriangle (x, icon.getY() + 2.0f, x, icon.getBottom() - 2.0f, x + 10.0f, icon.getCentreY());
                    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
                }
            }
            else if (t == tabLibrary)
            {
                juce::Path p;
                p.startNewSubPath (icon.getX(), icon.getBottom());
                p.lineTo (icon.getX(), icon.getY() + 1.0f);
                p.lineTo (icon.getX() + 8.0f, icon.getY() + 1.0f);
                p.lineTo (icon.getX() + 11.0f, icon.getY() + 4.0f);
                p.lineTo (icon.getRight(), icon.getY() + 4.0f);
                p.lineTo (icon.getRight(), icon.getBottom());
                p.closeSubPath();
                g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
            }
            else if (t == tabMixer)
            {
                const float ys[3] = { 0.3f, 0.65f, 0.4f };
                for (int i = 0; i < 3; ++i)
                {
                    const float x = icon.getX() + 4.0f + (float) i * 7.0f;
                    g.fillRect (x - 0.7f, icon.getY(), 1.4f, icon.getHeight());
                    g.fillRect (x - 3.0f, icon.getY() + icon.getHeight() * ys[i] - 1.5f, 6.0f, 3.0f);
                }
            }
            else
                for (int i = 0; i < 3; ++i) g.fillEllipse (icon.getCentreX() - 9.5f + (float) i * 8.0f, icon.getCentreY() - 1.5f, 3.0f, 3.0f);

            g.setColour (c);
            g.setFont (font (11.5f));
            g.drawText (names[t], r.withTrimmedTop (30), juce::Justification::centredTop, false);
        }
    }

    //-- layout ----------------------------------------------------------------
    int firstRow() const { return state.allRows ? 0 : state.bank * 4; }
    int rowCount() const { return state.allRows ? 8 : 4; }

    void layout()
    {
        auto full = getLocalBounds();
        // a wide screen (an iPad as a remote): one comfortable column in the middle
        const int colW = juce::jmin (full.getWidth(), 560);
        auto r = full.withSizeKeepingCentre (colW, full.getHeight());

        nav = full.removeFromBottom (58);
        r.removeFromBottom (58);
        {
            auto n = nav.withSizeKeepingCentre (colW, nav.getHeight());
            const int w = n.getWidth() / 5;
            for (int t = 0; t < 5; ++t) navRect[t] = { n.getX() + t * w, n.getY(), w, n.getHeight() };
        }
        pageArea = getLocalBounds().withTrimmedBottom (58);

        r = r.reduced (10, 0);
        r.removeFromTop (6);
        header = r.removeFromTop (46);
        cog = header.withTrimmedLeft (header.getWidth() - 38).withSizeKeepingCentre (38, 34);
        r.removeFromTop (6);

        transport = r.removeFromTop (54);
        {
            auto t = transport.reduced (8, 8);
            play = t.removeFromLeft (48); t.removeFromLeft (8);
            stop = t.removeFromLeft (40); t.removeFromLeft (8);
            tap = t.removeFromRight (52); t.removeFromRight (8);
            plus = t.removeFromRight (34); t.removeFromRight (6);
            minus = t.removeFromRight (34);
            bpmArea = t;
        }
        r.removeFromTop (6);
        second = r.removeFromTop (44);
        {
            auto t = second.reduced (8, 7);
            meter = t.removeFromLeft (58); t.removeFromLeft (10);
            metro = t.removeFromLeft (42); t.removeFromLeft (38);
            t.removeFromRight (48);
            masterSlider = t;
        }

        if (showScenes)
        {
            r.removeFromTop (4);
            scenesLabel = r.removeFromTop (24);
            auto row = r.removeFromTop (36);
            const int gap = 6, w = (row.getWidth() - gap * 3) / 4;
            for (int i = 0; i < 4; ++i) sceneButton[i] = { row.getX() + i * (w + gap), row.getY(), w, row.getHeight() };
        }

        r.removeFromTop (8);
        decksHeader = r.removeFromTop (30);
        {
            auto t = decksHeader;
            rowsButton = t.removeFromRight (84).reduced (0, 2); t.removeFromRight (10);
            bankB = t.removeFromRight (36).reduced (0, 3);
            bankA = t.removeFromRight (36).reduced (0, 3);
        }

        // what sits under the grid, from the bottom up
        if (showStrip)
        {
            strip = r.removeFromBottom (158);
            auto t = strip.withTrimmedTop (2);
            auto tabs = t.removeFromTop (30);
            padsTab = tabs.removeFromLeft (64); tabs.removeFromLeft (8);
            fxTab = tabs.removeFromLeft (48);
            packArea = t.removeFromTop (28);
            padSlider = packArea.withTrimmedLeft (packArea.getWidth() - 110).reduced (0, 6);
            t.removeFromTop (2);
            const int gap = 6, w = (t.getWidth() - gap * 5) / 6, h = (t.getHeight() - gap - 6) / 2;
            for (int k = 0; k < 12; ++k) keyRect[k] = { t.getX() + (k % 6) * (w + gap), t.getY() + (k / 6) * (h + gap), w, h };
        }
        {
            auto row = r.removeFromBottom (showGuideRow ? 46 : 0).reduced (0, 5);
            if (showGuideRow)
            {
                sections = row.removeFromRight (54); row.removeFromRight (8);
                const int w = (row.getWidth() - 8) / 2;
                clickToggle = row.removeFromLeft (w); row.removeFromLeft (8);
                guideToggle = row;
            }
            else
                sections = juce::Rectangle<int> (bankA.getX() - 46 - 44, decksHeader.getY() + 2, 38, decksHeader.getHeight() - 4);   // beside BANK, so it is never lost
        }

        auto labels = r.removeFromTop (24);
        r.removeFromTop (4);
        const int launchW = 44, gap = 6;
        const int cellW = (r.getWidth() - launchW - gap * 4) / 4;
        for (int c = 0; c < PerformState::kCols; ++c) colLabel[c] = { r.getX() + c * (cellW + gap), labels.getY(), cellW, labels.getHeight() };
        const int count = rowCount();
        const int rowH = juce::jlimit (22, 64, (r.getHeight() - gap * (count - 1)) / count);
        for (int i = 0; i < 8; ++i)
        {
            const int y = r.getY() + i * (rowH + gap);
            for (int c = 0; c < PerformState::kCols; ++c) cellRect[i][c] = { r.getX() + c * (cellW + gap), y, cellW, rowH };
            launchRect[i] = { r.getRight() - launchW, y, launchW, rowH };
        }
    }

    void layoutChanged() { resized(); repaint(); if (onLayoutChanged) onLayoutChanged(); }

    //-- input -----------------------------------------------------------------
    void send (const char* name, int a = 0, int b = 0, double v = 0.0)
    {
        if (onCommand) { Command c; c.name = name; c.a = a; c.b = b; c.v = v; onCommand (c); }
    }

    void dragSlider (int x)
    {
        const auto& r = dragging == 1 ? masterSlider : padSlider;
        const float frac = juce::jlimit (0.0f, 1.0f, (float) (x - r.getX()) / (float) juce::jmax (1, r.getWidth()));
        // shown at once; the app's own value follows with the next state
        (dragging == 1 ? state.master : state.padGain) = frac * 1.5f;
        send (dragging == 1 ? "master" : "padGain", 0, 0, (double) frac * 1.5);
        repaint();
    }

    void showMeterMenu()
    {
        static const char* names[7] = { "4/4", "2/4", "3/4", "6/8", "REG", "AFR", "HIL" };
        juce::PopupMenu m;
        m.addSectionHeader ("Rows for");
        for (int i = 0; i < 7; ++i)
            m.addItem (names[i], true, state.meter == names[i], [this, i] { send ("meter", i); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (meter)));
    }

    void showRowsMenu()
    {
        juce::PopupMenu m;
        m.addItem ("4 rows", true, ! state.allRows, [this] { send ("rows", 0); });
        m.addItem ("8 rows", true, state.allRows, [this] { send ("rows", 1); });
        m.addSeparator();
        m.addItem ("Tracks 1 to 4", true, state.page == 0, [this] { send ("page", 0); });
        m.addItem ("Tracks 5 to 8", true, state.page == 1, [this] { send ("page", 1); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (rowsButton)));
    }

    PerformState state;
    int currentTab { tabPerform }, scenePage { 0 }, stripTab { 0 }, dragging { 0 };
    juce::uint32 downAt { 0 };
    juce::Component* pageComponent { nullptr };
    juce::String pageNote;

    juce::Rectangle<int> header, cog, transport, play, stop, bpmArea, minus, plus, tap, second, meter, metro, masterSlider,
                         scenesLabel, sceneButton[4], decksHeader, bankA, bankB, rowsButton, colLabel[4], cellRect[8][4], launchRect[8],
                         clickToggle, guideToggle, sections, strip, padsTab, fxTab, packArea, padSlider, keyRect[12], nav, navRect[5], pageArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PortraitView)
};

} // namespace ezphone
