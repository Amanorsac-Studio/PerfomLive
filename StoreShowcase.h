// ============================================================================
//  StoreShowcase.h -- the STORE page: the Amanorsac Store, inside PerformLive.
//
//  Owner: "the store on the app must be an exact replica of the store on
//  the website." So this page follows amanorsac.studio/store/ (its store.js)
//  section for section and rule for rule -- the same data (the public
//  store_shelf view and store_creators), the same sections in the same
//  order, the same album rule (a version labelled Album or EP), the same
//  "newest" (approved_at), the same themes (words in the title) and genres
//  (where the artist is from), the same generated covers in each maker's
//  colour -- drawn in the app's own look, which the website shares.
//
//  Two things differ on purpose: the page opens on the creator sign-up
//  banner (owner: "prominent at the top"), and nothing is bought here: each
//  item's "Buy on amanorsac.studio" opens its page on the website, and what
//  the account owns appears in the library on every device. No payment ever
//  goes through the app. iPhone and iPad never show this page at all
//  (ezamano::storeBrowsingAllowed).
//
//  The page owns no network: everything goes out through the on...
//  callbacks and comes back through the set... calls (Main.cpp holds the
//  one ezamano::Client).
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include "CreatorsTab.h"      // creators::kEmail, kInstagram, kInstagramUrl -- one source for the contacts
#include "UiArt.h"            // the studio logo and the creators' WhatsApp QR code
#include "AmanorsacStore.h"   // the catalogue, holdings and credits types

namespace ezstore
{

namespace tokens
{
    const juce::Colour ground   { 0xff07070f };
    const juce::Colour card     { 0xff151527 };
    const juce::Colour cardHi   { 0xff1e1e36 };
    const juce::Colour sunken   { 0xff0f0f1d };
    const juce::Colour border   { 0xff2b2b4d };
    const juce::Colour bright   { 0xfff2f0ff };
    const juce::Colour dim      { 0xffa3a6cc };
    const juce::Colour faint    { 0xff6f7099 };
    const juce::Colour indigo   { 0xff7c5cff };
    const juce::Colour indigoDim{ 0xff3a2f6b };
    const juce::Colour link     { 0xffa08bff };
    const juce::Colour gold     { 0xffffc933 };
    const juce::Colour green    { 0xff22c55e };
    const juce::Colour danger   { 0xffff3b5c };
}

inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
inline const juce::String& dot() { static const juce::String d = u8 (" \xc2\xb7 "); return d; }

//==============================================================================
//  The website's own helpers, so colours and covers come out the same.
//==============================================================================
/** FNV-1a over UTF-16 units, as store.js's hash(). */
inline juce::uint32 fnv (const juce::String& s)
{
    juce::uint32 h = 2166136261u;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        juce::uint32 c = (juce::uint32) *p;
        if (c >= 0x10000) { c -= 0x10000; h ^= 0xd800 + (c >> 10); h *= 16777619u; h ^= 0xdc00 + (c & 0x3ff); h *= 16777619u; continue; }
        h ^= c; h *= 16777619u;
    }
    return h;
}

/** A maker's colour: the eight lane colours, picked by their slug. */
inline juce::Colour personColour (const juce::String& slug)
{
    static const juce::uint32 cols[] = { 0xff00d9ff, 0xffa855f7, 0xffff2d95, 0xffffa62b, 0xff3dffc0, 0xff4d7cff, 0xffb6ff2e, 0xffff5c3b };
    return juce::Colour (cols[fnv (slug) % 8]);
}

inline juce::String initialsOf (const juce::String& name)
{
    auto parts = juce::StringArray::fromTokens (name.trim(), " ", "");
    parts.removeEmptyStrings();
    if (parts.isEmpty()) return "?";
    return (parts[0].substring (0, 1) + (parts.size() > 1 ? parts[parts.size() - 1].substring (0, 1) : juce::String())).toUpperCase();
}

inline juce::StringArray wrapWords (const juce::String& t, int max)
{
    juce::StringArray out;
    juce::String line;
    for (const auto& w : juce::StringArray::fromTokens (t, " ", ""))
    {
        if (w.isEmpty()) continue;
        if ((line + " " + w).trim().length() > max && line.isNotEmpty()) { out.add (line); line = w; }
        else line = (line + " " + w).trim();
    }
    if (line.isNotEmpty()) out.add (line);
    if (out.size() > 1 && out[out.size() - 1].length() <= 2) { out.set (out.size() - 2, out[out.size() - 2] + " " + out[out.size() - 1]); out.remove (out.size() - 1); }
    while (out.size() > 4) out.remove (out.size() - 1);
    return out;
}

/** The website's generated cover: the maker's colour into the dark, three
    faint rings placed by the version id, the title set big, the maker's
    name at the foot. All in a 400-unit square scaled to r. */
inline void drawStoreCover (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& versionId, const juce::String& title,
                            const juce::String& creatorSlug, const juce::String& creatorName, float radius = 6.0f)
{
    juce::Graphics::ScopedSaveState saved (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, radius);
    g.reduceClipRegion (clip);
    const float k = r.getWidth() / 400.0f;
    g.setGradientFill (juce::ColourGradient (personColour (creatorSlug), r.getX(), r.getY(), tokens::sunken, r.getRight(), r.getBottom(), false));
    g.fillRect (r);
    juce::uint32 seed = fnv (versionId.isEmpty() ? juce::String ("x") : versionId);
    g.setColour (tokens::bright.withAlpha (0.12f));
    for (int i = 0; i < 3; ++i)
    {
        seed = seed * 1103515245u + 12345u;
        const float cx = 240.0f + (float) (seed % 140u), cy = 60.0f + (float) ((seed >> 8) % 120u), rad = 70.0f + (float) ((seed >> 16) % 90u);
        g.drawEllipse (r.getX() + (cx - rad) * k, r.getY() + (cy - rad) * k, rad * 2.0f * k, rad * 2.0f * k, juce::jmax (0.8f, 1.5f * k));
    }
    const auto lines = wrapWords (title, 13);
    const float size = (lines.size() > 2 ? 34.0f : 40.0f);
    const float y0 = 300.0f - (float) (lines.size() - 1) * size;
    g.setColour (tokens::bright);
    g.setFont (juce::Font (juce::FontOptions (size * k, juce::Font::bold)));
    for (int i = 0; i < lines.size(); ++i)
        g.drawSingleLineText (lines[i], (int) (r.getX() + 28.0f * k), (int) (r.getY() + (y0 + (float) i * size) * k));
    if (r.getWidth() >= 90.0f)
    {
        g.setColour (tokens::bright.withAlpha (0.8f));
        g.setFont (juce::Font (juce::FontOptions (15.0f * k)));
        g.drawSingleLineText (creatorName, (int) (r.getX() + 28.0f * k), (int) (r.getY() + 356.0f * k));
    }
}

/** A round avatar: the maker's colour and their initials in dark ink. */
inline void drawStoreAvatar (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& slug, const juce::String& name, bool hovered = false)
{
    g.setColour (personColour (slug));
    g.fillEllipse (r);
    g.setColour (juce::Colour (0xff0b0a14));
    g.setFont (juce::Font (juce::FontOptions (r.getHeight() * 0.36f, juce::Font::bold)));
    g.drawText (initialsOf (name), r.toNearestInt(), juce::Justification::centred, false);
    if (hovered) { g.setColour (tokens::bright); g.drawEllipse (r.reduced (1.0f), 2.0f); }
}

//==============================================================================
//  Themes (words in the title) and genres (where the artist is from), and
//  the countries the website counts as African -- all as store.js has them.
//==============================================================================
struct Theme { const char* id; const char* name; juce::uint32 a, b; const char* words; const char* countries; };

inline const std::vector<Theme>& themes()
{
    static const std::vector<Theme> t = {
        { "praise",    "Praise",    0xff7a5a1e, 0xff2b230f, "praise|hallelujah|alleluia|glory|worthy|magnif|exalt|celebrat|thank|ayeyi", "" },
        { "worship",   "Worship",   0xff22336d, 0xff0f1530, "worship|holy|adore|bow|presence|majesty|reign|throne|altar", "" },
        { "communion", "Communion", 0xff1f5d64, 0xff0e2a2e, "communion|table|bread|blood|cross|calvary|lamb|remember|sacrifice", "" },
        { "healing",   "Healing",   0xff2a4370, 0xff121d33, "heal|restor|miracle|deliver|whole|balm|breakthrough|peace", "" },
        { "afro-gospel",      "Afro Gospel",      0xff1f5a3a, 0xff0f2a1c, "", "Nigeria|Ghana" },
        { "highlife-praise",  "Highlife Praise",  0xff55621f, 0xff262d0f, "", "Ghana" },
        { "amapiano-worship", "Amapiano Worship", 0xff6b5a1e, 0xff2b240e, "", "South Africa" },
        { "christmas", "Christmas", 0xff7a2a4a, 0xff2f1020, "christmas|noel|emmanuel|immanuel|bethlehem|born|silent night|joy to the world|manger", "" },
    };
    return t;
}

inline bool isAfrican (const juce::String& country)
{
    static const juce::StringArray africa = juce::StringArray::fromTokens (
        u8 ("Ghana|Nigeria|Kenya|Rwanda|South Africa|Tanzania|Uganda|Zambia|Zimbabwe|Malawi|Ethiopia|Cameroon|Togo|Benin|Senegal|Mozambique|"
            "Botswana|Namibia|Congo|DR Congo|Angola|Sierra Leone|Liberia|Gambia|Burundi|Sudan|Egypt|Morocco|Eritrea|Somalia|Madagascar|"
            "Lesotho|Eswatini|Mali|Burkina Faso|Gabon|C\xc3\xb4te d\xe2\x80\x99Ivoire|Ivory Coast"), "|", "");
    return africa.contains (country);
}

struct Lane { const char* id; const char* name; juce::uint32 colour; };
inline const std::vector<Lane>& lanes()
{
    static const std::vector<Lane> l = {
        { "songs", "Songs", 0xff00d9ff }, { "pads", "Pads", 0xffa855f7 }, { "loops", "Loops", 0xffff2d95 },
        { "templates", "Templates", 0xffffa62b }, { "clicks", "Click & guide", 0xff3dffc0 }, { "charts", "Charts", 0xffb6ff2e },
        { "fx", "FX", 0xffffd84d }, { "textures", "Textures", 0xff5ee0a8 },   // the website's own list, in its order
    };
    return l;
}

/** The website's SOUNDS_ONLY switch (store.js): for now the shelf shows only
    the studio's own pads and FX. The catalogue songs stay in the database
    and come back, here as there, the moment this is false. The filter is
    in setCatalogue, so search, item pages and creator pages all follow it. */
inline constexpr bool kSoundsOnly = true;
inline bool isSoundLane (const juce::String& lane) { return lane == "pads" || lane == "fx" || lane == "textures" || lane == "loops"; }   // store.js SOUND_LANES
inline const char* soundLanesQuery() { return kSoundsOnly ? "pads,fx,textures,loops" : ""; }

inline const juce::StringArray& slotLabels()
{
    static const juce::StringArray s { "Click", "Guide", "Drums", "Bass", "Keys", "Guitars", "Piano", "Aux keys", "Horns", "Backing vocals" };
    return s;
}

