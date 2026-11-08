// ============================================================================
//  PhoneView.h -- PerformLive on a phone (iPhone, Android phones).
//
//  Owner: "build a simpler Android and iPhone UI." The engine underneath is
//  the same as on Windows, Mac and iPad; only the screen is new. A phone
//  plays one song at a time, so the screen is one column, thumb-sized:
//
//      top bar      Songs (the library's SONGS list)  ·  tempo  ·  Setlist
//      now playing  song, tempo / meter, the bar and the section, a
//                   progress strip you can tap to move through the song
//      sections     big buttons: tap = jump there (queued per the jump mode)
//      transport    previous song · previous section · PLAY · next section · next song
//      controls     CLICK · GUIDE · count-in · - / + tempo
//      tracks       one chip per stem: tap to mute or unmute
//      setlist      the songs in order; tap to cue one
//
//  It talks to the same PlaybackHost the PLAYBACK screen does, so every
//  rule (jump modes, count-in, end of song, tempo at the next bar, song
//  memory) behaves exactly as it does on the big screens.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include "PlaybackView.h"   // ezplayback::PlaybackHost, tokens, sectionColour

namespace ezphone
{

namespace tk = ezplayback::tokens;

class PhoneView : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onOpenSongs;   // the library's SONGS list, full screen
    std::function<void()> onOpenSettings;

    explicit PhoneView (ezplayback::PlaybackHost& h) : host (h)
    {
        setOpaque (true);
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (4);
        addAndMakeVisible (viewport);

        auto pill = [this] (juce::TextButton& b, const juce::String& text, std::function<void()> fn, juce::Component& parent)
        {
            b.setButtonText (text);
            b.setColour (juce::TextButton::buttonColourId, tk::card);
            b.setColour (juce::TextButton::textColourOffId, tk::bright);
            b.onClick = std::move (fn);
            parent.addAndMakeVisible (b);
        };
        pill (songsButton, "Songs", [this] { if (onOpenSongs) onOpenSongs(); }, *this);
        pill (settingsButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x9a\x99")), [this] { if (onOpenSettings) onOpenSettings(); }, *this);
        pill (prevSongButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x80\xe2\x97\x80")), [this] { host.prevSong(); refresh(); }, content);
        pill (prevSectionButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x80")), [this] { host.prevSection(); }, content);
        pill (playButton, "Play", [this] { host.playStop(); }, content);
        pill (nextSectionButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")), [this] { host.nextSection(); }, content);
        pill (nextSongButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6\xe2\x96\xb6")), [this] { host.nextSong(); refresh(); }, content);
        pill (clickButton, "CLICK", [this] { host.setGuideClick (! host.guideClick()); refresh(); }, content);
        pill (guideButton, "GUIDE", [this] { host.setGuideCues (! host.guideCues()); refresh(); }, content);
        pill (countInButton, "Count in", [this] { host.playWithCountIn(); }, content);
        pill (tempoDownButton, juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), [this] { host.nudgeTempo (-1.0); }, content);
        pill (tempoUpButton, "+", [this] { host.nudgeTempo (1.0); }, content);
        pill (loopButton, "Loop", [this] { host.toggleLoopSection(); }, content);
        playButton.setColour (juce::TextButton::textColourOffId, juce::Colours::black);

        startTimerHz (12);
        refresh();
    }

    /** The song list, sections or tracks changed: rebuild the buttons. */
    void refresh()
    {
        const int song = host.currentSongIndex();
        auto* arr = host.currentArrangement();
        const int sectionCount = arr != nullptr ? (int) arr->sections.size() : 0;
        int trackCount = 0;
        for (int l = 0; l < ezdeck::kNumLayers; ++l) if (song >= 0 && trackHasSound (song, l)) ++trackCount;
        if (song != builtSong || sectionCount != builtSections || host.numSongs() != builtSongs || trackCount != builtTracks || sectionNamesChanged (arr))
            rebuild();
        updateStates();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (tk::workspace);
        // top bar
        g.setColour (tk::shell);
        g.fillRect (topBar);
        g.setColour (tk::border);
        g.fillRect (topBar.removeFromBottom (1));
        g.setColour (tk::bright);
        g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)).withExtraKerningFactor (0.02f));
        g.drawText ("PERFORM", brandArea, juce::Justification::centredLeft, false);
        const int pw = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)), "PERFORM");
        g.setColour (tk::indigo);
        g.drawText ("LIVE", brandArea.withTrimmedLeft (pw + 2), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        topBar = r.removeFromTop (52 + topInset);
        auto bar = topBar.withTrimmedTop (topInset).reduced (12, 8);
        settingsButton.setBounds (bar.removeFromRight (40));
        bar.removeFromRight (8);
        songsButton.setBounds (bar.removeFromRight (84));
        brandArea = bar;
        viewport.setBounds (r);
        layoutContent();
    }

    /** iOS: the status bar / notch, so nothing sits under it. */
    void setTopInset (int px) { topInset = juce::jmax (0, px); resized(); }

