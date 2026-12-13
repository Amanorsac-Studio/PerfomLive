// ============================================================================
//  SongsBrowser.h -- the LIBRARY's SONGS category: every complete multitrack
//  the performer has, in one list, whatever it came from.
//
//  Owner: "one library ... separate the songs I put in myself from the ones
//  from the store ... allow multiple folders." So a song card carries a
//  source badge -- MY SONGS (a folder of the owner's) or STORE (installed
//  from the Amanorsac Store, with its rental clock) -- and a second row of
//  chips narrows to one source. The owner's song folders (as many as they
//  like) are scanned on this panel's own worker; the store's songs are
//  handed in by the host, which knows the store.
//
//  Playing, loading, removing and remembering go out through callbacks:
//  the audio and the rows belong to SessionComponent.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include "SongsLibrary.h"

namespace ezsongs
{

class SongsBrowser : public juce::Component, private juce::Timer
{
public:
    std::function<void (const Song&)> onPlay;       // play the whole multitrack
    std::function<void()> onStop;
    std::function<bool (const Song&)> isPlaying;    // is this song the one sounding now
    std::function<void (const Song&)> onLoad;       // onto the first free row
    std::function<int (const Song&)> rowOf;         // the row this song is on, or -1
    std::function<void (const Song&)> onRemove;     // off that row
    std::function<juce::String (int)> rowLabel;     // "4/4 A1", as PERFORM names it
    std::function<void (const juce::StringArray&)> onRootsChanged;   // the owner's folders changed

    SongsBrowser()
    {
        auto chip = [this] (juce::TextButton& b, const juce::String& text, int group, std::function<void()> fn)
        {
            b.setButtonText (text);
            b.setClickingTogglesState (group > 0);
            if (group > 0) b.setRadioGroupId (group);
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff151527));
            b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff7c5cff));
            b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xfff2f0ff));
            b.onClick = std::move (fn);
            addAndMakeVisible (b);
        };
        chip (allChip, "ALL SONGS", 7001, [this] { sourceFilter.clear(); rebuildRows(); });
        chip (mineChip, "MY SONGS", 7001, [this] { sourceFilter = "mine"; rebuildRows(); });
        chip (storeChip, "STORE", 7001, [this] { sourceFilter = "store"; rebuildRows(); });
        allChip.setToggleState (true, juce::dontSendNotification);
        chip (foldersButton, "Folders...", 0, [this] { showFoldersMenu(); });
        chip (rescanButton, "Rescan", 0, [this] { rescan(); });

        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        startTimerHz (4);   // the play marks and ON ROW tags follow the app
    }

    ~SongsBrowser() override { pool.removeAllJobs (true, 2000); }

    //-- from the host -----------------------------------------------------------
    /** The owner's folders; the remembered index is shown at once and the
        folders are rescanned when they weren't the ones indexed. */
    void setRoots (const juce::StringArray& r)
    {
        roots = r;
        juce::StringArray indexed;
        auto saved = loadIndex (indexed);
        if (indexed == roots && ! saved.empty()) { mine = std::move (saved); rebuildRows(); }
        else { mine.clear(); rebuildRows(); rescan(); }
    }
    const juce::StringArray& getRoots() const { return roots; }

    /** The store's installed songs, from the host. */
    void setStoreSongs (std::vector<Song> s) { store = std::move (s); rebuildRows(); }

    /** The library's search box applies here too. */
    void setSearch (const juce::String& text) { if (search != text) { search = text; rebuildRows(); } }

    /** Every song the browser knows, both sources. */
    std::vector<Song> allSongs() const { auto out = mine; out.insert (out.end(), store.begin(), store.end()); return out; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0c0c17));
        g.setColour (juce::Colour (0xffa3a6cc));
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        juce::String line;
        if (scanning) line = "scanning your folders...";
        else line = juce::String ((int) mine.size()) + " of yours" + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String ((int) store.size()) + " from the store";
        g.drawText (line, countLineArea, juce::Justification::centredLeft, true);
        if (rows.empty() && ! scanning)
        {
            g.setColour (juce::Colour (0xff6f7099));
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            juce::String why;
            if (roots.isEmpty() && store.empty()) why = "Add a folder of your multitracks with Folders... -- one folder per song, named like \"Title-Album-Key-72.00bpm\" with the stems inside. Songs you buy on the store appear here too.";
            else if (search.isNotEmpty()) why = "No song matches \"" + search + "\".";
            else if (sourceFilter == "store") why = "No store songs installed yet. Open STORE, then Install a song from My songs.";
            else if (sourceFilter == "mine") why = "No songs found in your folders.";
            else why = "No songs yet.";
            g.drawFittedText (why, viewport.getBounds().reduced (24), juce::Justification::centredTop, 4);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        // A phone held upright (PhoneLibraryPage, Main.cpp): the chips get the
        // first line to themselves, Folders and Rescan and the count the second.
        const bool narrow = getWidth() < 480;
        auto top = r.removeFromTop (34).reduced (0, 4);
        auto second = narrow ? r.removeFromTop (34).reduced (0, 4) : top;
        rescanButton.setBounds (second.removeFromRight (74)); second.removeFromRight (6);
        foldersButton.setBounds (second.removeFromRight (90));
        juce::Font f (juce::FontOptions (13.0f));
        for (auto* b : { &allChip, &mineChip, &storeChip })
        {
            b->setBounds (top.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (f, b->getButtonText()) + (narrow ? 20 : 28)));
            top.removeFromLeft (4);
        }
        chipsRight = storeChip.getRight();
        countLineArea = narrow ? second.withTrimmedRight (8)
                               : juce::Rectangle<int> (chipsRight + 16, 0, juce::jmax (0, getWidth() - 180 - chipsRight - 16), 34);
        r.removeFromTop (6);
        viewport.setBounds (r);
        const int w = viewport.getMaximumVisibleWidth();
        list.setSize (w, juce::jmax (1, (int) rows.size() * kRowH));
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * kRowH, w, kRowH - 6);
    }