//==============================================================================
class StoreShowcase : public juce::Component
{
public:
    std::function<void()> onOpenCreators;                                    // the full creators page
    std::function<void()> onSignIn;                                          // STORE's sign-in page
    std::function<void()> onBuyCredits;                                      // amanorsac.studio's credits page
    std::function<void()> onRefresh;                                         // "Try again" after a failed load
    std::function<void (const juce::String& versionId, bool rent)> onSpend;  // a confirmed rent or buy
    std::function<void (const juce::String& versionId)> onInstall;           // fetch and build
    std::function<void (const juce::String& versionId)> onOpenSong;          // already on disk: onto a row
    std::function<void (const juce::String& url, std::function<void (juce::Image)>)> onFetchImage;

    StoreShowcase()
    {
        page.owner = this;
        viewport.setViewedComponent (&page, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (viewport);
    }

    void paint (juce::Graphics& g) override { g.fillAll (tokens::ground); }
    void resized() override { viewport.setBounds (getLocalBounds()); relayout(); }

    //-- from the host -----------------------------------------------------------
    /** True when the shelf is different from the one already shown. */
    bool setCatalogue (ezamano::Catalogue c)
    {
        if (kSoundsOnly)
        {
            auto& items = c.items;
            items.erase (std::remove_if (items.begin(), items.end(), [] (const ezamano::ShelfItem& it) { return ! isSoundLane (it.lane); }), items.end());
            juce::StringArray makers;
            for (const auto& it : items) makers.addIfNotAlreadyThere (it.creatorSlug);
            auto& people = c.creators;
            people.erase (std::remove_if (people.begin(), people.end(), [&makers] (const auto& p) { return ! makers.contains (p.slug); }), people.end());
        }
        // the shelf is re-read often while STORE is open: nothing moves unless something changed
        juce::String sig (c.loaded ? "ok" : "failed:" + c.error);
        for (const auto& it : c.items)
            sig << '|' << it.versionId << ':' << it.title << ':' << it.status << ':' << it.label << ':' << it.lane << ':' << it.artKey
                << ':' << it.buyCents << ':' << it.rentCents << ':' << it.priceCredits;
        for (const auto& p : c.creators) sig << '|' << p.slug << ':' << p.name;
        const bool changed = sig != catalogueSignature;
        catalogueSignature = sig;
        if (! changed) return false;
        catalogue = std::move (c); page.rebuildIndex(); relayout();
        return true;
    }
    juce::String catalogueSignature;
    const ezamano::Catalogue& getCatalogue() const { return catalogue; }
    void setAccount (bool isSignedIn, int creditBalance) { signedIn = isSignedIn; credits = creditBalance; if (! signedIn) confirming = false; relayout(); }
    void setHoldings (std::map<juce::String, ezamano::Holding> h)
    {
        const bool same = h.size() == holdings.size() && std::equal (h.begin(), h.end(), holdings.begin(), [] (const auto& a, const auto& b)
            { return a.first == b.first && a.second.kind == b.second.kind && a.second.expiresAt == b.second.expiresAt && a.second.installed == b.second.installed; });
        if (same) return;
        holdings = std::move (h); relayout();
    }
    void setBusy (const juce::String& versionId) { busyVersion = versionId; relayout(); }
    void setNotice (const juce::String& versionId, const juce::String& text, bool isError) { notice = { versionId, text, isError }; confirming = false; relayout(); }

private:
    enum class View { home, list, song, artist, creators };
    enum class Kind { signUp, email, instagram, details, credits, back, retry, refresh,
                      chip, viewAll, songRow, card, circle, maker, apply, tile, person, country, syncMail,
                      artistLink, youtube, channel, apple, prodRent, prodBuy, next, confirm, cancel, buyCredits, signIn,
                      open, install, upgrade, versionRow };

    struct Hot { juce::Rectangle<int> area; Kind kind; juce::String label; int index { -1 }; juce::String key; };
    struct Notice { juce::String versionId, text; bool error { false }; };

    void relayout() { page.layoutFor (viewport.getMaximumVisibleWidth()); }

    const ezamano::Holding* holdingOf (const juce::String& versionId) const
    {
        auto it = holdings.find (versionId);
        if (it == holdings.end()) return nullptr;
        if (it->second.kind == "rent" && it->second.expiresAt > 0 && it->second.expiresAt < juce::Time::currentTimeMillis()) return nullptr;
        return &it->second;
    }
    static int daysLeft (juce::int64 ms) { return (int) juce::jmax ((juce::int64) 0, (ms - juce::Time::currentTimeMillis() + 86399999) / 86400000); }
    static juce::String creditsText (int n) { return n <= 0 ? juce::String ("Free") : juce::String (n) + (n == 1 ? " credit" : " credits"); }
    /** "$4.99": the website's own prices. Nothing is paid for in the app. */
    static juce::String money (int cents) { return cents <= 0 ? juce::String ("Free") : "$" + juce::String (cents / 100) + "." + juce::String (cents % 100).paddedLeft ('0', 2); }
    static juce::String priceLine (const ezamano::ShelfItem& it)
    {
        if (it.priceCredits > 0) return creditsText (it.priceCredits) + dot() + money (it.priceCredits * 50);   // as the website shows it: one credit is $0.50
        if (it.rentCents > 0 && it.buyCents > 0) return "Rent " + money (it.rentCents) + dot() + "Buy " + money (it.buyCents);
        return money (juce::jmax (it.rentCents, it.buyCents));
        return it.rentCredits > 0 && it.buyCredits > 0 ? juce::String (it.rentCredits) + dot() + juce::String (it.buyCredits) + " credits"
                                                       : creditsText (juce::jmax (it.rentCredits, it.buyCredits));
    }

    //==========================================================================
    class Page : public juce::Component
    {
    public:
        StoreShowcase* owner { nullptr };

        Page()
        {
            search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
            search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
            search.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
            search.setColour (juce::TextEditor::textColourId, tokens::bright);
            search.setColour (juce::TextEditor::highlightColourId, tokens::indigo.withAlpha (0.4f));
            search.setTextToShowWhenEmpty (kSoundsOnly ? "Search pads, loops and FX" : "Search songs, artists, creators", tokens::faint);
            search.setFont (juce::Font (juce::FontOptions (13.5f)));
            search.setIndents (40, 9);
            search.setInputRestrictions (80);
            search.onReturnKey = [this]
            {
                const auto q = search.getText().trim();
                if (q.isEmpty()) goHome(); else go ({ View::list, "q", q, {} });
            };
            search.onEscapeKey = [this] { search.clear(); goHome(); };
            addAndMakeVisible (search);
        }

        //-- navigation (a small history for Back) --------------------------------
        struct Place { View view { View::home }; juce::String what, key, extra; };

        void go (Place p)
        {
            history.push_back (place);
            place = p;
            owner->confirming = false;
            owner->chooseRent = true;
            if (p.view != View::list || p.what != "q") search.clear();
            layoutFor (getWidth());
            scrollTo (0);
        }
        void goHome() { history.clear(); place = {}; owner->confirming = false; layoutFor (getWidth()); scrollTo (0); }
        void back()
        {
            if (history.empty()) { goHome(); return; }
            place = history.back(); history.pop_back();
            owner->confirming = false;
            layoutFor (getWidth());
            scrollTo (0);
        }
        void scrollTo (int y) { if (auto* vp = findParentComponentOfClass<juce::Viewport>()) vp->setViewPosition (0, juce::jmax (0, y)); }

        //-- derived lists, rebuilt when the catalogue arrives -------------------
        void rebuildIndex()
        {
            const auto& cat = owner->catalogue;
            byCreator.clear();
            for (int i = 0; i < (int) cat.items.size(); ++i) byCreator[cat.items[(size_t) i].creatorSlug].push_back (i);
            countryOfSlug.clear();
            for (const auto& c : cat.creators) countryOfSlug[c.slug] = c.country;
        }

        juce::String countryOf (const ezamano::ShelfItem& it) const
        {
            auto f = countryOfSlug.find (it.creatorSlug);
            return f != countryOfSlug.end() ? f->second : it.country;
        }

        bool themeMatch (const Theme& t, const ezamano::ShelfItem& it) const
        {
            if (juce::String (t.countries).isNotEmpty()) return juce::StringArray::fromTokens (t.countries, "|", "").contains (countryOf (it));
            const auto text = it.title + " " + it.album;
            for (const auto& w : juce::StringArray::fromTokens (t.words, "|", "")) if (text.containsIgnoreCase (w)) return true;
            return false;
        }

        std::vector<int> itemsWhere (std::function<bool (const ezamano::ShelfItem&)> keep) const
        {
            std::vector<int> out;
            const auto& items = owner->catalogue.items;
            for (int i = 0; i < (int) items.size(); ++i) if (keep (items[(size_t) i])) out.push_back (i);
            return out;
        }
        void byNewest (std::vector<int>& v) const
        {
            const auto& items = owner->catalogue.items;
            std::stable_sort (v.begin(), v.end(), [&items] (int a, int b) { return items[(size_t) a].released > items[(size_t) b].released; });
        }
        void bySales (std::vector<int>& v) const
        {
            const auto& items = owner->catalogue.items;
            std::stable_sort (v.begin(), v.end(), [&items] (int a, int b)
            {
                const auto& x = items[(size_t) a]; const auto& y = items[(size_t) b];
                return x.sales != y.sales ? x.sales > y.sales : x.released > y.released;
            });
        }

        //======================================================================
        void layoutFor (int width)
        {
            if (owner == nullptr || width <= 0) return;
            hots.clear(); texts.clear(); boxes.clear(); anchors.clear();
            margin = juce::jmax (20, width / 30);
            w = juce::jmax (360, width) - margin * 2;
            int y = 20;

            if (place.view == View::home) y = layoutHero (y);
            y = layoutHeader (y);

            if (! owner->catalogue.loaded)
            {
                const bool failed = owner->catalogue.error.isNotEmpty();
                boxes.push_back ({ { margin, y, w, failed ? 110 : 60 }, 0 });
                text ({ margin + 18, y + 16, w - 36, 30 }, failed ? "The store could not load. " + owner->catalogue.error : juce::String ("Loading..."), 14.5f, false, tokens::dim);
                if (failed) hots.push_back ({ { margin + 18, y + 56, 120, 38 }, Kind::retry, "Try again" });
                y += 140;
            }
            else switch (place.view)
            {
                case View::home:     y = layoutHome (y); break;
                case View::list:     y = layoutList (y); break;
                case View::song:     y = layoutSong (y); break;
                case View::artist:   y = layoutArtist (y); break;
                case View::creators: y = layoutCreators (y); break;
            }

            setSize (width, y + 40);
            repaint();
        }

        //======================================================================
        void paint (juce::Graphics& g) override
        {
            g.fillAll (tokens::ground);
            if (owner == nullptr) return;
            const auto clip = g.getClipBounds();
            if (place.view == View::home) paintHero (g);
            paintHeader (g);
            for (const auto& b : boxes)
            {
                const auto a = b.first.toFloat();
                g.setColour (b.second == 2 ? tokens::card.interpolatedWith (tokens::indigo, 0.08f) : tokens::card);
                g.fillRoundedRectangle (a, b.second == 1 ? 14.0f : 10.0f);
                g.setColour (b.second == 2 ? tokens::indigo.withAlpha (0.5f) : tokens::border);
                g.drawRoundedRectangle (a.reduced (0.5f), b.second == 1 ? 14.0f : 10.0f, 1.0f);
            }
            if (place.view == View::song) paintSongCover (g);
            if (place.view == View::artist) paintProfile (g);
            for (const auto& t : texts)
            {
                if (! t.area.intersects (clip)) continue;
                g.setColour (t.colour);
                g.setFont (juce::Font (juce::FontOptions (t.size, t.bold ? juce::Font::bold : juce::Font::plain)));
                g.drawFittedText (t.text, t.area, t.just, t.lines, 0.9f);
            }
            for (size_t h = 0; h < hots.size(); ++h)
                if (hots[h].area.intersects (clip)) paintHot (g, hots[h], (int) h == hovered);   // only what's on screen: the shelf is long
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = hotAt (e.getPosition());
            if (h != hovered)
            {
                const int was = hovered;
                hovered = h;
                setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
                if (was >= 0 && was < (int) hots.size()) repaint (hots[(size_t) was].area.expanded (4));
                if (h >= 0) repaint (hots[(size_t) h].area.expanded (4));
            }
        }
        void mouseExit (const juce::MouseEvent&) override
        {
            if (hovered >= 0 && hovered < (int) hots.size()) repaint (hots[(size_t) hovered].area.expanded (4));
            hovered = -1;
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown() || owner == nullptr) return;
            const int h = hotAt (e.getPosition());
            if (h < 0) return;
            const auto hot = hots[(size_t) h];   // a copy: the handlers re-layout
            auto* o = owner;
            const auto& items = o->catalogue.items;
            switch (hot.kind)
            {
                case Kind::signUp:    juce::URL (juce::String (ezamano::kSiteUrl) + "/store/creators").launchInDefaultBrowser(); return;
                case Kind::email:     juce::URL (juce::String ("mailto:") + creators::kEmail).launchInDefaultBrowser(); return;
                case Kind::instagram: juce::URL (creators::kInstagramUrl).launchInDefaultBrowser(); return;
                case Kind::details:   if (o->onOpenCreators) o->onOpenCreators(); return;
                case Kind::credits:   juce::URL (juce::String (ezamano::kSiteUrl) + "/store").launchInDefaultBrowser(); return;   // "Browse the store"
                case Kind::back:      back(); return;
                case Kind::retry:
                case Kind::refresh:   if (o->onRefresh) o->onRefresh(); return;
                case Kind::chip:      chipClicked (hot.key); return;
                case Kind::viewAll:   if (hot.key.startsWith ("#")) jumpTo (hot.key.substring (1)); else go (placeFromKey (hot.key)); return;
                case Kind::songRow:
                case Kind::card:
                case Kind::versionRow: go ({ View::song, {}, items[(size_t) hot.index].songSlug, items[(size_t) hot.index].versionId }); return;
                case Kind::circle:
                case Kind::maker:
                case Kind::person:
                case Kind::artistLink: go ({ View::artist, {}, hot.key, {} }); return;
                case Kind::apply:     juce::URL (juce::String (ezamano::kSiteUrl) + "/store/creators#apply").launchInDefaultBrowser(); return;
                case Kind::tile:      go ({ View::list, "theme", hot.key, {} }); return;
                case Kind::country:   countryFilter = hot.key; layoutFor (getWidth()); return;
                case Kind::syncMail:  juce::URL ("mailto:hello@amanorsac.studio?subject=Sync%20licence").launchInDefaultBrowser(); return;
                case Kind::youtube:
                case Kind::channel:
                case Kind::apple:     juce::URL (hot.key).launchInDefaultBrowser(); return;
                case Kind::prodRent:  o->chooseRent = true;  layoutFor (getWidth()); return;
                case Kind::prodBuy:   o->chooseRent = false; layoutFor (getWidth()); return;
                case Kind::next:
                    if (! o->signedIn) { if (o->onSignIn) o->onSignIn(); return; }
                    o->confirming = true; o->notice = {}; layoutFor (getWidth()); return;
                case Kind::upgrade:   o->chooseRent = false; o->confirming = true; o->notice = {}; layoutFor (getWidth()); return;
                case Kind::cancel:    o->confirming = false; layoutFor (getWidth()); return;
                case Kind::confirm:   o->confirming = false; if (o->onSpend) o->onSpend (hot.key, o->chooseRent); layoutFor (getWidth()); return;
                case Kind::buyCredits:   // "Buy on amanorsac.studio": the item's page on the website
                    for (const auto& it : o->catalogue.items)
                        if (it.versionId == hot.key) { juce::URL (ezamano::itemPageUrl (it.songSlug)).launchInDefaultBrowser(); break; }
                    if (o->onBuyCredits) o->onBuyCredits();
                    return;
                case Kind::signIn:    if (o->onSignIn) o->onSignIn(); return;
                case Kind::open:      if (o->onOpenSong) o->onOpenSong (hot.key); return;
                case Kind::install:   if (o->onInstall) o->onInstall (hot.key); return;
            }
        }

    private:
        struct Text { juce::Rectangle<int> area; juce::String text; float size; bool bold; juce::Colour colour; juce::Justification just; int lines; };

        void text (juce::Rectangle<int> a, const juce::String& s, float size, bool bold, juce::Colour c,
                   juce::Justification j = juce::Justification::topLeft, int lines = 1)
        { texts.push_back ({ a, s, size, bold, c, j, lines }); }

        //-- chips and filters, as the website's /store/?type=&lane=&theme=&q= --
        Place placeFromKey (const juce::String& k) const
        {
            if (k == "songs" || k == "albums") return { View::list, "type", k, {} };
            if (k == "creators") return { View::creators, {}, {}, {} };
            if (k.startsWith ("lane:")) return { View::list, "lane", k.fromFirstOccurrenceOf (":", false, false), {} };
            if (k.startsWith ("artist:")) return { View::artist, {}, k.fromFirstOccurrenceOf (":", false, false), {} };
            return {};
        }

        void chipClicked (const juce::String& k)
        {
            if (k == "all") { goHome(); return; }
            if (k == "#artists" || k == "#themes" || k == "#sync")
            {
                if (place.view != View::home) goHome();
                jumpTo (k.substring (1));
                return;
            }
            go (placeFromKey (k));
        }

        void jumpTo (const juce::String& anchor)
        {
            auto f = anchors.find (anchor);
            if (f != anchors.end()) scrollTo (f->second - 16);
        }

        bool chipOn (const juce::String& k) const
        {
            if (k == "all") return place.view == View::home;
            if (k == "creators") return place.view == View::creators;
            if (place.view != View::list) return false;
            if (place.what == "type") return k == place.key;
            if (place.what == "lane") return k == "lane:" + place.key;
            if (place.what == "theme") return k == "#themes";
            return false;
        }

        //== the hero (the app's), header and chips (the website's) ===========
        int layoutHero (int y)
        {
            const bool wide = w >= 900;
            heroCard = { margin, y, w, wide ? 320 : 400 };
            auto inner = heroCard.reduced (32, 26);
            auto qrColumn = inner.removeFromRight (wide ? 236 : 190);
            heroQr = qrColumn.withHeight (qrColumn.getWidth()).withY (inner.getY());
            heroQrCaption = qrColumn.withTrimmedTop (qrColumn.getWidth() + 8);
            inner.removeFromRight (28);
            heroLogo = w >= 1100 ? inner.removeFromLeft (230) : juce::Rectangle<int>();
            if (! heroLogo.isEmpty()) { heroLogo = heroLogo.withSizeKeepingCentre (230, juce::jmin (150, inner.getHeight())); inner.removeFromLeft (28); }
            heroText = inner;

            juce::Font bf (juce::FontOptions (13.5f, juce::Font::bold));
            const juce::String emailText = u8 ("Email  \xc2\xb7  ") + creators::kEmail;
            const juce::String instaText = u8 ("Instagram  \xc2\xb7  ") + creators::kInstagram;
            struct B { Kind kind; juce::String text; int width; };
            const B buttons[] = {
                { Kind::signUp,    "Sign up as a creator", juce::GlyphArrangement::getStringWidthInt (bf, "Sign up as a creator") + 44 },
                { Kind::email,     emailText,              juce::GlyphArrangement::getStringWidthInt (bf, emailText) + 36 },
                { Kind::instagram, instaText,              juce::GlyphArrangement::getStringWidthInt (bf, instaText) + 36 },
                { Kind::details,   u8 ("Creator details \xe2\x80\xba"), juce::GlyphArrangement::getStringWidthInt (bf, u8 ("Creator details \xe2\x80\xba")) + 16 },
            };
            int bx = heroText.getX(), by = heroText.getBottom() - 40, total = 0;
            for (const auto& b : buttons) total += b.width + 10;
            if (total > heroText.getWidth()) by -= 50;
            for (const auto& b : buttons)
            {
                if (bx + b.width > heroText.getRight()) { bx = heroText.getX(); by += 50; }
                hots.push_back ({ { bx, by, b.width, 40 }, b.kind, b.text });
                bx += b.width + 10;
            }
            return y + heroCard.getHeight() + 28;
        }

        int layoutHeader (int y)
        {
            header = { margin, y, w, 64 };
            const int chipW = 170, refreshW = 96;
            const int sw = juce::jmin (360, juce::jmax (160, w / 3 - 60));
            auto right = header.withTrimmedLeft (header.getWidth() - (sw + 12 + refreshW + 12 + chipW));
            searchArea = right.removeFromLeft (sw).withSizeKeepingCentre (sw, 38);
            right.removeFromLeft (12);
            hots.push_back ({ right.removeFromLeft (refreshW).withSizeKeepingCentre (refreshW, 38), Kind::refresh, {} });   // re-reads the shelf and the account's library, now
            right.removeFromLeft (12);
            hots.push_back ({ right.withSizeKeepingCentre (chipW, 38), Kind::credits, {} });
            search.setBounds (searchArea);
            y += 80;

            if (place.view != View::home) { hots.push_back ({ { margin, y, 90, 30 }, Kind::back, u8 ("\xe2\x80\xb9 Back") }); y += 42; }

            if (place.view == View::home || place.view == View::list || place.view == View::creators)
            {
                struct C { juce::String key, name; int lane; };   // lane: 1-based index into lanes(), 0 = no dot
                std::vector<C> chips = { { "all", "All", 0 }, { "songs", "Songs", 0 }, { "albums", "Albums", 0 }, { "#artists", "Artists", 0 },
                                         { "creators", "Creators", 0 }, { "#themes", "Themes", 0 }, { "#themes", "Genres", 0 }, { "#sync", "Sync licence", 0 } };
                for (int li = 0; li < (int) lanes().size(); ++li) if (juce::String (lanes()[(size_t) li].id) != "songs") chips.push_back ({ "lane:" + juce::String (lanes()[(size_t) li].id), lanes()[(size_t) li].name, li + 1 });
                if (kSoundsOnly)   // the website's chips while it shows sounds only: All, Pads, FX
                {
                    chips = { { "all", "All", 0 } };
                    for (int li = 0; li < (int) lanes().size(); ++li)
                        if (isSoundLane (lanes()[(size_t) li].id)) chips.push_back ({ "lane:" + juce::String (lanes()[(size_t) li].id), lanes()[(size_t) li].name, li + 1 });
                }
                juce::Font f (juce::FontOptions (13.0f));
                int x = margin;
                for (int i = 0; i < (int) chips.size(); ++i)
                {
                    const auto& c = chips[(size_t) i];
                    const int cw = juce::GlyphArrangement::getStringWidthInt (f, c.name) + (c.lane != 0 ? 40 : 26);
                    if (x + cw > margin + w) { x = margin; y += 40; }
                    hots.push_back ({ { x, y, cw, 32 }, Kind::chip, c.name, c.lane, c.key });
                    x += cw + 8;
                }
                y += 32 + 28;
            }
            return y;
        }

        int sectionHead (int y, const juce::String& title, const juce::String& blurb, const juce::String& moreKey = {},
                         const juce::String& moreText = "View all", const juce::String& pill = {})
        {
            text ({ margin, y, w, 28 }, title, 20.0f, true, tokens::bright, juce::Justification::centredLeft);
            if (pill.isNotEmpty())
            {
                const int tw = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)), title);
                text ({ margin + tw + 14, y, 240, 28 }, u8 ("\xe2\x97\x8f ") + pill, 12.0f, false, tokens::dim, juce::Justification::centredLeft);
            }
            if (moreKey.isNotEmpty())
            {
                juce::Font f (juce::FontOptions (13.5f, juce::Font::bold));
                const auto label = moreText + u8 (" \xe2\x86\x92");
                const int mw = juce::GlyphArrangement::getStringWidthInt (f, label) + 6;
                hots.push_back ({ { margin + w - mw, y, mw, 28 }, Kind::viewAll, label, -1, moreKey });
            }
            y += 30;
            if (blurb.isNotEmpty()) { text ({ margin, y, w, 20 }, blurb, 13.5f, false, tokens::dim); y += 24; }
            return y + 12;
        }

        //== the home page, as the website's index ============================
        int layoutHome (int y)
        {
            const auto& cat = owner->catalogue;
            text ({ margin, y, w, 40 }, "Store", 30.0f, true, tokens::bright);
            y += 50;
            if (cat.items.empty())
            {
                boxes.push_back ({ { margin, y, w, 60 }, 0 });
                text ({ margin + 18, y + 20, w - 36, 24 }, "Nothing on the shelf yet.", 14.5f, false, tokens::dim);
                return y + 90;
            }
            if (kSoundsOnly)   // the website's home while it shows sounds only
            {
                auto pads = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.lane == "pads"; });
                auto loops = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.lane == "loops"; });
                auto fx   = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.lane == "fx" || it.lane == "textures"; });
                byNewest (pads); byNewest (loops); byNewest (fx);
                if (! pads.empty())  { y = sectionHead (y, "Pads", "Each pad is recorded in all twelve keys."); y = cardGrid (pads, y); }
                if (! loops.empty()) { y = sectionHead (y, "Loops", "Loop packs. Each loop goes on its own row and follows your tempo."); y = cardGrid (loops, y); }
                if (! fx.empty())    { y = sectionHead (y, "FX & textures", "Sound effects and long textures. They land in FX."); y = cardGrid (fx, y); }
                bool anyForSale = false;
                for (const auto& it : cat.items) anyForSale = anyForSale || ! it.comingSoon();
                if (! anyForSale) { text ({ margin, y, w, 22 }, "Everything here is coming soon. Nothing is for sale yet.", 13.5f, false, tokens::faint); y += 40; }
                return y;
            }

            auto songs  = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.kind == "song" && ! it.isAlbum(); });
            auto albums = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.kind == "song" && it.isAlbum(); });

            // top songs: what sells first, then the newest
            y = sectionHead (y, "Top songs", {}, "songs");
            bySales (songs);
            y = songList (std::vector<int> (songs.begin(), songs.begin() + juce::jmin ((int) songs.size(), 15)), y);

            // pads, FX and loops: what the PADS and FX sections and the rows play
            {
                struct L { const char* lane; const char* title; };
                for (const L l : { L { "pads", "Pad sounds" }, L { "fx", "FX & textures" }, L { "loops", "Loop packs" } })
                {
                    const juce::String lane (l.lane);
                    auto these = itemsWhere ([lane] (const ezamano::ShelfItem& it) { return it.kind == "pack" && it.lane == lane; });
                    byNewest (these);
                    if (! these.empty()) { y = sectionHead (y, l.title, {}, "lane:" + lane, "See all"); y = cardRow (these, y); }
                }
            }

            // albums from home
            auto afAlbums = albums;
            afAlbums.erase (std::remove_if (afAlbums.begin(), afAlbums.end(), [this] (int i) { return ! isAfrican (countryOf (owner->catalogue.items[(size_t) i])); }), afAlbums.end());
            byNewest (afAlbums);
            if (! afAlbums.empty()) { y = sectionHead (y, "Top African gospel albums", {}, "albums"); y = cardRow (afAlbums, y); }

            // the artists with the most on the shelf
            std::vector<int> artists;
            for (int i = 0; i < (int) cat.creators.size(); ++i) if (cat.creators[(size_t) i].kind != "creator") artists.push_back (i);
            std::stable_sort (artists.begin(), artists.end(), [this, &cat] (int a, int b) { return count (cat.creators[(size_t) a].slug) > count (cat.creators[(size_t) b].slug); });
            if (! artists.empty()) { y = sectionHead (y, "Top artists", {}, "#artists"); y = circles (std::vector<int> (artists.begin(), artists.begin() + juce::jmin ((int) artists.size(), 10)), y); }

            // creators who sell here
            std::vector<int> makers;
            for (int i = 0; i < (int) cat.creators.size(); ++i) if (cat.creators[(size_t) i].kind == "creator") makers.push_back (i);
            y = sectionHead (y, "Featured creators", {}, "creators", makers.empty() ? "Apply" : "View all", "Sell on PerformLive");
            y = makerCards (std::vector<int> (makers.begin(), makers.begin() + juce::jmin ((int) makers.size(), 6)), y);

            // on sale now
            auto onSale = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.status == "approved"; });
            bySales (onSale);
            if (! onSale.empty()) { y = sectionHead (y, "On sale now", {}); y = cardRow (onSale, y); }

            // from around the world
            auto world = itemsWhere ([this] (const ezamano::ShelfItem& it) { return it.kind == "song" && ! isAfrican (countryOf (it)); });
            byNewest (world);
            if (! world.empty()) { y = sectionHead (y, "From around the world", {}, "#themes"); y = cardRow (world, y); }

            // themes and genres
            anchors["themes"] = y;
            y = sectionHead (y, "Browse by theme", "Themes come from the titles; the genres from where the artist is from.");
            y = themeTiles (y);

            // every artist, by country
            anchors["artists"] = y;
            juce::StringArray countries;
            for (const auto& c : cat.creators) if (c.country.isNotEmpty()) countries.addIfNotAlreadyThere (c.country);
            std::vector<int> people;
            for (int i = 0; i < (int) cat.creators.size(); ++i)
                if (countryFilter.isEmpty() || cat.creators[(size_t) i].country == countryFilter) people.push_back (i);
            y = sectionHead (y, "Artists", juce::String ((int) people.size()) + ((int) people.size() == 1 ? " artist" : " artists")
                                           + (countryFilter.isNotEmpty() ? " from " + countryFilter : ", " + juce::String (countries.size()) + " countries"));
            y = countryChips (countries, y);
            y = personGrid (people, y);

            // pads, loops and templates
            auto packs = itemsWhere ([] (const ezamano::ShelfItem& it) { return it.kind == "pack" && it.lane != "pads" && it.lane != "fx" && it.lane != "loops"; });
            if (! packs.empty()) { y = sectionHead (y, "Templates & more", {}, "lane:templates", "See all"); y = cardRow (packs, y); }

            // sync licence
            anchors["sync"] = y;
            y = sectionHead (y, "Sync licence", "A recording in a video, a broadcast or a stream.");
            boxes.push_back ({ { margin, y, w, 76 }, 0 });
            text ({ margin + 18, y + 14, w - 236, 48 }, "Not on the shelf yet. Write to hello@amanorsac.studio with the song and where it will play, "
                                                        "and the studio will clear it with the artist.", 14.0f, false, tokens::dim, juce::Justification::topLeft, 2);
            hots.push_back ({ { margin + w - 190, y + 20, 170, 36 }, Kind::syncMail, "Email the studio" });
            y += 76 + 30;

            text ({ margin, y, w, 40 }, "Every title marked coming soon is on the shelf as a preview. Nothing is for sale or licensed until the artist is in and the stems are up.",
                  12.5f, false, tokens::faint, juce::Justification::centred, 2);
            return y + 50;
        }

        int count (const juce::String& slug) const { auto f = byCreator.find (slug); return f != byCreator.end() ? (int) f->second.size() : 0; }

        //== pieces ============================================================
        int songList (const std::vector<int>& list, int y)
        {
            if (list.empty()) return y;
            const int cols = w >= 900 ? 3 : (w >= 600 ? 2 : 1);
            const int gap = 24, rowH = 64;
            const int colW = (w - gap * (cols - 1)) / cols;
            const int rows = ((int) list.size() + cols - 1) / cols;
            for (int i = 0; i < (int) list.size(); ++i)
                hots.push_back ({ { margin + (i / rows) * (colW + gap), y + (i % rows) * rowH, colW, rowH }, Kind::songRow, {}, list[(size_t) i] });
            return y + rows * rowH + 36;
        }

        int cardWidth (int minW, int& slots) const
        {
            const int gap = 18;
            slots = juce::jmax (2, (w + gap) / (minW + gap));
            return (w - gap * (slots - 1)) / slots;
        }

        /** One row of cards: as many as fit (the website scrolls the row sideways). */
        int cardRow (const std::vector<int>& list, int y)
        {
            int slots = 0; const int cw = cardWidth (170, slots);
            const int n = juce::jmin ((int) list.size(), slots, 12);
            for (int i = 0; i < n; ++i) hots.push_back ({ { margin + i * (cw + 18), y, cw, cw + 96 }, Kind::card, {}, list[(size_t) i] });
            return y + cw + 96 + 34;
        }

        int cardGrid (const std::vector<int>& list, int y)
        {
            int slots = 0; const int cw = cardWidth (170, slots);
            for (int i = 0; i < (int) list.size(); ++i)
                hots.push_back ({ { margin + (i % slots) * (cw + 18), y + (i / slots) * (cw + 96 + 18), cw, cw + 96 }, Kind::card, {}, list[(size_t) i] });
            const int rows = ((int) list.size() + slots - 1) / slots;
            return y + rows * (cw + 96 + 18) + 20;
        }

        int circles (const std::vector<int>& list, int y)
        {
            int slots = 0; const int cw = cardWidth (120, slots);
            const int n = juce::jmin ((int) list.size(), slots);
            for (int i = 0; i < n; ++i)
            {
                const auto& c = owner->catalogue.creators[(size_t) list[(size_t) i]];
                hots.push_back ({ { margin + i * (cw + 18), y, cw, cw + 48 }, Kind::circle, c.name, list[(size_t) i], c.slug });
            }
            return y + cw + 48 + 34;
        }

        int makerCards (const std::vector<int>& list, int y)
        {
            int slots = 0; const int cw = cardWidth (190, slots);
            const int ch = 250;
            if (list.empty())
            {
                hots.push_back ({ { margin, y, cw, ch }, Kind::apply, "Apply to sell" });
                return y + ch + 34;
            }
            const int n = juce::jmin ((int) list.size(), slots);
            for (int i = 0; i < n; ++i)
            {
                const auto& c = owner->catalogue.creators[(size_t) list[(size_t) i]];
                hots.push_back ({ { margin + i * (cw + 18), y, cw, ch }, Kind::maker, c.name, list[(size_t) i], c.slug });
            }
            return y + ch + 34;
        }

        int themeTiles (int y)
        {
            const int gap = 14;
            const int n = juce::jlimit (2, 4, (w + gap) / (200 + gap));
            const int tw = (w - gap * (n - 1)) / n, th = 84;
            for (int i = 0; i < (int) themes().size(); ++i)
                hots.push_back ({ { margin + (i % n) * (tw + gap), y + (i / n) * (th + gap), tw, th }, Kind::tile, themes()[(size_t) i].name, i, themes()[(size_t) i].id });
            return y + (((int) themes().size() + n - 1) / n) * (th + gap) + 24;
        }

        int countryChips (const juce::StringArray& countries, int y)
        {
            juce::Font f (juce::FontOptions (13.0f));
            int x = margin;
            auto chip = [&] (const juce::String& label, const juce::String& key)
            {
                const int cw = juce::GlyphArrangement::getStringWidthInt (f, label) + 28;
                if (x + cw > margin + w) { x = margin; y += 40; }
                hots.push_back ({ { x, y, cw, 32 }, Kind::country, label, -1, key });
                x += cw + 8;
            };
            chip ("Everywhere", {});
            for (const auto& k : countries)
            {
                juce::String flag;
                for (const auto& c : owner->catalogue.creators) if (c.country == k && c.flag.isNotEmpty()) { flag = c.flag; break; }
                chip ((flag + " " + k).trim(), k);
            }
            return y + 32 + 20;
        }

        int personGrid (const std::vector<int>& list, int y)
        {
            int slots = 0; const int cw = cardWidth (260, slots);
            const int ch = 76;
            for (int i = 0; i < (int) list.size(); ++i)
            {
                const auto& c = owner->catalogue.creators[(size_t) list[(size_t) i]];
                hots.push_back ({ { margin + (i % slots) * (cw + 18), y + (i / slots) * (ch + 14), cw, ch }, Kind::person, c.name, list[(size_t) i], c.slug });
            }
            const int rows = ((int) list.size() + slots - 1) / slots;
            return y + rows * (ch + 14) + 30;
        }

        //== list pages: /store/?type= &lane= &theme= &q= =====================
        int layoutList (int y)
        {
            const Theme* theme = nullptr;
            if (place.what == "theme") for (const auto& t : themes()) if (juce::String (t.id) == place.key) theme = &t;
            const auto q = place.what == "q" ? place.key : juce::String();
            auto list = itemsWhere ([this, theme, q] (const ezamano::ShelfItem& it)
            {
                if (place.what == "lane" && it.lane != place.key) return false;
                if (place.what == "type" && place.key == "songs" && (it.kind != "song" || it.isAlbum())) return false;
                if (place.what == "type" && place.key == "albums" && ! it.isAlbum()) return false;
                if (theme != nullptr && ! themeMatch (*theme, it)) return false;
                if (q.isEmpty()) return true;
                return (it.title + " " + it.album + " " + it.feat + " " + it.creatorName + " " + it.label + " " + it.writers).containsIgnoreCase (q);
            });
            bySales (list);
            juce::String title = "Everything";
            if (q.isNotEmpty()) title = u8 ("\xe2\x80\x9c") + q + u8 ("\xe2\x80\x9d");
            else if (theme != nullptr) title = theme->name;
            else if (place.what == "type") title = place.key == "songs" ? "Songs" : "Albums";
            else if (place.what == "lane") for (const auto& l : lanes()) if (juce::String (l.id) == place.key) title = l.name;
            const int n = (int) list.size();
            y = sectionHead (y, title, juce::String (n) + (n == 1 ? " result" : " results")
                                         + (theme != nullptr ? (juce::String (theme->countries).isNotEmpty() ? dot() + "by where the artist is from" : dot() + "by what the title says") : juce::String()));
            if (list.empty())
            {
                boxes.push_back ({ { margin, y, w, 60 }, 0 });
                text ({ margin + 18, y + 20, w - 36, 22 }, "Nothing matched.", 14.5f, false, tokens::dim);
                return y + 90;
            }
            return cardGrid (list, y);
        }

        int layoutCreators (int y)
        {
            const auto& cat = owner->catalogue;
            std::vector<int> all;
            for (int i = 0; i < (int) cat.creators.size(); ++i) all.push_back (i);
            y = sectionHead (y, "Creators", "Everyone on the Amanorsac Store. Make pads, loops, click packs or templates? Apply to sell.");
            hots.push_back ({ { margin, y, 170, 40 }, Kind::apply, "Apply to sell" });
            y += 60;
            return personGrid (all, y);
        }

        //== a song's own page (the website's /store/item) =====================
        const ezamano::ShelfItem* currentItem() const
        {
            const ezamano::ShelfItem* first = nullptr;
            for (const auto& it : owner->catalogue.items)
                if (it.songSlug == place.key)
                {
                    if (it.versionId == place.extra) return &it;
                    if (first == nullptr || (it.isOriginal && ! first->isOriginal) || (it.isOriginal == first->isOriginal && it.sales > first->sales)) first = &it;
                }
            return first;
        }

        int layoutSong (int y)
        {
            const auto* it = currentItem();
            if (it == nullptr)
            {
                boxes.push_back ({ { margin, y, w, 60 }, 0 });
                text ({ margin + 18, y + 20, w - 36, 22 }, "Not here.", 14.5f, false, tokens::dim);
                return y + 90;
            }
            const auto* c = owner->catalogue.creator (it->creatorSlug);
            const juce::String makerName = c != nullptr ? c->name : it->creatorName;
            const bool stacked = w < 700;
            const int coverSize = stacked ? juce::jmin (w, 360) : juce::jlimit (240, 380, w * 2 / 5);
            songCover = { margin, y, coverSize, coverSize };
            int left = y + coverSize + 16;

            // links under the cover
            if (it->kind == "song")
            {
                int x = margin;
                auto linkButton = [&] (Kind k, const juce::String& label, const juce::String& url)
                {
                    juce::Font f (juce::FontOptions (13.0f, juce::Font::bold));
                    const int bw = juce::GlyphArrangement::getStringWidthInt (f, label) + 28;
                    if (x + bw > margin + coverSize && x > margin) { x = margin; left += 42; }
                    hots.push_back ({ { x, left, bw, 34 }, k, label, -1, url });
                    x += bw + 8;
                };
                linkButton (Kind::youtube, u8 ("\xe2\x96\xb6 Watch on YouTube"),
                            it->youtube.isNotEmpty() ? "https://www.youtube.com/watch?v=" + it->youtube
                                                     : "https://www.youtube.com/results?search_query=" + juce::URL::addEscapeChars (makerName + " " + it->title, true));
                const auto channel = c != nullptr && c->youtube.isNotEmpty() ? c->youtube : it->creatorYoutube;
                if (channel.startsWith ("https://")) linkButton (Kind::channel, makerName.upToFirstOccurrenceOf (" ", false, false) + u8 ("\xe2\x80\x99s channel"), channel);
                if (it->link.startsWith ("https://")) linkButton (Kind::apple, "Apple Music", it->link);
                left += 50;
                text ({ margin, left, coverSize, 60 }, "Tracks   " + slotLabels().joinIntoString (dot()), 13.0f, false, tokens::dim, juce::Justification::topLeft, 3);
                left += 64;
            }

            // the right-hand column
            const auto col = stacked ? juce::Rectangle<int> (margin, left + 10, w, 2000) : juce::Rectangle<int> (margin + coverSize + 36, y, w - coverSize - 36, 2000);
            int cy = col.getY();
            text ({ col.getX(), cy, col.getWidth(), 84 }, it->title, 34.0f, true, tokens::bright, juce::Justification::topLeft, 2);
            cy += juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (34.0f, juce::Font::bold)), it->title) > col.getWidth() ? 88 : 48;
            {
                juce::Font f (juce::FontOptions (16.0f, juce::Font::bold));
                const int aw = juce::GlyphArrangement::getStringWidthInt (f, makerName) + 4;
                hots.push_back ({ { col.getX(), cy, aw, 24 }, Kind::artistLink, makerName, -1, it->creatorSlug });
                if (it->feat.isNotEmpty()) text ({ col.getX() + aw + 8, cy, col.getWidth() - aw - 8, 24 }, "feat. " + it->feat, 15.0f, false, tokens::dim, juce::Justification::centredLeft);
                cy += 32;
            }
            juce::StringArray facts;
            if (it->album.isNotEmpty()) facts.add (it->album);
            if (it->year > 0) facts.add (juce::String (it->year));
            if (it->key.isNotEmpty()) facts.add ("Key " + it->key);
            if (it->bpm > 0.0) facts.add (juce::String (it->bpm, it->bpm == std::floor (it->bpm) ? 0 : 1) + " BPM");
            if (it->lengthSeconds > 0) facts.add (juce::String (it->lengthSeconds / 60) + ":" + juce::String (it->lengthSeconds % 60).paddedLeft ('0', 2));
            if (it->label.isNotEmpty() && it->label != "Original") facts.add (it->label);
            if (! facts.isEmpty()) { text ({ col.getX(), cy, col.getWidth(), 22 }, facts.joinIntoString (dot()), 14.0f, false, tokens::dim); cy += 30; }
            cy += 14;

            cy = layoutBuyBox (*it, col.getX(), col.getWidth(), cy);

            // other versions of the same song
            std::vector<int> others;
            const auto& items = owner->catalogue.items;
            for (int i = 0; i < (int) items.size(); ++i) if (items[(size_t) i].songSlug == it->songSlug && items[(size_t) i].versionId != it->versionId) others.push_back (i);
            if (! others.empty())
            {
                cy += 24;
                text ({ col.getX(), cy, col.getWidth(), 22 }, "Other versions", 16.0f, true, tokens::bright);
                cy += 32;
                for (int i : others) { hots.push_back ({ { col.getX(), cy, col.getWidth(), 58 }, Kind::versionRow, {}, i }); cy += 64; }
            }

            y = juce::jmax (left, cy) + 30;

            // more from the same maker, other songs
            std::vector<int> more;
            for (int i = 0; i < (int) items.size() && (int) more.size() < 6; ++i)
                if (items[(size_t) i].creatorSlug == it->creatorSlug && items[(size_t) i].songSlug != it->songSlug) more.push_back (i);
            if (! more.empty())
            {
                y = sectionHead (y, "More from " + makerName, {}, "artist:" + it->creatorSlug, "See all");
                y = cardRow (more, y);
            }
            return y;
        }

        /** The website's buy box: coming soon / in your library / rent or buy -- with credits and a confirm step. */
        int layoutBuyBox (const ezamano::ShelfItem& it, int x, int bw, int cy)
        {
            auto* o = owner;
            const auto* held = o->holdingOf (it.versionId);
            const bool busy = o->busyVersion == it.versionId;

            auto button = [&] (juce::Rectangle<int>& row, Kind k, const juce::String& label, int extra = 40)
            {
                juce::Font f (juce::FontOptions (14.0f, juce::Font::bold));
                const int wBtn = juce::GlyphArrangement::getStringWidthInt (f, label) + extra;
                hots.push_back ({ row.removeFromLeft (wBtn), k, label, -1, it.versionId });
                row.removeFromLeft (10);
            };

            if (it.comingSoon())
            {
                boxes.push_back ({ { x, cy, bw, 78 }, 0 });
                text ({ x + 18, cy + 14, bw - 36, 24 }, "Coming soon", 17.0f, true, tokens::gold);
                text ({ x + 18, cy + 42, bw - 36, 22 }, isSoundLane (it.lane) ? juce::String ("Yours to buy and keep, in PerformLive on every device you sign in on.")
                                                        : it.kind == "pack" ? juce::String ("Yours to buy and keep, once the loops are in.") : juce::String ("Rent for 14 days or buy, once the stems are in."), 13.5f, false, tokens::dim);
                return cy + 78;
            }

            if (held != nullptr)
            {
                const bool rented = held->kind == "rent";
                boxes.push_back ({ { x, cy, bw, 118 }, 0 });
                text ({ x + 18, cy + 16, bw - 36, 24 }, rented ? "Rented" + dot() + juce::String (daysLeft (held->expiresAt)) + " days left" : juce::String ("In your library"), 18.0f, true, tokens::green);
                juce::Rectangle<int> buttons (x + 18, cy + 56, bw - 36, 44);
                if (! busy) button (buttons, held->installed ? Kind::open : Kind::install, it.kind != "pack" ? "Open in PerformLive" : it.lane == "pads" ? "Open in PADS" : (it.lane == "fx" || it.lane == "textures") ? "Open in FX" : "Open in LOOPS");
                if (rented && ! busy && it.buyCents > 0) button (buttons, Kind::buyCredits, "Buy to keep on amanorsac.studio");
                cy += 118;
                return layoutNotice (it, x, bw, cy);
            }

            if (! it.onSale())
            {
                boxes.push_back ({ { x, cy, bw, 60 }, 0 });
                text ({ x + 18, cy + 20, bw - 36, 22 }, "Not on sale right now.", 14.5f, false, tokens::dim);
                return cy + 60;
            }

            // Bought on the website, per item; it shows up here for the same account on every device.
            boxes.push_back ({ { x, cy, bw, 150 }, 0 });
            if (it.rentCents > 0)
                text ({ x + 18, cy + 14, bw - 36, 24 }, "Rent for 14 days  " + money (it.rentCents) + (it.buyCents > 0 ? dot() + "Buy  " + money (it.buyCents) : juce::String()), 17.0f, true, tokens::bright);
            else
                text ({ x + 18, cy + 14, bw - 36, 24 }, priceLine (it), 18.0f, true, tokens::bright);
            text ({ x + 18, cy + 42, bw - 36, 20 }, it.kind == "pack" ? (it.lane == "pads" ? "A pad sound, in every key. It lands in PADS on every device you sign in on."
                                                               : (it.lane == "fx" || it.lane == "textures") ? "Textures and effects. They land in FX on every device you sign in on."
                                                               : "A loop pack. It lands in LOOPS on every device you sign in on.")
                                                                    : "Full multitracks, on every device you sign in on.", 13.5f, false, tokens::dim);
            juce::Rectangle<int> buttons (x + 18, cy + 82, bw - 36, 44);
            button (buttons, Kind::buyCredits, "Buy on amanorsac.studio", 60);
            cy += 150;
            text ({ x, cy + 8, bw, 20 }, o->signedIn ? "After buying, come back here: it's in your library."
                                                     : "Sign in here with the same account to get it after buying.", 13.0f, false, tokens::faint);
            cy += 36;
            return layoutNotice (it, x, bw, cy);
        }

        int layoutConfirm (const ezamano::ShelfItem& it, int x, int bw, int cy)
        {
            auto* o = owner;
            const int price = o->chooseRent ? it.rentCredits : it.buyCredits;
            const bool shortOf = o->credits >= 0 && o->credits < price;
            boxes.push_back ({ { x, cy, bw, 122 }, 2 });
            const juce::String what = o->chooseRent ? "Rent \"" + it.title + "\" for 14 days" : "Buy \"" + it.title + "\" to keep";
            text ({ x + 18, cy + 14, bw - 36, 22 }, what + " for " + creditsText (price) + ".", 15.0f, true, tokens::bright);
            text ({ x + 18, cy + 40, bw - 36, 20 }, shortOf ? "You have " + creditsText (o->credits) + ". Top up on amanorsac.studio, then come back."
                                                          : (o->credits >= 0 ? "You have " + creditsText (o->credits) + "." : juce::String ("Paid from your credits.")),
                  13.5f, false, shortOf ? tokens::gold : tokens::dim);
            juce::Rectangle<int> buttons (x + 18, cy + 68, bw - 36, 40);
            auto add = [&] (Kind k, const juce::String& label)
            {
                juce::Font f (juce::FontOptions (14.0f, juce::Font::bold));
                const int wBtn = juce::GlyphArrangement::getStringWidthInt (f, label) + 40;
                hots.push_back ({ buttons.removeFromLeft (wBtn), k, label, -1, it.versionId });
                buttons.removeFromLeft (10);
            };
            if (shortOf) add (Kind::buyCredits, "Buy credits"); else add (Kind::confirm, o->chooseRent ? "Rent for " + creditsText (price) : "Buy for " + creditsText (price));
            add (Kind::cancel, "Cancel");
            return cy + 122;
        }

        int layoutNotice (const ezamano::ShelfItem& it, int x, int bw, int cy)
        {
            const auto& n = owner->notice;
            if (owner->busyVersion == it.versionId) { text ({ x, cy + 12, bw, 22 }, "Working on it...", 14.0f, true, tokens::dim); return cy + 44; }
            if (n.versionId == it.versionId && n.text.isNotEmpty())
            {
                text ({ x, cy + 12, bw, 40 }, n.text, 14.0f, true, n.error ? tokens::danger.brighter (0.3f) : tokens::green, juce::Justification::topLeft, 2);
                return cy + 56;
            }
            return cy;
        }

        //== a maker's page (the website's /store/creator) =====================
        int layoutArtist (int y)
        {
            const auto* c = owner->catalogue.creator (place.key);
            auto list = itemsWhere ([this] (const ezamano::ShelfItem& it) { return it.creatorSlug == place.key; });
            byNewest (list);
            const bool hasBio = c != nullptr && c->bio.isNotEmpty();
            profileBox = { margin, y, w, hasBio ? 190 : 152 };
            boxes.push_back ({ profileBox, 1 });
            const int tx = margin + 24 + 104 + 24;
            const int tw = w - (tx - margin) - 24;
            const juce::String name = c != nullptr ? c->name : place.key;
            text ({ tx, y + 22, tw, 40 }, name, 30.0f, true, tokens::bright);
            const juce::String where = c != nullptr ? (c->flag + " " + c->country).trim() : juce::String();
            const int n = (int) list.size();
            text ({ tx, y + 64, tw, 22 }, (where.isNotEmpty() ? where + dot() : juce::String()) + juce::String (n) + (n == 1 ? " title" : " titles"), 14.0f, false, tokens::dim);
            int ly = y + 96;
            if (hasBio) { text ({ tx, ly, tw, 40 }, c->bio, 14.0f, false, tokens::dim, juce::Justification::topLeft, 2); ly += 40; }
            int lx = tx;
            if (c != nullptr && c->youtube.startsWith ("https://")) { hots.push_back ({ { lx, ly, 110, 34 }, Kind::channel, u8 ("\xe2\x96\xb6 YouTube"), -1, c->youtube }); lx += 118; }
            if (c != nullptr && c->apple.startsWith ("https://"))   hots.push_back ({ { lx, ly, 124, 34 }, Kind::apple, "Apple Music", -1, c->apple });
            y += profileBox.getHeight() + 32;
            if (list.empty())
            {
                boxes.push_back ({ { margin, y, w, 60 }, 0 });
                text ({ margin + 18, y + 20, w - 36, 22 }, "Nothing on the shelf yet.", 14.5f, false, tokens::dim);
                return y + 90;
            }
            return cardGrid (list, y);
        }

        //== painting ==========================================================
        juce::Image artFor (const ezamano::ShelfItem& it)
        {
            const auto url = it.artUrl();
            if (url.isEmpty()) return {};
            if (auto found = art.find (url); found != art.end()) return found->second;
            if (requested.insert (url).second && owner->onFetchImage)
            {
                juce::Component::SafePointer<Page> safe (this);
                owner->onFetchImage (url, [safe, url] (juce::Image img) { if (safe != nullptr) { safe->art[url] = img; safe->repaint(); } });
            }
            return {};
        }

        void paintCover (juce::Graphics& g, juce::Rectangle<float> r, const ezamano::ShelfItem& it, float radius = 6.0f)
        {
            if (auto img = artFor (it); img.isValid())
            {
                juce::Graphics::ScopedSaveState saved (g);
                juce::Path clip; clip.addRoundedRectangle (r, radius);
                g.reduceClipRegion (clip);
                g.drawImage (img, r, juce::RectanglePlacement::fillDestination);
                return;
            }
            drawStoreCover (g, r, it.versionId, it.title, it.creatorSlug, it.creatorName, radius);
        }

        void paintHero (juce::Graphics& g)
        {
            const auto card = heroCard.toFloat();
            g.setColour (tokens::card);
            g.fillRoundedRectangle (card, 14.0f);
            g.setGradientFill (juce::ColourGradient (tokens::indigo.withAlpha (0.26f), card.getX(), card.getY(),
                                                     tokens::indigo.withAlpha (0.0f), card.getX() + card.getWidth() * 0.7f, card.getBottom(), false));
            g.fillRoundedRectangle (card, 14.0f);
            g.setColour (tokens::indigo.withAlpha (0.55f));
            g.drawRoundedRectangle (card.reduced (0.5f), 14.0f, 1.2f);
            if (! heroLogo.isEmpty())
            {
                g.setColour (juce::Colours::black);   // the lockup only ever sits on black
                g.fillRoundedRectangle (heroLogo.toFloat(), 10.0f);
                if (const auto& logo = performart::amanorsacLogo(); logo.isValid())
                    g.drawImage (logo, heroLogo.reduced (10).toFloat(), juce::RectanglePlacement (juce::RectanglePlacement::centred));
            }
            auto t = heroText;
            g.setColour (tokens::gold);
            g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)).withExtraKerningFactor (0.14f));
            g.drawText ("BECOME A CREATOR", t.removeFromTop (18), juce::Justification::centredLeft, false);
            t.removeFromTop (6);
            g.setColour (tokens::bright);
            g.setFont (juce::Font (juce::FontOptions (34.0f, juce::Font::bold)));
            g.drawFittedText ("Sell your loops, stems and pads in PerformLive", t.removeFromTop (46), juce::Justification::centredLeft, 1, 0.75f);
            t.removeFromTop (8);
            g.setColour (tokens::dim);
            g.setFont (juce::Font (juce::FontOptions (14.5f)));
            g.drawFittedText ("Worship teams across Africa and the world use PerformLive on stage. If you make multitracks, loops, "
                              "pads or patches, sign up and sell them here. Scan the code to join the Perform Live Creators group on WhatsApp.",
                              t.removeFromTop (64), juce::Justification::topLeft, 3, 1.0f);
            if (! heroQr.isEmpty())
            {
                g.setColour (juce::Colours::white);
                g.fillRoundedRectangle (heroQr.toFloat(), 10.0f);
                if (const auto& qr = performart::creatorsQr(); qr.isValid())
                    g.drawImage (qr, heroQr.reduced (10).toFloat(), juce::RectanglePlacement (juce::RectanglePlacement::centred));
                g.setColour (tokens::dim);
                g.setFont (juce::Font (juce::FontOptions (12.5f)));
                g.drawFittedText ("Scan with WhatsApp to join Perform Live Creators", heroQrCaption, juce::Justification::centredTop, 2);
            }
        }

        void paintHeader (juce::Graphics& g)
        {
            // the store's name, as the website's top bar
            auto brand = header.withRight (searchArea.getX() - 16);
            g.setColour (tokens::bright);
            const juce::Font nameFont (juce::FontOptions (22.0f, juce::Font::bold));
            g.setFont (nameFont);
            g.drawText ("Amanorsac", brand.withHeight (34), juce::Justification::centredLeft, false);
            const int nw = juce::GlyphArrangement::getStringWidthInt (nameFont, "Amanorsac");
            g.setColour (tokens::link);
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)).withExtraKerningFactor (0.12f));
            g.drawText ("STORE", brand.withHeight (34).withTrimmedLeft (nw + 8), juce::Justification::centredLeft, false);
            g.setColour (tokens::dim);
            g.setFont (juce::Font (juce::FontOptions (13.5f)));
            g.drawText (kSoundsOnly ? juce::String ("Pads, loops, FX and textures for worship teams.")
                                    : u8 ("Multitracks, loops and sounds for worship teams \xe2\x80\x94 African gospel and the world\xe2\x80\x99s worship."),
                        brand.withTrimmedTop (38).withHeight (22), juce::Justification::centredLeft, true);

            const auto a = searchArea.toFloat();
            g.setColour (search.hasKeyboardFocus (false) ? tokens::cardHi : tokens::card);
            g.fillRoundedRectangle (a, a.getHeight() * 0.5f);
            g.setColour (search.hasKeyboardFocus (false) ? tokens::indigo : tokens::border);
            g.drawRoundedRectangle (a.reduced (0.5f), a.getHeight() * 0.5f, 1.0f);
            g.setColour (tokens::faint);
            const float cx = a.getX() + 22.0f, cy = a.getCentreY() - 1.5f;
            g.drawEllipse (cx - 5.0f, cy - 5.0f, 9.0f, 9.0f, 1.5f);
            g.drawLine (cx + 2.5f, cy + 2.5f, cx + 7.0f, cy + 7.0f, 1.6f);
        }

        void paintSongCover (juce::Graphics& g)
        {
            if (const auto* it = currentItem()) paintCover (g, songCover.toFloat(), *it, 12.0f);
        }

        void paintProfile (juce::Graphics& g)
        {
            const auto* c = owner->catalogue.creator (place.key);
            drawStoreAvatar (g, juce::Rectangle<float> ((float) profileBox.getX() + 24.0f, (float) profileBox.getY() + 24.0f, 104.0f, 104.0f),
                             place.key, c != nullptr ? c->name : place.key);
        }

        void paintButton (juce::Graphics& g, const Hot& hot, bool isHover, int style)   // 0 primary, 1 quiet, 2 ghost
        {
            const auto a = hot.area.toFloat();
            const float rad = 10.0f;
            if (style == 0) { g.setColour (isHover ? tokens::indigo.brighter (0.15f) : tokens::indigo); g.fillRoundedRectangle (a, rad); }
            else if (style == 1) { g.setColour (isHover ? tokens::cardHi : tokens::card); g.fillRoundedRectangle (a, rad); }
            else
            {
                g.setColour (isHover ? tokens::card : juce::Colours::transparentBlack); g.fillRoundedRectangle (a, rad);
                g.setColour (isHover ? tokens::link : tokens::border.brighter (0.3f)); g.drawRoundedRectangle (a.reduced (0.5f), rad, 1.0f);
            }
            g.setColour (style == 0 ? juce::Colours::white : tokens::bright);
            g.setFont (juce::Font (juce::FontOptions (hot.area.getHeight() < 38 ? 13.0f : 14.0f, juce::Font::bold)));
            g.drawText (hot.label, hot.area, juce::Justification::centred, false);
        }

        /** The price / owned / coming-soon line under a card or beside a row. */
        void paintStatus (juce::Graphics& g, juce::Rectangle<int> r, const ezamano::ShelfItem& it, juce::Justification j)
        {
            if (const auto* held = owner->holdingOf (it.versionId))
            {
                g.setColour (tokens::green);
                g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
                g.drawText (held->kind == "rent" ? juce::String (daysLeft (held->expiresAt)) + " days left" : juce::String ("In your library"), r, j, true);
            }
            else if (it.comingSoon())
            {
                g.setColour (tokens::gold);
                g.setFont (juce::Font (juce::FontOptions (13.5f)));
                g.drawText ("Coming soon", r, j, true);
            }
            else
            {
                g.setColour (tokens::bright);
                g.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
                g.drawText (priceLine (it), r, j, true);
            }
        }

        void paintHot (juce::Graphics& g, const Hot& hot, bool isHover)
        {
            const auto a = hot.area.toFloat();
            const auto& items = owner->catalogue.items;
            const auto& makers = owner->catalogue.creators;
            switch (hot.kind)
            {
                case Kind::signUp:
                    g.setColour (isHover ? tokens::indigo.brighter (0.15f) : tokens::indigo);
                    g.fillRoundedRectangle (a, a.getHeight() * 0.5f);
                    g.setColour (juce::Colours::white);
                    g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
                    g.drawText (hot.label, hot.area, juce::Justification::centred, false);
                    break;
                case Kind::email:
                case Kind::instagram:
                    g.setColour (isHover ? tokens::cardHi : tokens::ground.withAlpha (0.5f));
                    g.fillRoundedRectangle (a, a.getHeight() * 0.5f);
                    g.setColour (isHover ? tokens::bright : tokens::border.brighter (0.4f));
                    g.drawRoundedRectangle (a.reduced (0.5f), a.getHeight() * 0.5f, 1.0f);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
                    g.drawText (hot.label, hot.area, juce::Justification::centred, false);
                    break;
                case Kind::details:
                case Kind::back:
                case Kind::viewAll:
                    g.setColour (isHover ? tokens::bright : tokens::link);
                    g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
                    g.drawText (hot.label, hot.area, hot.kind == Kind::viewAll ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
                    break;
                case Kind::artistLink:
                    g.setColour (isHover ? tokens::bright : tokens::link);
                    g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
                    g.drawText (hot.label, hot.area, juce::Justification::centredLeft, false);
                    break;
                case Kind::refresh:
                case Kind::credits:   // "Browse the store": opens amanorsac.studio, where things are bought
                {
                    g.setColour (isHover ? tokens::cardHi : tokens::card);
                    g.fillRoundedRectangle (a, a.getHeight() * 0.5f);
                    if (hot.kind == Kind::refresh)
                    {
                        g.setColour (tokens::dim.withAlpha (0.6f));
                        g.drawRoundedRectangle (a.reduced (0.5f), a.getHeight() * 0.5f, 1.0f);
                        g.setColour (tokens::bright);
                        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
                        g.drawText ("Refresh", hot.area, juce::Justification::centred, false);
                        break;
                    }
                    g.setColour (tokens::indigo);
                    g.drawRoundedRectangle (a.reduced (0.5f), a.getHeight() * 0.5f, 1.2f);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
                    g.drawText (juce::String (juce::CharPointer_UTF8 ("Browse the store \xe2\x86\x97")), hot.area, juce::Justification::centred, false);
                    break;
                }
                case Kind::chip:
                case Kind::country:
                {
                    const bool on = hot.kind == Kind::chip ? chipOn (hot.key) : hot.key == countryFilter;
                    const juce::Colour c = hot.index > 0 ? juce::Colour (lanes()[(size_t) (hot.index - 1)].colour) : tokens::indigo;
                    g.setColour (on ? tokens::card.interpolatedWith (c, 0.12f) : tokens::card);
                    g.fillRoundedRectangle (a, a.getHeight() * 0.5f);
                    g.setColour (on ? c : (isHover ? tokens::border.interpolatedWith (c, 0.6f) : tokens::border));
                    g.drawRoundedRectangle (a.reduced (0.5f), a.getHeight() * 0.5f, 1.0f);
                    auto r = hot.area.reduced (12, 0);
                    if (hot.index > 0)
                    {
                        g.setColour (c);
                        g.fillEllipse (r.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
                        r.removeFromLeft (8);
                    }
                    g.setColour (on || isHover ? tokens::bright : tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (13.0f)));
                    g.drawText (hot.label, r, juce::Justification::centredLeft, false);
                    break;
                }
                case Kind::songRow:
                {
                    const auto& it = items[(size_t) hot.index];
                    if (isHover) { g.setColour (tokens::card); g.fillRoundedRectangle (a.reduced (0.0f, 3.0f).withTrimmedLeft (-8.0f), 8.0f); }
                    auto r = hot.area.reduced (0, 9);
                    paintCover (g, r.removeFromLeft (r.getHeight()).toFloat(), it, 5.0f);
                    r.removeFromLeft (14);
                    const auto* held = owner->holdingOf (it.versionId);
                    const juce::String mark = held != nullptr ? u8 ("\xe2\x9c\x93") : it.comingSoon() ? u8 ("\xc2\xb7") : juce::String ("+");
                    g.setColour (held != nullptr ? tokens::green : (isHover ? tokens::bright : tokens::faint));
                    g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
                    g.drawText (mark, r.removeFromRight (28), juce::Justification::centred, false);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
                    g.drawText (it.title, r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (it.creatorName + (it.feat.isNotEmpty() ? " ft. " + it.feat : juce::String()), r, juce::Justification::topLeft, true);
                    g.setColour (tokens::border.withAlpha (0.6f));
                    g.fillRect (hot.area.getX(), hot.area.getBottom() - 1, hot.area.getWidth(), 1);
                    break;
                }
                case Kind::card:
                {
                    const auto& it = items[(size_t) hot.index];
                    const auto box = isHover ? a.translated (0.0f, -2.0f) : a;
                    g.setColour (isHover ? tokens::cardHi : tokens::card);
                    g.fillRoundedRectangle (box, 10.0f);
                    {
                        juce::Graphics::ScopedSaveState saved (g);
                        juce::Path clip; clip.addRoundedRectangle (box.getX(), box.getY(), box.getWidth(), box.getWidth(), 10.0f, 10.0f, true, true, false, false);
                        g.reduceClipRegion (clip);
                        paintCover (g, box.withHeight (box.getWidth()), it, 0.0f);
                    }
                    g.setColour (isHover ? juce::Colour (0xff3a3a66) : tokens::border);
                    g.drawRoundedRectangle (box.reduced (0.5f), 10.0f, 1.0f);
                    auto body = box.withTrimmedTop (box.getWidth()).reduced (14.0f, 10.0f).toNearestInt();
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
                    g.drawFittedText (it.title, body.removeFromTop (38), juce::Justification::topLeft, 2, 0.9f);
                    const juce::String sub = it.kind == "song"
                        ? it.creatorName + (it.feat.isNotEmpty() ? " feat. " + it.feat : juce::String()) + (it.isOriginal || it.label == "Live" ? juce::String() : dot() + it.label)
                        : it.creatorName + dot() + it.label;
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (sub, body.removeFromTop (18), juce::Justification::centredLeft, true);
                    body.removeFromTop (4);
                    paintStatus (g, body.removeFromTop (20), it, juce::Justification::centredLeft);
                    break;
                }
                case Kind::circle:
                {
                    const auto& c = makers[(size_t) hot.index];
                    auto disc = a.withHeight (a.getWidth()).reduced (6.0f);
                    // the latest cover, when there is one; else the initials
                    const ezamano::ShelfItem* latest = nullptr;
                    if (auto f = byCreator.find (c.slug); f != byCreator.end())
                        for (int i : f->second) { const auto& it = items[(size_t) i]; if (it.artKey.isNotEmpty() && (latest == nullptr || it.released > latest->released)) latest = &it; }
                    juce::Image img = latest != nullptr ? artFor (*latest) : juce::Image();
                    if (img.isValid())
                    {
                        juce::Graphics::ScopedSaveState saved (g);
                        juce::Path clip; clip.addEllipse (disc); g.reduceClipRegion (clip);
                        g.drawImage (img, disc, juce::RectanglePlacement::fillDestination);
                    }
                    else drawStoreAvatar (g, disc, c.slug, c.name, isHover);
                    auto t = hot.area.withTrimmedTop (hot.area.getWidth() + 4);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
                    g.drawText (c.name, t.removeFromTop (20), juce::Justification::centred, true);
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (c.country, t.removeFromTop (18), juce::Justification::centred, true);
                    break;
                }
                case Kind::maker:
                case Kind::apply:
                {
                    g.setColour (isHover ? tokens::cardHi : tokens::card);
                    g.fillRoundedRectangle (a, 12.0f);
                    g.setColour (isHover ? tokens::indigo.withAlpha (0.7f) : tokens::border);
                    g.drawRoundedRectangle (a.reduced (0.5f), 12.0f, 1.0f);
                    if (hot.kind == Kind::apply && a.getHeight() < 100.0f)   // the small "Apply to sell" button on the creators page
                    {
                        g.setColour (isHover ? tokens::indigo.brighter (0.15f) : tokens::indigo);
                        g.fillRoundedRectangle (a, 10.0f);
                        g.setColour (juce::Colours::white);
                        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
                        g.drawText (hot.label, hot.area, juce::Justification::centred, false);
                        break;
                    }
                    const float av = 72.0f;
                    auto avArea = juce::Rectangle<float> (a.getCentreX() - av * 0.5f, a.getY() + 20.0f, av, av);
                    auto t = hot.area.withTrimmedTop (20 + (int) av + 10).reduced (12, 0);
                    auto line = [&] (const juce::String& s, float size, bool bold, juce::Colour col, int h)
                    { g.setColour (col); g.setFont (juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain))); g.drawText (s, t.removeFromTop (h), juce::Justification::centred, true); };
                    auto badge = [&]
                    {
                        auto b = t.removeFromTop (22).withSizeKeepingCentre (96, 20).toFloat();
                        g.setColour (tokens::green.withAlpha (0.14f)); g.fillRoundedRectangle (b, 6.0f);
                        g.setColour (tokens::green); g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
                        g.drawText (u8 ("\xe2\x9c\x93 CREATOR"), b.toNearestInt(), juce::Justification::centred, false);
                    };
                    if (hot.kind == Kind::apply)
                    {
                        g.setColour (tokens::indigo); g.fillEllipse (avArea);
                        g.setColour (juce::Colours::white); g.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
                        g.drawText ("+", avArea.toNearestInt(), juce::Justification::centred, false);
                        line ("Your name here", 15.0f, true, tokens::bright, 22); badge();
                        line ("Pads, loops, click packs, templates", 12.5f, false, tokens::dim, 18);
                        line ("Keep most of every sale", 12.5f, false, tokens::faint, 18);
                    }
                    else
                    {
                        const auto& c = makers[(size_t) hot.index];
                        drawStoreAvatar (g, avArea, c.slug, c.name);
                        line (c.name, 15.0f, true, tokens::bright, 22); badge();
                        if (c.bio.isNotEmpty()) line (c.bio.upToFirstOccurrenceOf (".", false, false).substring (0, 40), 12.5f, false, tokens::dim, 18);
                        const int n = count (c.slug);
                        line (juce::String (n) + (n == 1 ? " product" : " products") + (c.country.isNotEmpty() ? dot() + c.country : juce::String()), 12.5f, false, tokens::faint, 18);
                    }
                    auto btn = juce::Rectangle<float> (a.getX() + 18.0f, a.getBottom() - 46.0f, a.getWidth() - 36.0f, 32.0f);
                    g.setColour (hot.kind == Kind::apply ? tokens::indigo : juce::Colours::transparentBlack);
                    g.fillRoundedRectangle (btn, 10.0f);
                    if (hot.kind != Kind::apply) { g.setColour (isHover ? tokens::link : tokens::border.brighter (0.3f)); g.drawRoundedRectangle (btn.reduced (0.5f), 10.0f, 1.0f); }
                    g.setColour (juce::Colours::white);
                    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
                    g.drawText (hot.kind == Kind::apply ? "Apply to sell" : "See their shelf", btn.toNearestInt(), juce::Justification::centred, false);
                    break;
                }
                case Kind::tile:
                {
                    const auto& t = themes()[(size_t) hot.index];
                    const auto box = isHover ? a.expanded (2.0f) : a;
                    g.setGradientFill (juce::ColourGradient (juce::Colour (t.a), box.getX(), box.getY(), juce::Colour (t.b), box.getRight(), box.getBottom(), false));
                    g.fillRoundedRectangle (box, 10.0f);
                    g.setColour (juce::Colours::white);
                    g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
                    g.drawText (t.name, hot.area.reduced (18, 0), juce::Justification::centredLeft, true);
                    break;
                }
                case Kind::person:
                {
                    const auto& c = makers[(size_t) hot.index];
                    g.setColour (isHover ? tokens::cardHi : tokens::card);
                    g.fillRoundedRectangle (a, 10.0f);
                    g.setColour (tokens::border);
                    g.drawRoundedRectangle (a.reduced (0.5f), 10.0f, 1.0f);
                    auto r = hot.area.reduced (14);
                    drawStoreAvatar (g, r.removeFromLeft (r.getHeight()).toFloat(), c.slug, c.name);
                    r.removeFromLeft (14);
                    const int n = count (c.slug);
                    g.setColour (tokens::faint);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (juce::String (n) + (n == 1 ? " title" : " titles"), r.removeFromRight (64), juce::Justification::centredRight, false);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
                    g.drawText (c.name, r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText ((c.flag + " " + c.country).trim(), r, juce::Justification::topLeft, true);
                    break;
                }
                case Kind::versionRow:
                {
                    const auto& v = items[(size_t) hot.index];
                    g.setColour (isHover ? tokens::cardHi : tokens::card);
                    g.fillRoundedRectangle (a, 10.0f);
                    auto r = hot.area.reduced (8);
                    paintCover (g, r.removeFromLeft (r.getHeight()).toFloat(), v, 5.0f);
                    r.removeFromLeft (12);
                    paintStatus (g, r.removeFromRight (140), v, juce::Justification::centredRight);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
                    g.drawText (v.label, r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);
                    juce::String sub = v.creatorName;
                    if (v.key.isNotEmpty()) sub += dot() + v.key;
                    if (v.bpm > 0.0) sub += dot() + juce::String (v.bpm, 0) + " BPM";
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (sub, r, juce::Justification::topLeft, true);
                    break;
                }
                case Kind::prodRent:
                case Kind::prodBuy:
                {
                    const bool on = hot.index == 1;
                    g.setColour (on ? tokens::card.interpolatedWith (tokens::indigo, 0.10f) : tokens::card);
                    g.fillRoundedRectangle (a, 10.0f);
                    g.setColour (on ? tokens::indigo : (isHover ? tokens::border.brighter (0.4f) : tokens::border));
                    g.drawRoundedRectangle (a.reduced (0.5f), 10.0f, on ? 1.5f : 1.0f);
                    auto r = hot.area.reduced (16, 10);
                    auto radio = r.removeFromLeft (18).withSizeKeepingCentre (18, 18).toFloat();
                    g.setColour (on ? tokens::indigo : tokens::faint);
                    g.drawEllipse (radio.reduced (1.0f), 1.6f);
                    if (on) g.fillEllipse (radio.reduced (5.0f));
                    r.removeFromLeft (12);
                    const auto price = hot.key.upToFirstOccurrenceOf ("\n", false, false);
                    const auto note  = hot.key.fromFirstOccurrenceOf ("\n", false, false);
                    g.setColour (tokens::bright);
                    g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
                    g.drawText (price, r.removeFromRight (110), juce::Justification::centredRight, false);
                    g.drawText (hot.label, r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);
                    g.setColour (tokens::dim);
                    g.setFont (juce::Font (juce::FontOptions (12.5f)));
                    g.drawText (note, r, juce::Justification::topLeft, true);
                    break;
                }
                case Kind::syncMail:
                case Kind::youtube:
                case Kind::channel:
                case Kind::apple:
                case Kind::cancel:
                case Kind::upgrade:    paintButton (g, hot, isHover, 2); break;
                case Kind::retry:      paintButton (g, hot, isHover, 1); break;
                case Kind::next:
                case Kind::confirm:
                case Kind::buyCredits:
                case Kind::signIn:
                case Kind::open:
                case Kind::install:    paintButton (g, hot, isHover, 0); break;
            }
        }

        int hotAt (juce::Point<int> p) const
        {
            for (int i = (int) hots.size() - 1; i >= 0; --i)
                if (hots[(size_t) i].area.contains (p)) return i;
            return -1;
        }

        juce::TextEditor search;
        Place place;
        std::vector<Place> history;
        juce::String countryFilter;

        std::vector<Hot> hots;
        std::vector<Text> texts;
        std::vector<std::pair<juce::Rectangle<int>, int>> boxes;   // 0 card, 1 profile, 2 confirm
        std::map<juce::String, int> anchors;
        std::map<juce::String, std::vector<int>> byCreator;
        std::map<juce::String, juce::String> countryOfSlug;
        std::map<juce::String, juce::Image> art;
        std::set<juce::String> requested;

        int margin { 20 }, w { 360 };
        juce::Rectangle<int> header, searchArea, heroCard, heroText, heroLogo, heroQr, heroQrCaption, songCover, profileBox;
        int hovered { -1 };
    };

    ezamano::Catalogue catalogue;
    std::map<juce::String, ezamano::Holding> holdings;
    bool signedIn { false };
    int credits { -1 };
    juce::String busyVersion;
    bool confirming { false }, chooseRent { true };
    Notice notice;

    juce::Viewport viewport;
    Page page;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StoreShowcase)
};

} // namespace ezstore