private:
    //== the content column =====================================================
    class Content : public juce::Component
    {
    public:
        explicit Content (PhoneView& o) : owner (o) {}
        void paint (juce::Graphics& g) override { owner.paintContent (g); }
        void mouseUp (const juce::MouseEvent& e) override { owner.contentClicked (e.getPosition()); }
        PhoneView& owner;
    };

    bool trackHasSound (int song, int l) const
    {
        const auto* s = host.layerSamples (song, l);
        return (s != nullptr && ! s->empty()) || host.layerIsLive (song, l);
    }

    bool sectionNamesChanged (const ezarr::Arrangement* arr) const
    {
        if (arr == nullptr) return ! builtNames.isEmpty();
        juce::StringArray now;
        for (const auto& s : arr->sections) now.add (juce::String (juce::CharPointer_UTF8 (s.name.c_str())) + "@" + juce::String (s.startBar) + (s.skip ? "s" : ""));
        return now != builtNames;
    }

    void rebuild()
    {
        const int song = host.currentSongIndex();
        auto* arr = host.currentArrangement();
        builtSong = song;
        builtSongs = host.numSongs();
        builtSections = arr != nullptr ? (int) arr->sections.size() : 0;
        builtNames.clear();

        sectionButtons.clear();
        if (arr != nullptr)
            for (int i = 0; i < (int) arr->sections.size(); ++i)
            {
                const auto& s = arr->sections[(size_t) i];
                builtNames.add (juce::String (juce::CharPointer_UTF8 (s.name.c_str())) + "@" + juce::String (s.startBar) + (s.skip ? "s" : ""));
                auto* b = sectionButtons.add (new juce::TextButton (juce::String (juce::CharPointer_UTF8 (s.name.c_str())).isNotEmpty()
                                                                     ? juce::String (juce::CharPointer_UTF8 (s.name.c_str())) : "Section " + juce::String (i + 1)));
                b->setColour (juce::TextButton::buttonColourId, ezplayback::sectionColour (*arr, i).withAlpha (s.skip ? 0.25f : 0.55f));
                b->setColour (juce::TextButton::textColourOffId, tk::bright);
                b->onClick = [this, i] { host.jumpToSection (i); };
                content.addAndMakeVisible (b);
            }

        trackButtons.clear();
        trackLayers.clear();
        builtTracks = 0;
        if (song >= 0)
            for (int l = 0; l < ezdeck::kNumLayers; ++l)
            {
                if (! trackHasSound (song, l)) continue;
                ++builtTracks;
                auto name = host.layerName (song, l);
                if (name.isEmpty()) name = "Track " + juce::String (l + 1);
                auto* b = trackButtons.add (new juce::TextButton (name));
                b->setClickingTogglesState (false);
                b->onClick = [this, l] { const int s = host.currentSongIndex(); if (s >= 0) host.toggleLayer (s, l); updateStates(); };
                content.addAndMakeVisible (b);
                trackLayers.push_back (l);
            }

        songButtons.clear();
        for (int i = 0; i < host.numSongs(); ++i)
        {
            auto* b = songButtons.add (new juce::TextButton (juce::String (i + 1) + ".  " + host.songName (i)));
            b->setColour (juce::TextButton::buttonColourId, tk::card);
            b->setColour (juce::TextButton::textColourOffId, tk::bright);
            b->setConnectedEdges (0);
            b->onClick = [this, i] { host.selectSong (i); refresh(); };
            content.addAndMakeVisible (b);
        }
        layoutContent();
    }

    void layoutContent()
    {
        const int w = juce::jmax (280, viewport.getMaximumVisibleWidth());
        int y = 12;
        const int m = 14;
        const int inner = w - m * 2;

        nowCard = { m, y, inner, 118 };
        progressArea = { m + 14, y + 88, inner - 28, 14 };
        y += 118 + 14;

        // transport
        {
            const int h = 64;
            juce::Rectangle<int> row (m, y, inner, h);
            const int small = (inner - 8 * 4) / 6;
            prevSongButton.setBounds (row.removeFromLeft (small)); row.removeFromLeft (8);
            prevSectionButton.setBounds (row.removeFromLeft (small)); row.removeFromLeft (8);
            nextSongButton.setBounds (row.removeFromRight (small)); row.removeFromRight (8);
            nextSectionButton.setBounds (row.removeFromRight (small)); row.removeFromRight (8);
            playButton.setBounds (row);
            y += h + 10;
        }
        // controls
        {
            juce::Rectangle<int> row (m, y, inner, 44);
            const int cw = (inner - 6 * 5) / 6;
            for (auto* b : { &clickButton, &guideButton, &loopButton, &countInButton, &tempoDownButton, &tempoUpButton })
            { b->setBounds (row.removeFromLeft (cw)); row.removeFromLeft (6); }
            y += 44 + 18;
        }
        // sections
        sectionsTitle = { m, y, inner, 20 };
        y += 26;
        {
            const int cols = w >= 600 ? 3 : 2, gap = 8, h = 58;
            const int cw = (inner - gap * (cols - 1)) / cols;
            for (int i = 0; i < sectionButtons.size(); ++i)
                sectionButtons[i]->setBounds (m + (i % cols) * (cw + gap), y + (i / cols) * (h + gap), cw, h);
            const int rows = (sectionButtons.size() + cols - 1) / cols;
            y += juce::jmax (1, rows) * (h + gap) + 14;
        }
        // tracks
        tracksTitle = { m, y, inner, 20 };
        y += 26;
        {
            const int cols = w >= 600 ? 4 : 3, gap = 6, h = 40;
            const int cw = (inner - gap * (cols - 1)) / cols;
            for (int i = 0; i < trackButtons.size(); ++i)
                trackButtons[i]->setBounds (m + (i % cols) * (cw + gap), y + (i / cols) * (h + gap), cw, h);
            const int rows = (trackButtons.size() + cols - 1) / cols;
            y += juce::jmax (1, rows) * (h + gap) + 14;
        }
        // setlist
        setlistTitle = { m, y, inner, 20 };
        y += 26;
        for (int i = 0; i < songButtons.size(); ++i) { songButtons[i]->setBounds (m, y, inner, 46); y += 52; }
        y += 24;
        content.setSize (w, juce::jmax (y, viewport.getHeight()));
        content.repaint();
    }

    void updateStates()
    {
        const bool playing = host.isPlaying();
        playButton.setButtonText (playing ? "Stop" : (host.isCountingIn() ? "Counting in..." : "Play"));
        playButton.setColour (juce::TextButton::buttonColourId, playing ? tk::danger : tk::play);
        auto toggleLook = [] (juce::TextButton& b, bool on, juce::Colour c)
        {
            b.setColour (juce::TextButton::buttonColourId, on ? c : tk::card);
            b.setColour (juce::TextButton::textColourOffId, on ? juce::Colours::black : tk::dim);
        };
        toggleLook (clickButton, host.guideClick(), tk::queued);
        toggleLook (guideButton, host.guideCues(), juce::Colour (0xff00d9ff));
        toggleLook (loopButton, host.isLoopingSection(), tk::queued);

        const int cur = host.currentSection(), queued = host.queuedSection();
        auto* arr = host.currentArrangement();
        for (int i = 0; i < sectionButtons.size(); ++i)
        {
            auto* b = sectionButtons[i];
            const juce::Colour base = arr != nullptr && i < (int) arr->sections.size() ? ezplayback::sectionColour (*arr, i) : tk::card;
            const bool skip = arr != nullptr && i < (int) arr->sections.size() && arr->sections[(size_t) i].skip;
            if (i == cur && playing)      { b->setColour (juce::TextButton::buttonColourId, tk::play);   b->setColour (juce::TextButton::textColourOffId, juce::Colours::black); }
            else if (i == queued)         { b->setColour (juce::TextButton::buttonColourId, tk::queued); b->setColour (juce::TextButton::textColourOffId, juce::Colours::black); }
            else                          { b->setColour (juce::TextButton::buttonColourId, base.withAlpha (skip ? 0.25f : 0.55f)); b->setColour (juce::TextButton::textColourOffId, tk::bright); }
        }
        const int song = host.currentSongIndex();
        for (int i = 0; i < trackButtons.size(); ++i)
        {
            const bool on = song >= 0 && host.layerEnabled (song, trackLayers[(size_t) i]);
            trackButtons[i]->setColour (juce::TextButton::buttonColourId, on ? tk::indigo.withAlpha (0.85f) : tk::card);
            trackButtons[i]->setColour (juce::TextButton::textColourOffId, on ? juce::Colours::white : tk::faint);
        }
        for (int i = 0; i < songButtons.size(); ++i)
            songButtons[i]->setColour (juce::TextButton::buttonColourId, i == song ? tk::indigo.withAlpha (0.35f) : tk::card);
        content.repaint (nowCard);
    }

    void paintContent (juce::Graphics& g)
    {
        g.fillAll (tk::workspace);
        // now playing
        auto c = nowCard.toFloat();
        g.setColour (tk::card);
        g.fillRoundedRectangle (c, 12.0f);
        g.setColour (tk::border);
        g.drawRoundedRectangle (c.reduced (0.5f), 12.0f, 1.0f);
        auto r = nowCard.reduced (14, 10);
        const int song = host.currentSongIndex();
        g.setColour (tk::bright);
        g.setFont (juce::Font (juce::FontOptions (21.0f, juce::Font::bold)));
        g.drawText (song >= 0 ? host.songName (song) : juce::String ("No song cued -- tap Songs"), r.removeFromTop (28), juce::Justification::centredLeft, true);

        const double bpm = host.tempoBpm(), heading = host.pendingTempoBpm();
        juce::String line = juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.05 ? 0 : 1) + " BPM";
        if (heading > 0.0) line << "  " << juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")) << " " << juce::String (heading, 0);
        line << "   " << juce::String (host.beatsPerBar()) << "/4";
        g.setColour (tk::dim);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText (line, r.removeFromTop (22), juce::Justification::centredLeft, true);

        auto* arr = host.currentArrangement();
        const double barPos = host.currentBar();
        const int bars = song >= 0 ? juce::jmax (1, host.songLengthBars (song)) : 1;
        const int cur = host.currentSection();
        juce::String where = "Bar " + juce::String ((int) std::floor (barPos) + 1) + " of " + juce::String (bars);
        if (arr != nullptr && cur >= 0 && cur < (int) arr->sections.size())
            where << "   " << juce::String (juce::CharPointer_UTF8 (arr->sections[(size_t) cur].name.c_str()));
        const int q = host.queuedSection();
        if (arr != nullptr && q >= 0 && q < (int) arr->sections.size())
            where << "  " << juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92 ")) << juce::String (juce::CharPointer_UTF8 (arr->sections[(size_t) q].name.c_str()));
        g.setColour (host.isPlaying() ? tk::play : tk::faint);
        g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
        g.drawText (where, r.removeFromTop (20), juce::Justification::centredLeft, true);

        // progress strip, the sections as coloured spans
        auto p = progressArea.toFloat();
        g.setColour (tk::shell);
        g.fillRoundedRectangle (p, 4.0f);
        if (arr != nullptr)
            for (int i = 0; i < (int) arr->sections.size(); ++i)
            {
                const float x0 = p.getX() + p.getWidth() * (float) arr->sections[(size_t) i].startBar / (float) bars;
                const int next = i + 1 < (int) arr->sections.size() ? arr->sections[(size_t) i + 1].startBar : bars;
                const float x1 = p.getX() + p.getWidth() * (float) next / (float) bars;
                g.setColour (ezplayback::sectionColour (*arr, i).withAlpha (0.45f));
                g.fillRect (juce::Rectangle<float> (x0, p.getY(), juce::jmax (1.0f, x1 - x0 - 1.0f), p.getHeight()));
            }
        const float px = p.getX() + p.getWidth() * (float) juce::jlimit (0.0, 1.0, barPos / (double) bars);
        g.setColour (tk::bright);
        g.fillRect (juce::Rectangle<float> (px - 1.0f, p.getY() - 3.0f, 2.0f, p.getHeight() + 6.0f));

        // titles
        auto title = [&g] (juce::Rectangle<int> a, const juce::String& t)
        {
            g.setColour (tk::faint);
            g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)).withExtraKerningFactor (0.1f));
            g.drawText (t, a, juce::Justification::centredLeft, false);
        };
        title (sectionsTitle, sectionButtons.isEmpty() ? "SECTIONS  -  none yet (add them in PLAYBACK on a bigger screen, or Auto)" : "SECTIONS");
        title (tracksTitle, "TRACKS  -  TAP TO MUTE");
        title (setlistTitle, "SETLIST");
    }

    void contentClicked (juce::Point<int> pos)
    {
        // tap the progress strip to move through the song
        if (progressArea.expanded (0, 10).contains (pos))
        {
            const int song = host.currentSongIndex();
            if (song < 0) return;
            const double frac = juce::jlimit (0.0, 1.0, (double) (pos.x - progressArea.getX()) / (double) juce::jmax (1, progressArea.getWidth()));
            host.seekToBar (frac * (double) juce::jmax (1, host.songLengthBars (song)));
        }
    }

    void timerCallback() override { refresh(); }

    ezplayback::PlaybackHost& host;
    juce::Viewport viewport;
    Content content { *this };
    juce::TextButton songsButton, settingsButton;
    juce::TextButton prevSongButton, prevSectionButton, playButton, nextSectionButton, nextSongButton;
    juce::TextButton clickButton, guideButton, countInButton, tempoDownButton, tempoUpButton, loopButton;
    juce::OwnedArray<juce::TextButton> sectionButtons, trackButtons, songButtons;
    std::vector<int> trackLayers;
    juce::StringArray builtNames;
    int builtSong { -2 }, builtSongs { -1 }, builtSections { -1 }, builtTracks { -1 };
    int topInset { 0 };
    juce::Rectangle<int> topBar, brandArea, nowCard, progressArea, sectionsTitle, tracksTitle, setlistTitle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhoneView)
};

/** True on a phone: iOS or Android with a short side under 600 points
    (an iPad's is 744 or more), or anywhere when started with --phone. */
inline bool& forcePhoneLayout() { static bool force = false; return force; }

inline bool isPhone()
{
    if (forcePhoneLayout()) return true;
   #if JUCE_IOS || JUCE_ANDROID
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        return juce::jmin (d->totalArea.getWidth(), d->totalArea.getHeight()) < 600;
   #endif
    return false;
}

} // namespace ezphone