private:
    static constexpr int kRowH = 68;

    class Row : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Row (SongsBrowser& b, const Song& s) : browser (b), song (s)
        {
            play.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")));
            play.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a2f6b));
            play.setColour (juce::TextButton::textColourOffId, juce::Colour (0xfff2f0ff));
            play.setEnabled (! song.archived);
            play.onClick = [this]
            {
                const bool playing = browser.isPlaying && browser.isPlaying (song);
                if (playing) { if (browser.onStop) browser.onStop(); }
                else if (browser.onPlay) browser.onPlay (song);
            };
            addAndMakeVisible (play);
            // a quiet button on every row; the one loud thing in a row is the song
            load.setButtonText ("Load");
            load.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1e1e36));
            load.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffc7bcff));
            load.setVisible (! song.archived);
            play.setVisible (! song.archived);
            load.onClick = [this]
            {
                if (onRow >= 0) { if (browser.onRemove) browser.onRemove (song); }
                else if (browser.onLoad) browser.onLoad (song);
            };
            addAndMakeVisible (load);
            setTooltip (song.folder.getFullPathName());
        }

        void refreshState()
        {
            const bool now = browser.isPlaying && browser.isPlaying (song);
            if (now != playing) { playing = now; play.setButtonText (juce::String (juce::CharPointer_UTF8 (playing ? "\xe2\x96\xa0" : "\xe2\x96\xb6"))); repaint(); }
            const int row = browser.rowOf ? browser.rowOf (song) : -1;
            if (row != onRow)
            {
                onRow = row;
                load.setButtonText (onRow >= 0 ? "Remove" : "Load");
                load.setColour (juce::TextButton::buttonColourId, onRow >= 0 ? juce::Colour (0xff12331f) : juce::Colour (0xff1e1e36));
                load.setColour (juce::TextButton::textColourOffId, onRow >= 0 ? juce::Colour (0xff7ee2a0) : juce::Colour (0xffc7bcff));
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto a = getLocalBounds().toFloat();
            if (song.archived) g.setOpacity (0.55f);
            g.setColour (playing ? juce::Colour (0xff1e1e36) : isMouseOver (true) ? juce::Colour (0xff1a1a30) : juce::Colour (0xff151527));
            g.fillRoundedRectangle (a, 8.0f);
            g.setColour (playing ? juce::Colour (0xff7c5cff) : juce::Colour (0xff2b2b4d));
            g.drawRoundedRectangle (a.reduced (0.5f), 8.0f, 1.0f);
            auto r = getLocalBounds().reduced (10, 8);
            auto art = r.removeFromLeft (r.getHeight()).toFloat();
            const auto img = browser.coverFor (song);
            if (img.isValid())
            {
                juce::Graphics::ScopedSaveState s (g);
                juce::Path clip; clip.addRoundedRectangle (art, 5.0f); g.reduceClipRegion (clip);
                g.drawImage (img, art, juce::RectanglePlacement::fillDestination);
            }
            else
            {
                g.setColour (juce::Colour (0xff0f0f1d)); g.fillRoundedRectangle (art, 5.0f);
                g.setColour (juce::Colour (0xff6f7099)); g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
                g.drawText (song.display().substring (0, 1).toUpperCase(), art.toNearestInt(), juce::Justification::centred, false);
            }
            r.removeFromLeft (12);
            r.removeFromRight (getWidth() < 420 ? 118 : 160);   // Play and Load (narrower on a phone held upright)

            // the source badge, top right of the text block -- only when both kinds are in the list
            if (browser.showsBothSources())
            {
                const bool fromStore = song.source == "store";
                const juce::String badge = fromStore ? (song.badge.isNotEmpty() ? "STORE " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " " + song.badge : juce::String ("STORE")) : juce::String ("MY SONGS");
                const juce::Colour c = fromStore ? juce::Colour (0xffffc933) : juce::Colour (0xff3dffc0);
                juce::Font bf (juce::FontOptions (10.0f, juce::Font::bold));
                const int bw = juce::GlyphArrangement::getStringWidthInt (bf, badge) + 14;
                auto b = juce::Rectangle<int> (r.getRight() - bw, r.getY() + 2, bw, 18).toFloat();
                g.setColour (c.withAlpha (0.16f)); g.fillRoundedRectangle (b, 9.0f);
                g.setColour (c); g.setFont (bf.withExtraKerningFactor (0.08f));
                g.drawText (badge, b.toNearestInt(), juce::Justification::centred, false);
                r.removeFromRight (bw + 8);
            }

            g.setColour (juce::Colour (0xfff2f0ff));
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawText (song.display(), r.removeFromTop (22), juce::Justification::centredLeft, true);
            g.setColour (juce::Colour (0xffa3a6cc));
            g.setFont (juce::Font (juce::FontOptions (12.5f)));
            g.drawText ((song.album.isNotEmpty() ? song.album + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) : juce::String()) + song.details(), r.removeFromTop (18), juce::Justification::centredLeft, true);
            if (song.archived)
            {
                g.setColour (juce::Colour (0xffffc933));
                g.setFont (juce::Font (juce::FontOptions (11.5f)));
                g.drawText ("Unzip this folder to use it", r, juce::Justification::centredLeft, true);
            }
            else if (onRow >= 0)
            {
                g.setColour (juce::Colour (0xff22c55e));
                g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
                g.drawText ("ON " + (browser.rowLabel ? browser.rowLabel (onRow).toUpperCase() : "ROW " + juce::String (onRow + 1)), r, juce::Justification::centredLeft, true);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 14);
            load.setBounds (r.removeFromRight (getWidth() < 420 ? 64 : 78));
            r.removeFromRight (8);
            play.setBounds (r.removeFromRight (40));
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

        SongsBrowser& browser;
        Song song;
        juce::TextButton play, load;
        bool playing { false };
        int onRow { -1 };
    };

    void timerCallback() override { for (auto& r : rows) r->refreshState(); }

    //-- the owner's folders -----------------------------------------------------
    void showFoldersMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Your song folders");
        for (int i = 0; i < roots.size(); ++i) m.addItem (100 + i, "Remove  " + roots[i]);
        if (! roots.isEmpty()) m.addSeparator();
        m.addItem (1, "Add a folder...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&foldersButton), [this] (int r)
        {
            if (r == 1) addFolder();
            else if (r >= 100 && r - 100 < roots.size()) { roots.remove (r - 100); rootsChanged(); }
        });
    }

    void addFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a folder that holds your songs (one folder per song)",
                                                       roots.isEmpty() ? juce::File::getSpecialLocation (juce::File::userMusicDirectory) : juce::File (roots[roots.size() - 1]));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.isDirectory()) return;
            roots.addIfNotAlreadyThere (f.getFullPathName());
            rootsChanged();
        });
    }

    void rootsChanged()
    {
        if (onRootsChanged) onRootsChanged (roots);
        mine.clear(); rebuildRows();
        rescan();
    }

    void rescan()
    {
        if (scanning) return;
        scanning = true;
        repaint();
        const auto r = roots;
        juce::Component::SafePointer<SongsBrowser> safe (this);
        pool.addJob ([safe, r]
        {
            auto found = scanSongsFolders (r, [safe] { return safe == nullptr; });
            juce::MessageManager::callAsync ([safe, r, found]
            {
                if (safe == nullptr) return;
                safe->scanning = false;
                if (safe->roots != r) return;
                safe->mine = found;
                saveIndex (r, found);
                safe->rebuildRows();
            });
        });
    }

    bool showsBothSources() const { return sourceFilter.isEmpty() && ! mine.empty() && ! store.empty(); }

    void rebuildRows()
    {
        rows.clear();
        const auto q = search.trim();
        auto add = [&] (const std::vector<Song>& from, bool archived)   // playable songs first; folders still zipped go last
        {
            for (const auto& s : from)
            {
                if (s.archived != archived) continue;
                if (q.isNotEmpty() && ! (s.title.containsIgnoreCase (q) || s.album.containsIgnoreCase (q) || s.key.equalsIgnoreCase (q) || s.folder.getFileName().containsIgnoreCase (q))) continue;
                auto* row = new Row (*this, s);
                rows.emplace_back (row);
                list.addAndMakeVisible (row);
            }
        };
        for (bool archived : { false, true })
        {
            if (sourceFilter != "store") add (mine, archived);
            if (sourceFilter != "mine") add (store, archived);
        }
        resized();
        repaint();
    }

    /** A 96 px thumbnail of the cover, decoded on the worker once. */
    juce::Image coverFor (const Song& s)
    {
        if (s.cover == juce::File()) return {};
        const auto key = s.cover.getFullPathName();
        if (auto it = covers.find (key); it != covers.end()) return it->second;
        if (! coversRequested.insert (key).second) return {};
        juce::Component::SafePointer<SongsBrowser> safe (this);
        const auto file = s.cover;
        pool.addJob ([safe, file, key]
        {
            juce::Image img = juce::ImageFileFormat::loadFrom (file);
            if (img.isValid()) img = img.rescaled (96, 96, juce::Graphics::highResamplingQuality);
            juce::MessageManager::callAsync ([safe, key, img] { if (safe != nullptr) { safe->covers[key] = img; safe->list.repaint(); } });
        });
        return {};
    }

    juce::StringArray roots;
    std::vector<Song> mine, store;
    juce::String sourceFilter, search;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton allChip, mineChip, storeChip, foldersButton, rescanButton;
    int chipsRight { 0 };
    juce::Rectangle<int> countLineArea;   // "3 of yours · 2 from the store"
    juce::Viewport viewport;
    juce::Component list;
    std::map<juce::String, juce::Image> covers;
    std::set<juce::String> coversRequested;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ThreadPool pool { 1 };
    bool scanning { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongsBrowser)
};

} // namespace ezsongs
