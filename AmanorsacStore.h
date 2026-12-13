// ============================================================================
//  AmanorsacStore.h -- PerformLive's side of the Amanorsac Store.
//
//  The web side lives on amanorsac.studio (a Cloudflare Worker in front of a
//  Supabase project). The contract is the studio's "PerformLive <-> Amanorsac
//  Store integration" document; nothing here changes shape without that
//  document changing first. In short:
//
//    accounts   Supabase email + password, the same account as the website.
//               Tokens last an hour; a 401 anywhere means sign in again.
//    install    performlive://install/<version_id>  ->  GET /api/store/manifest
//               -> download the ten tracks (signed links, one hour, Range OK)
//               -> build the song. The manifest is kept beside the files.
//    library    GET /api/store/library: everything the account can open.
//    rentals    14 days; PerformLive enforces licence.expires_at, with 3 days'
//               grace offline on the strength of the last saved manifest.
//    publish    a creator's song goes up from inside the app: rows in
//               Supabase, tracks through the Worker in parts, then submit.
//
//  Everything network runs on a small thread pool; every callback lands on
//  the message thread. The only thing embedded in the binary is Supabase's
//  publishable key, which is public by design (it is in every page of the
//  site); what an account may do is decided on the server.
//
//  Files land under productpaths::machineState()/Store/<version_id>/, which
//  is per-user on every platform -- the licence belongs to the account, not
//  the computer.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "ProductPaths.h"
#include "StoreVault.h"   // sealed audio, signed manifests, the trusted clock

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <wincrypt.h>
 #pragma comment (lib, "crypt32.lib")
#endif

namespace ezamano
{

//==============================================================================
//  The saved session (a refresh token) at rest. Windows: DPAPI, tied to this
//  user's login, never a UI prompt (CRYPTPROTECT_UI_FORBIDDEN fails instead
//  of blocking an audio app). An undecryptable blob -- the password was reset
//  by an administrator, the profile moved -- is an empty result, and the app
//  simply asks for a sign-in again. Mac and iPad: the file sits in the user's
//  own Application Support folder, which the OS keeps per user.
//==============================================================================
namespace secrets   // the operating system's own protection: StoreVault.h
{
    inline juce::MemoryBlock seal (const juce::MemoryBlock& plain)  { return ezvault::os::seal (plain); }
    inline juce::MemoryBlock open (const juce::MemoryBlock& sealed) { return ezvault::os::open (sealed); }
}

inline constexpr const char* kSiteUrl      = "https://amanorsac.studio";
inline constexpr const char* kSupabaseUrl  = "https://kdxckigyhpnwhwgjdgqq.supabase.co";
inline constexpr const char* kSupabaseKey  = "sb_publishable_PlVBmRgFdhTkVMurXLiBFQ_NjiVssQp";
inline constexpr const char* kUrlScheme    = "performlive";
inline constexpr int         kOfflineGraceDays = 3;
inline constexpr int         kMaxTracks    = 10;

/** Apple 3.1.3(b): on iPhone and iPad the app may only use what the account
    already owns -- no prices, no buying, no words or links that send anyone
    to buy on the website. Windows and Mac show the store and a "Browse the
    store" button that opens amanorsac.studio. Nothing is ever paid for inside
    the app on any platform. "--ios-store" shows the iPhone/iPad version on a
    desktop, for checking. */
inline bool storeBrowsingAllowed()
{
   #if JUCE_IOS
    return false;
   #else
    static const bool allowed = ! juce::JUCEApplicationBase::getCommandLineParameters().contains ("--ios-store");
    return allowed;
   #endif
}

/** The item's page on amanorsac.studio (desktop only). */
inline juce::String itemPageUrl (const juce::String& songSlug)
{
    return juce::String (kSiteUrl) + (songSlug.isNotEmpty() ? "/store/item?p=" + juce::URL::addEscapeChars (songSlug, true) : juce::String ("/store"));
}

//==============================================================================
//  Slots. Always these ten, always in this order. click and guide are the
//  song's own tracks (they go to the band's ears); the other eight are the
//  music and map onto a row's eight decks in this order.
//==============================================================================
inline const juce::StringArray& slotNames()
{
    static const juce::StringArray s { "click", "guide", "drums", "bass", "keys", "guitars", "piano", "aux_keys", "horns", "bgv" };
    return s;
}

/** -1 for click/guide/unknown, else the deck index 0..7 the slot lands on. */
inline int deckForSlot (const juce::String& slot)
{
    const int i = slotNames().indexOf (slot);
    return i >= 2 ? i - 2 : -1;
}

/** A loop pack's tracks all use this slot; each loop carries its own id and name. */
inline constexpr const char* kLoopSlot = "loop";
inline constexpr int kMaxPackLoops = 1000;

inline juce::String prettySlot (const juce::String& slot)
{
    if (slot == "aux_keys") return "Aux Keys";
    if (slot == "bgv")      return "BGV";
    return slot.substring (0, 1).toUpperCase() + slot.substring (1);
}

//==============================================================================
struct Result
{
    bool ok { false };
    int  status { 0 };
    juce::String code, message;
    juce::var body;

    static Result success (juce::var b = {}) { Result r; r.ok = true; r.status = 200; r.body = std::move (b); return r; }
    static Result failure (juce::String msg, juce::String code = {}, int status = 0)
    { Result r; r.message = std::move (msg); r.code = std::move (code); r.status = status; return r; }
    bool needsSignIn() const { return status == 401 || code == "sign_in"; }
};

struct Track
{
    juce::String slot, url, etag, format { "wav" };   // format: wav today; flac is the candidate
    // loop packs: a stable id (with the etag it decides "already have it"),
    // the loop's own name, tempo, key and metre
    juce::String id, name, key, timeSig;
    double bpm { 0.0 };
    juce::String localName;   // loops: the file name on disk, set by parseManifest (unique within the pack)
    /** A pack's sound: a loop, or one key of a pad, or an FX sound (the store
        may name the slot for what it is; they are all installed the same way). */
    bool isLoop() const { return slot == kLoopSlot || slot == "pad" || slot == "fx" || slot == "texture" || slot == "sample" || slot == "sound"; }
    /** The key the installed file is filed under: the slot, or "loop:<id>". */
    juce::String fileKey() const { return isLoop() ? "loop:" + id : slot; }
    juce::String displayName() const { return isLoop() ? (name.isNotEmpty() ? name : juce::String ("Loop")) : prettySlot (slot); }
    juce::String fileName() const
    {
        const auto f = format.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");
        const juce::String ext = f.isEmpty() ? juce::String ("wav") : f;
        return isLoop() ? "loops/" + localName + "." + ext : slot + "." + ext;
    }
    int order { 0 };
    juce::int64 bytes { 0 };
    int sampleRate { 0 }, channels { 0 };
    double durationSeconds { 0.0 };
};

struct SectionInfo { int position { 0 }; juce::String name; double seconds { 0.0 }; int bar { 1 }; };

struct Manifest
{
    juce::String versionId, songId, songSlug, title, writers;
    juce::String label { "Original" }, kind { "song" }, lane { "songs" };
    juce::String key, timeSig { "4/4" }, album, feat, youtube, art, page;
    double bpm { 0.0 }, lengthSeconds { 0.0 };
    int year { 0 };
    bool isOriginal { true };
    juce::String creatorSlug, creatorName, creatorKind;
    juce::String licenceKind;      // buy, rent, owner
    juce::int64 purchasedAt { 0 }, expiresAt { 0 }, linksExpireAt { 0 };   // ms since epoch; 0 = none
    std::vector<Track> tracks;
    std::vector<SectionInfo> sections;
    juce::var raw;                 // the document as received, saved beside the files

    juce::String displayTitle() const { return isPack() || label.isEmpty() || label == "Original" ? title : title + " (" + label + ")"; }
    bool isPack() const { return kind == "pack"; }
    bool isRental() const { return licenceKind == "rent"; }
};

/** ISO 8601 "2026-10-11T10:00:00Z" -> ms since epoch; 0 when empty or unreadable. */
inline juce::int64 parseIsoTime (const juce::String& s)
{
    if (s.isEmpty()) return 0;
    const auto t = juce::Time::fromISO8601 (s);
    return t.toMilliseconds() > 0 ? t.toMilliseconds() : 0;
}

inline Manifest parseManifest (const juce::var& v)
{
    Manifest m;
    m.raw = v;
    m.versionId = v.getProperty ("version_id", "").toString();
    const auto song = v.getProperty ("song", {});
    m.songId   = song.getProperty ("id", "").toString();
    m.songSlug = song.getProperty ("slug", "").toString();
    m.title    = song.getProperty ("title", "").toString();
    m.writers  = song.getProperty ("writers", "").toString();
    const auto ver = v.getProperty ("version", {});
    m.label      = ver.getProperty ("label", "Original").toString();
    m.isOriginal = (bool) ver.getProperty ("is_original", true);
    m.kind       = ver.getProperty ("kind", "song").toString();
    m.lane       = ver.getProperty ("lane", "songs").toString();
    m.key        = ver.getProperty ("key", "").toString();
    m.bpm        = (double) ver.getProperty ("bpm", 0.0);
    m.timeSig    = ver.getProperty ("time_sig", "4/4").toString();
    m.lengthSeconds = (double) ver.getProperty ("length_seconds", 0.0);
    m.year       = (int) ver.getProperty ("year", 0);
    m.album      = ver.getProperty ("album", "").toString();
    m.feat       = ver.getProperty ("feat", "").toString();
    m.youtube    = ver.getProperty ("youtube", "").toString();
    m.art        = ver.getProperty ("art", "").toString();
    const auto cr = v.getProperty ("creator", {});
    m.creatorSlug = cr.getProperty ("slug", "").toString();
    m.creatorName = cr.getProperty ("name", "").toString();
    m.creatorKind = cr.getProperty ("kind", "").toString();
    const auto lic = v.getProperty ("licence", {});
    m.licenceKind = lic.getProperty ("kind", "").toString();
    m.purchasedAt = parseIsoTime (lic.getProperty ("purchased_at", "").toString());
    m.expiresAt   = parseIsoTime (lic.getProperty ("expires_at", "").toString());
    m.linksExpireAt = parseIsoTime (v.getProperty ("links_expire_at", "").toString());
    m.page = v.getProperty ("page", "").toString();

    if (auto* arr = v.getProperty ("tracks", {}).getArray())
        for (const auto& t : *arr)
        {
            Track tr;
            tr.slot  = t.getProperty ("slot", "").toString();
            tr.url   = t.getProperty ("url", "").toString();
            tr.etag  = t.getProperty ("etag", "").toString();
            tr.format = t.getProperty ("format", "wav").toString();
            tr.order = (int) t.getProperty ("order", 0);
            tr.bytes = (juce::int64) t.getProperty ("bytes", 0);
            tr.sampleRate = (int) t.getProperty ("sample_rate", 0);
            tr.channels   = (int) t.getProperty ("channels", 0);
            tr.durationSeconds = (double) t.getProperty ("duration_seconds", 0.0);
            if (tr.isLoop())
            {
                // SECURITY: the id and name become part of a file name -- keep only safe characters
                tr.id      = t.getProperty ("id", "").toString().retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_").substring (0, 64);
                tr.name    = t.getProperty ("name", "").toString().trim().substring (0, 80);
                tr.bpm     = juce::jlimit (0.0, 400.0, (double) t.getProperty ("bpm", 0.0));
                tr.key     = t.getProperty ("key", "").toString().substring (0, 12);
                tr.timeSig = t.getProperty ("time_sig", "").toString().substring (0, 8);
                if (tr.id.isEmpty())   // a manifest from before loops had ids: the file's address, minus the signature
                    tr.id = juce::String::toHexString (tr.url.upToFirstOccurrenceOf ("?", false, false).hashCode64());
                if (m.kind == "pack" && tr.url.startsWith ("https://") && (int) m.tracks.size() < kMaxPackLoops)
                    m.tracks.push_back (tr);
                continue;
            }
            // SECURITY: only slots we know, only https links, no path games.
            if (m.kind != "pack" && slotNames().contains (tr.slot) && tr.url.startsWith ("https://") && (int) m.tracks.size() < kMaxTracks)
                m.tracks.push_back (tr);
        }
    // loops: a readable, unique file name per loop ("Loop 1 - 135bpm")
    {
        std::set<juce::String> used;
        for (auto& tr : m.tracks)
        {
            if (! tr.isLoop()) continue;
            auto base = juce::File::createLegalFileName (tr.displayName()).removeCharacters (".").trim();
            if (base.isEmpty()) base = "Loop";
            if (tr.bpm > 0.0) base << " - " << juce::String (juce::roundToInt (tr.bpm)) << "bpm";
            auto nameOnDisk = base;
            for (int n = 2; used.count (nameOnDisk.toLowerCase()) > 0; ++n) nameOnDisk = base + " (" + juce::String (n) + ")";
            used.insert (nameOnDisk.toLowerCase());
            tr.localName = nameOnDisk;
        }
    }
    if (auto* arr = v.getProperty ("sections", {}).getArray())
        for (const auto& s : *arr)
        {
            SectionInfo si;
            si.position = (int) s.getProperty ("position", 0);
            si.name     = s.getProperty ("name", "").toString().substring (0, 64);
            si.seconds  = (double) s.getProperty ("seconds", 0.0);
            si.bar      = (int) s.getProperty ("bar", 1);
            if (m.sections.size() < 200) m.sections.push_back (si);
        }
    std::sort (m.sections.begin(), m.sections.end(), [] (const SectionInfo& a, const SectionInfo& b) { return a.seconds < b.seconds; });
    return m;
}

//==============================================================================
//  Rentals. A rental works until licence.expires_at; offline, the last saved
//  manifest is trusted for kOfflineGraceDays past that, then the song stops.
//==============================================================================
struct LicenceState
{
    enum Kind { none, owned, rentalActive, rentalGrace, rentalExpired } kind { none };
    int daysLeft { 0 };
    bool playable() const { return kind == owned || kind == rentalActive || kind == rentalGrace; }
    juce::String badge() const
    {
        switch (kind)
        {
            case owned:         return "Bought";
            case rentalActive:  return "Rental " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " " + juce::String (daysLeft) + (daysLeft == 1 ? " day left" : " days left");
            case rentalGrace:   return "Rental ended - check online";
            case rentalExpired: return "Rental ended";
            default:            return {};
        }
    }
};

inline LicenceState licenceStateOf (const Manifest& m, juce::int64 nowMs = ezvault::trustedNow())   // a clock set back does not revive a rental
{
    LicenceState s;
    if (m.licenceKind.isEmpty()) return s;
    if (! m.isRental()) { s.kind = LicenceState::owned; return s; }
    if (m.expiresAt <= 0) { s.kind = LicenceState::rentalExpired; return s; }
    const juce::int64 left = m.expiresAt - nowMs;
    if (left > 0) { s.kind = LicenceState::rentalActive; s.daysLeft = (int) ((left + 86399999) / 86400000); return s; }
    if (-left < (juce::int64) kOfflineGraceDays * 86400000) { s.kind = LicenceState::rentalGrace; return s; }
    s.kind = LicenceState::rentalExpired;
    return s;
}

//==============================================================================
struct LibraryItem
{
    juce::String versionId, kind, title, creatorName, creatorSlug, label, songSlug, manifestUrl, art, lane, versionKind;
    juce::int64 purchasedAt { 0 }, expiresAt { 0 };
    bool installed { false };   // filled in by the client: the manifest is on disk
};

struct Installed
{
    Manifest manifest;
    juce::File folder;
    std::map<juce::String, juce::File> files;   // slot -> file on disk
};

struct Progress
{
    juce::String stage;   // "Downloading drums (3 of 10)"
    double fraction { 0.0 };
};

struct Creator { juce::String slug, name, kind; bool valid { false }; };

//==============================================================================
//  The catalogue, as the store's public store_shelf view has it: one row per
//  version (a song can have an Original, a Live, an Arrangement ...), with the
//  song, the maker and the price flattened in. Readable without signing in.
//==============================================================================
struct ShelfItem
{
    juce::String versionId, songId, songSlug, title, writers;
    juce::String creatorSlug, creatorName, creatorKind, flag, country;
    juce::String label { "Original" }, key, timeSig { "4/4" }, album, feat, youtube, artKey, status, currency { "usd" };
    juce::String kind { "song" }, lane { "songs" }, link, creatorYoutube;
    bool isOriginal { true };
    int lengthSeconds { 0 };
    juce::int64 released { 0 };   // approved_at, else created_at: the website sorts "newest" by this
    double bpm { 0.0 };
    int year { 0 }, rentCents { 0 }, buyCents { 0 }, rentCredits { 0 }, buyCredits { 0 }, sales { 0 };
    int priceCredits { 0 };   // the website's price in Store credits (one credit is $0.50), 0 when priced in money
    juce::int64 createdAt { 0 };

    juce::String displayTitle() const { return label.isEmpty() || label == "Original" ? title : title + " (" + label + ")"; }
    bool onSale() const { return status == "approved" || status == "live" || status == "on_sale"; }
    bool comingSoon() const { return status == "coming_soon"; }
    juce::String artUrl() const { return artKey.isEmpty() ? juce::String() : artKey.startsWith ("https://") ? artKey : juce::String (kSiteUrl) + "/store-art/" + versionId; }
    bool isAlbum() const { return label == "Album" || label == "EP"; }   // the website's rule: an album is a version labelled Album or EP
    juce::String artistLine() const { return feat.isNotEmpty() ? creatorName + " ft. " + feat : creatorName; }
};

struct CreatorInfo { juce::String slug, name, kind, country, flag, bio, youtube, apple; };

struct Catalogue
{
    std::vector<ShelfItem> items;
    std::vector<CreatorInfo> creators;
    bool loaded { false };
    juce::String error;

    const ShelfItem* find (const juce::String& versionId) const
    {
        for (const auto& i : items) if (i.versionId == versionId) return &i;
        return nullptr;
    }
    const CreatorInfo* creator (const juce::String& slug) const
    {
        for (const auto& c : creators) if (c.slug == slug) return &c;
        return nullptr;
    }
};

/** What this account holds of a version: nothing, bought, or rented until a date. */
struct Holding { juce::String kind; juce::int64 expiresAt { 0 }; bool installed { false }; };

/** Credits for a price. The store may give credits outright (rent_credits /
    buy_credits); until it does, one credit is one US dollar, rounded up. */
inline int creditsFor (int cents, int given) { return given > 0 ? given : (cents <= 0 ? 0 : (cents + 99) / 100); }

inline ShelfItem parseShelfItem (const juce::var& v)
{
    ShelfItem s;
    s.versionId   = v.getProperty ("id", "").toString();
    s.songId      = v.getProperty ("song_id", "").toString();
    s.songSlug    = v.getProperty ("song_slug", "").toString();
    s.title       = v.getProperty ("title", "").toString();
    s.writers     = v.getProperty ("writers", "").toString();
    s.creatorSlug = v.getProperty ("creator_slug", "").toString();
    s.creatorName = v.getProperty ("creator_name", "").toString();
    s.creatorKind = v.getProperty ("creator_kind", "").toString();
    s.flag        = v.getProperty ("flag", "").toString();
    s.country     = v.getProperty ("country", "").toString();
    s.label       = v.getProperty ("label", "Original").toString();
    s.key         = v.getProperty ("key", "").toString();
    s.timeSig     = v.getProperty ("time_sig", "4/4").toString();
    s.album       = v.getProperty ("album", "").toString();
    s.feat        = v.getProperty ("feat", "").toString();
    s.youtube     = v.getProperty ("youtube", "").toString();
    s.artKey      = v.getProperty ("art_key", "").toString();
    s.status      = v.getProperty ("status", "").toString();
    s.currency    = v.getProperty ("currency", "usd").toString();
    s.bpm         = (double) v.getProperty ("bpm", 0.0);
    s.year        = (int) v.getProperty ("year", 0);
    s.rentCents   = (int) v.getProperty ("rent_cents", 0);
    s.buyCents    = (int) v.getProperty ("buy_cents", 0);
    s.rentCredits = creditsFor (s.rentCents, (int) v.getProperty ("rent_credits", 0));
    s.buyCredits  = creditsFor (s.buyCents, (int) v.getProperty ("buy_credits", 0));
    s.priceCredits = (int) v.getProperty ("price_credits", 0);
    s.sales       = (int) v.getProperty ("sales", 0);
    s.createdAt   = parseIsoTime (v.getProperty ("created_at", "").toString());
    s.released    = parseIsoTime (v.getProperty ("approved_at", "").toString());
    if (s.released == 0) s.released = s.createdAt;
    s.kind        = v.getProperty ("kind", "song").toString();
    s.lane        = v.getProperty ("lane", "songs").toString();
    s.link        = v.getProperty ("link", "").toString();
    s.creatorYoutube = v.getProperty ("creator_youtube", "").toString();
    s.isOriginal  = (bool) v.getProperty ("is_original", true);
    s.lengthSeconds = (int) v.getProperty ("length_seconds", 0);
    for (auto* str : { &s.writers, &s.key, &s.album, &s.feat, &s.youtube, &s.artKey, &s.flag, &s.country })
        if (*str == "null") str->clear();   // a JSON null reads back as "null" through toString
    return s;
}

//==============================================================================
//  Where things go on disk.
//==============================================================================
inline juce::File storeRoot()
{
    auto dir = productpaths::machineState().getChildFile ("Store");
    dir.createDirectory();
    return dir;
}

/** SECURITY: a version id is a UUID; anything else is refused before it can name a folder. */
inline bool versionIdLooksValid (const juce::String& id)
{
    if (id.length() < 8 || id.length() > 64) return false;
    for (auto c : id) if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '-')) return false;
    return true;
}

inline juce::File versionFolder (const juce::String& versionId)
{
    jassert (versionIdLooksValid (versionId));
    return storeRoot().getChildFile (versionId);
}

inline juce::File manifestFileFor (const juce::String& versionId) { return versionFolder (versionId).getChildFile ("manifest.json"); }

/** The version id a file under the store folder belongs to, or "". */
inline juce::String versionIdOfFile (const juce::File& f)
{
    static const juce::File root = storeRoot();   // created once: this runs for every row several times a second
    if (! f.isAChildOf (root)) return {};
    auto rel = f.getRelativePathFrom (root);
    const auto id = rel.upToFirstOccurrenceOf ("\\", false, false).upToFirstOccurrenceOf ("/", false, false);
    return versionIdLooksValid (id) ? id : juce::String();
}

inline juce::File manifestSignatureFor (const juce::String& versionId) { return versionFolder (versionId).getChildFile ("manifest.sig"); }

/** The saved manifest as it is on disk, signed or not. Only for comparing
    file tags when a download resumes -- never for deciding what may play. */
inline std::optional<Manifest> readSavedManifestUnverified (const juce::String& versionId)
{
    if (! versionIdLooksValid (versionId)) return std::nullopt;
    const auto f = manifestFileFor (versionId);
    if (! f.existsAsFile() || f.getSize() > 4 * 1024 * 1024) return std::nullopt;
    const auto v = juce::JSON::parse (f.loadFileAsString());
    if (! v.isObject()) return std::nullopt;
    auto m = parseManifest (v);
    if (m.versionId != versionId) return std::nullopt;
    return m;
}

/** The saved manifest, only if it is exactly what this app wrote after the
    store sent it. A manifest edited by hand (a rental's end date, "rent" to
    "buy"), copied from another computer, or saved before signing existed is
    not accepted: the pack comes from the store again, which checks the
    account. */
inline std::optional<Manifest> readSavedManifest (const juce::String& versionId)
{
    if (! versionIdLooksValid (versionId)) return std::nullopt;
    const auto f = manifestFileFor (versionId);
    const auto sig = manifestSignatureFor (versionId);
    if (! f.existsAsFile() || f.getSize() > 4 * 1024 * 1024 || ! sig.existsAsFile() || sig.getSize() > 256) return std::nullopt;
    const auto text = f.loadFileAsString();
    if (! ezvault::signatureMatches (text, sig.loadFileAsString())) return std::nullopt;
    const auto v = juce::JSON::parse (text);
    if (! v.isObject()) return std::nullopt;
    auto m = parseManifest (v);
    if (m.versionId != versionId) return std::nullopt;
    return m;
}

inline bool saveManifest (const Manifest& m)
{
    const auto f = manifestFileFor (m.versionId);
    f.getParentDirectory().createDirectory();
    const auto text = juce::JSON::toString (m.raw);
    if (! f.replaceWithText (text)) return false;
    // signed over what is actually on disk (line endings included)
    return manifestSignatureFor (m.versionId).replaceWithText (ezvault::signText (f.loadFileAsString()));
}

/** "performlive://install/<id>" (or the bare id after --install) -> the id, or "". */
inline juce::String versionIdFromLink (const juce::String& text)
{
    auto s = text.trim().unquoted().trim();
    const juce::String prefix = juce::String (kUrlScheme) + "://install/";
    int at = s.indexOfIgnoreCase (prefix);
    if (at < 0) return {};
    s = s.substring (at + prefix.length());
    s = s.upToFirstOccurrenceOf ("?", false, false).upToFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (" ", false, false).trim();
    return versionIdLooksValid (s) ? s : juce::String();
}

//==============================================================================
//  The client.
//==============================================================================
class Client
{
public:
    Client() : pool (2) { loadSession(); }
    ~Client() { pool.removeAllJobs (true, 4000); }

    /** Signed in / out, on the message thread. More than one part of the app
        listens (the panel, the pending install), so this is a list. */
    void addSessionListener (std::function<void()> fn) { sessionListeners.push_back (std::move (fn)); }
    void sessionChanged() { for (auto& fn : sessionListeners) if (fn) fn(); }

    //-- account ---------------------------------------------------------------
    bool isSignedIn() const { const juce::ScopedLock sl (lock); return accessToken.isNotEmpty(); }
    juce::String email() const { const juce::ScopedLock sl (lock); return userEmail; }
    juce::String userId() const { const juce::ScopedLock sl (lock); return userIdValue; }

    void signIn (const juce::String& emailIn, const juce::String& password, std::function<void (Result)> cb)
    {
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty ("email", emailIn.trim());
        body->setProperty ("password", password);
        run ([this, body] { return supabase ("POST", "/auth/v1/token?grant_type=password", juce::var (body.get()), false); },
             [this, cb, emailIn] (Result r)
             {
                 if (r.ok) { adoptSession (r.body); sessionChanged(); }
                 else juce::Logger::writeToLog ("Store sign-in refused for " + emailIn.trim() + ": HTTP " + juce::String (r.status)
                                                + " " + r.code + " - " + r.message);
                 if (r.ok) {}
                 else if (r.code == "email_not_confirmed" || r.message.containsIgnoreCase ("not confirmed"))
                 { r.code = "email_not_confirmed"; r.message = "This email hasn't been confirmed yet. Open the link in the email from amanorsac.studio, then sign in."; }
                 else if (r.code == "invalid_credentials")
                 { r.code = "invalid_credentials"; r.message = "That email and password don't match. Check them and try again."; }
                 if (cb) cb (r);
             });
    }

    /** The website's "Send the link again": a fresh confirmation email for a sign-up that was never confirmed. */
    void resendConfirmation (const juce::String& emailIn, std::function<void (Result)> cb)
    {
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty ("type", "signup");
        body->setProperty ("email", emailIn.trim());
        run ([this, body] { return supabase ("POST", "/auth/v1/resend", juce::var (body.get()), false); },
             [cb] (Result r)
             {
                 if (r.ok) r.message = "Sent. Check your inbox for the confirmation link, then sign in.";
                 if (cb) cb (r);
             });
    }

    void signOut()
    {
        { const juce::ScopedLock sl (lock); accessToken.clear(); refreshToken.clear(); userEmail.clear(); userIdValue.clear(); expiresAtMs = 0; }
        sessionFile().deleteFile();
        sessionChanged();
    }

    //-- reading ---------------------------------------------------------------
    void fetchLibrary (std::function<void (Result, std::vector<LibraryItem>)> cb)
    {
        run ([this] { return worker ("GET", "/api/store/library", {}); },
             [cb] (Result r)
             {
                 std::vector<LibraryItem> items;
                 if (r.ok)
                     if (auto* arr = r.body.getProperty ("items", {}).getArray())
                         for (const auto& v : *arr)
                         {
                             LibraryItem it;
                             it.versionId   = v.getProperty ("version_id", "").toString();
                             if (! versionIdLooksValid (it.versionId)) continue;
                             it.kind        = v.getProperty ("kind", "").toString();
                             it.title       = v.getProperty ("title", "").toString();
                             it.creatorName = v.getProperty ("creator_name", "").toString();
                             it.creatorSlug = v.getProperty ("creator_slug", "").toString();
                             it.label       = v.getProperty ("label", "").toString();
                             it.songSlug    = v.getProperty ("song_slug", "").toString();
                             it.manifestUrl = v.getProperty ("manifest", "").toString();
                             it.art         = v.getProperty ("art", "").toString();
                             it.lane        = v.getProperty ("lane", "").toString();
                             it.versionKind = v.getProperty ("version_kind", "").toString();
                             it.purchasedAt = parseIsoTime (v.getProperty ("purchased_at", "").toString());
                             it.expiresAt   = parseIsoTime (v.getProperty ("expires_at", "").toString());
                             it.installed   = readSavedManifest (it.versionId).has_value();   // an unsigned or edited manifest is "not installed": it is fetched again
                             items.push_back (it);
                         }
                 if (cb) cb (r, std::move (items));
             });
    }

    void fetchManifest (const juce::String& versionId, std::function<void (Result, std::optional<Manifest>)> cb)
    {
        if (! versionIdLooksValid (versionId)) { if (cb) cb (Result::failure ("That link isn't a song.", "bad_link"), std::nullopt); return; }
        run ([this, versionId] { return worker ("GET", "/api/store/manifest/" + versionId, {}); },
             [cb] (Result r)
             {
                 std::optional<Manifest> m;
                 if (r.ok && r.body.isObject()) m = parseManifest (r.body);
                 if (cb) cb (r, m);
             });
    }

    /** Manifest -> files on disk, resuming what is there and skipping tracks
        whose etag matches the last saved manifest. */
    void install (const juce::String& versionId,
                  std::function<void (Progress)> onProgress,
                  std::function<void (Result, std::optional<Installed>)> cb)
    {
        if (! versionIdLooksValid (versionId)) { if (cb) cb (Result::failure ("That link isn't a song.", "bad_link"), std::nullopt); return; }
        if (installing.exchange (true)) { if (cb) cb (Result::failure ("A song is already being installed. Let it finish first.", "busy"), std::nullopt); return; }
        cancelRequested.store (false);

        juce::WeakReference<Client> safe (this);
        pool.addJob ([safe, versionId, onProgress, cb]
        {
            auto* self = safe.get();
            if (self == nullptr) return;
            std::optional<Installed> installed;
            Result r = self->installNow (versionId, onProgress, installed);
            juce::MessageManager::callAsync ([safe, r, installed, cb]
            {
                if (auto* s = safe.get()) s->installing.store (false);
                if (cb) cb (r, installed);
            });
        });
    }

    void cancelInstall() { cancelRequested.store (true); }
    bool isInstalling() const { return installing.load(); }

    /** Re-reads the manifest from the store (a purchase, a renewed rental) and
        saves it. Never touches the files. */
    void refreshManifest (const juce::String& versionId, std::function<void (Result, std::optional<Manifest>)> cb)
    {
        fetchManifest (versionId, [cb] (Result r, std::optional<Manifest> m)
        {
            if (r.ok && m) saveManifest (*m);
            if (cb) cb (r, m);
        });
    }

    //-- publishing ------------------------------------------------------------
    void myCreator (std::function<void (Result, Creator)> cb)
    {
        run ([this] { return supabase ("POST", "/rest/v1/rpc/my_creator", juce::var (new juce::DynamicObject()), true); },
             [cb] (Result r)
             {
                 Creator c;
                 if (r.ok && r.body.isObject())
                 {
                     c.slug = r.body.getProperty ("slug", "").toString();
                     c.name = r.body.getProperty ("name", "").toString();
                     c.kind = r.body.getProperty ("kind", "").toString();
                     c.valid = c.slug.isNotEmpty();
                 }
                 if (cb) cb (r, c);
             });
    }

    struct PublishDraft
    {
        juce::String slug, title, writers, label { "Original" }, key, timeSig { "4/4" }, album, feat, youtube, consent;
        double bpm { 0.0 };
        int year { 0 };
        int rentCents { 0 }, buyCents { 0 };
        std::map<juce::String, juce::File> tracks;   // slot -> WAV
        juce::File art;
        std::vector<SectionInfo> sections;
        double lengthSeconds { 0.0 };
    };

    /** The whole publish dance on a pool thread: song, version, every track
        in parts, the art, the sections, the price, submit. */
    void publish (PublishDraft draft, const Creator& creator,
                  std::function<void (Progress)> onProgress,
                  std::function<void (Result, juce::String versionId)> cb)
    {
        if (installing.exchange (true)) { if (cb) cb (Result::failure ("Something else is transferring. Let it finish first.", "busy"), {}); return; }
        cancelRequested.store (false);
        juce::WeakReference<Client> safe (this);
        pool.addJob ([safe, draft, creator, onProgress, cb]
        {
            auto* self = safe.get();
            if (self == nullptr) return;
            juce::String versionId;
            Result r = self->publishNow (draft, creator, onProgress, versionId);
            juce::MessageManager::callAsync ([safe, r, versionId, cb]
            {
                if (auto* s = safe.get()) s->installing.store (false);
                if (cb) cb (r, versionId);
            });
        });
    }

    //-- the catalogue and credits ---------------------------------------------
    /** Everything on the shelf plus the makers. Public: no sign-in needed. */
    /** `lanes`: "pads,fx,..." to read only those shelves (a small answer, cheap to re-read often), or "" for all. */
    void fetchCatalogue (std::function<void (Catalogue)> cb, const juce::String& lanes = {})
    {
        run ([this, lanes]
             {
                 auto shelf = supabase ("GET", "/rest/v1/store_shelf?select=*&order=approved_at.desc&limit=1000" + (lanes.isNotEmpty() ? "&lane=in.(" + lanes + ")" : juce::String()), {}, false);
                 if (! shelf.ok) return shelf;
                 auto makers = supabase ("GET", "/rest/v1/store_creators?select=slug,name,kind,country,flag,youtube,apple,bio&approved_at=not.is.null&order=name.asc&limit=1000", {}, false);
                 juce::DynamicObject::Ptr both = new juce::DynamicObject();
                 both->setProperty ("shelf", shelf.body);
                 both->setProperty ("creators", makers.ok ? makers.body : juce::var());
                 return Result::success (juce::var (both.get()));
             },
             [cb] (Result r)
             {
                 Catalogue c;
                 c.loaded = r.ok;
                 if (! r.ok) c.error = r.message;
                 if (auto* arr = r.body.getProperty ("shelf", {}).getArray())
                     for (const auto& v : *arr)
                     {
                         auto item = parseShelfItem (v);
                         if (versionIdLooksValid (item.versionId) && item.title.isNotEmpty() && item.status != "hidden" && item.status != "draft"
                              && item.status != "submitted" && item.status != "rejected")
                             c.items.push_back (item);
                     }
                 if (auto* arr = r.body.getProperty ("creators", {}).getArray())
                     for (const auto& v : *arr)
                     {
                         CreatorInfo ci;
                         ci.slug = v.getProperty ("slug", "").toString();
                         ci.name = v.getProperty ("name", "").toString();
                         ci.kind = v.getProperty ("kind", "").toString();
                         ci.country = v.getProperty ("country", "").toString();
                         ci.flag = v.getProperty ("flag", "").toString();
                         ci.bio = v.getProperty ("bio", "").toString();
                         ci.youtube = v.getProperty ("youtube", "").toString();
                         ci.apple = v.getProperty ("apple", "").toString();
                         if (ci.slug.isNotEmpty()) c.creators.push_back (ci);
                     }
                 if (cb) cb (std::move (c));
             });
    }

    /** A cover from the store (https only, 5 MB at most). An empty image when there is none. */
    void fetchImage (const juce::String& url, std::function<void (juce::Image)> cb)
    {
        if (! url.startsWith ("https://")) { if (cb) cb ({}); return; }
        juce::WeakReference<Client> safe (this);
        pool.addJob ([safe, url, cb]
        {
            juce::Image img;
            int status = 0;
            auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withStatusCode (&status);
            if (std::unique_ptr<juce::InputStream> in (juce::URL (url).createInputStream (options)); in != nullptr && status == 200)
            {
                juce::MemoryBlock data;
                in->readIntoMemoryBlock (data, 5 * 1024 * 1024);
                img = juce::ImageFileFormat::loadFrom (data.getData(), data.getSize());
            }
            juce::MessageManager::callAsync ([safe, img, cb] { if (safe.get() != nullptr && cb) cb (img); });
        });
    }

    /** The account's credit balance; -1 when the store has no credits yet. */
    void fetchCredits (std::function<void (Result, int)> cb)
    {
        run ([this] { return supabase ("POST", "/rest/v1/rpc/my_credits", juce::var (new juce::DynamicObject()), true); },
             [cb] (Result r)
             {
                 int balance = -1;
                 if (r.ok)
                     balance = r.body.isObject() ? (int) r.body.getProperty ("balance", 0)
                             : (r.body.isArray() && r.body.size() > 0) ? (int) r.body[0].getProperty ("balance", 0)
                             : (int) r.body;
                 if (cb) cb (r, balance);
             });
    }

    /** Rent (14 days) or buy a version with credits. The store does the sum,
        takes the credits and writes the licence in one step; afterwards the
        manifest and the library answer exactly as for a card purchase. */
    void spendCredits (const juce::String& versionId, bool rent, std::function<void (Result, int newBalance)> cb)
    {
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty ("p_version", versionId);
        body->setProperty ("p_kind", rent ? "rent" : "buy");
        run ([this, body] { return supabase ("POST", "/rest/v1/rpc/spend_credits", juce::var (body.get()), true); },
             [cb] (Result r)
             {
                 int balance = -1;
                 if (r.ok)
                 {
                     const auto row = r.body.isArray() && r.body.size() > 0 ? r.body[0] : r.body;
                     balance = (int) row.getProperty ("balance", -1);
                 }
                 else if (r.status == 404 || r.code == "PGRST202")
                     r.message = "Paying with credits isn't switched on in the store yet.";
                 else if (r.message.containsIgnoreCase ("insufficient") || r.code == "insufficient_credits")
                 { r.code = "insufficient_credits"; r.message = "Not enough credits. Top up on amanorsac.studio and try again."; }
                 if (cb) cb (r, balance);
             });
    }

    struct MyVersion { juce::String id, status, reviewNote, title, updatedAt; };

    void myVersions (const juce::String& creatorSlug, std::function<void (Result, std::vector<MyVersion>)> cb)
    {
        const auto path = "/rest/v1/store_versions?creator_slug=eq." + juce::URL::addEscapeChars (creatorSlug, true)
                        + "&select=id,status,review_note,updated_at,store_songs(title)&order=updated_at.desc";
        run ([this, path] { return supabase ("GET", path, {}, true); },
             [cb] (Result r)
             {
                 std::vector<MyVersion> out;
                 if (r.ok) if (auto* arr = r.body.getArray())
                     for (const auto& v : *arr)
                     {
                         MyVersion mv;
                         mv.id = v.getProperty ("id", "").toString();
                         mv.status = v.getProperty ("status", "").toString();
                         mv.reviewNote = v.getProperty ("review_note", "").toString();
                         mv.updatedAt = v.getProperty ("updated_at", "").toString();
                         mv.title = v.getProperty ("store_songs", {}).getProperty ("title", "").toString();
                         out.push_back (mv);
                     }
                 if (cb) cb (r, out);
             });
    }

private:
    //==========================================================================
    //  HTTP, on a pool thread only.
    //==========================================================================
    struct Raw { int status { 0 }; juce::String text; bool reached { false }; juce::StringPairArray headers; };

    static Raw http (const juce::String& method, const juce::String& url, const juce::String& headerLines,
                     const juce::MemoryBlock* body, int timeoutMs = 20000)
    {
        juce::URL u (url);
        if (body != nullptr) u = u.withPOSTData (*body);
        Raw raw;
        // inAddress always: with inPostData JUCE moves the query string (?grant_type=password,
        // ?key=...&id=...) into the body, and the server never sees it. The body set by
        // withPOSTData is sent either way; the method comes from withHttpRequestCmd.
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withExtraHeaders (headerLines)
                           .withConnectionTimeoutMs (timeoutMs)
                           .withStatusCode (&raw.status)
                           .withResponseHeaders (&raw.headers)
                           .withHttpRequestCmd (method);
        std::unique_ptr<juce::InputStream> in (u.createInputStream (options));
        if (in == nullptr) return raw;
        raw.reached = true;
        raw.text = in->readEntireStreamAsString();
        return raw;
    }

    static Result toResult (const Raw& raw, const char* what)
    {
        if (! raw.reached) return Result::failure (juce::String ("Couldn't reach ") + what + ". Check your connection.", "network_error", 0);
        Result r;
        r.status = raw.status;
        r.body = juce::JSON::parse (raw.text);
        if (raw.status >= 200 && raw.status < 300) { r.ok = true; return r; }
        // the Worker says {error, message}; Supabase says {error_code, msg} (auth) or {code, message} (REST)
        r.code = r.body.getProperty ("error_code", "").toString();
        if (r.code.isEmpty() && r.body.getProperty ("error", "").isString()) r.code = r.body.getProperty ("error", "").toString();
        if (r.code.isEmpty()) r.code = r.body.getProperty ("code", "").toString();
        r.message = r.body.getProperty ("message", "").toString();
        if (r.message.isEmpty()) r.message = r.body.getProperty ("msg", "").toString();
        if (r.message.isEmpty()) r.message = r.body.getProperty ("error_description", "").toString();
        if (r.message.isEmpty()) r.message = friendly (raw.status, r.code);
        return r;
    }

    static juce::String friendly (int status, const juce::String& code)
    {
        if (code == "sign_in" || status == 401) return "Please sign in.";
        if (code == "not_owned")                return "This account doesn't have that song.";
        if (code == "not_yours")                return "That song isn't yours to change any more.";
        if (code == "no_such_version" || status == 404) return "That song isn't in the store any more.";
        if (code == "unavailable" || status == 503) return "The store is not available right now.";
        if (status == 429)                      return "Too many attempts. Please wait a moment.";
        if (status >= 500)                      return "The store is having trouble. Please try again shortly.";
        return "Something went wrong (" + juce::String (status) + ").";
    }

    /** A signed-in call to the Worker. Refreshes the token once on 401. */
    Result worker (const juce::String& method, const juce::String& path, const juce::var& json)
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            auto token = freshToken();
            if (token.isEmpty()) return Result::failure ("Please sign in.", "sign_in", 401);
            juce::String h;
            h << "Accept: application/json\r\nAuthorization: Bearer " << token << "\r\n";
            juce::MemoryBlock body;
            const bool hasBody = ! json.isVoid();
            if (hasBody) { h << "Content-Type: application/json\r\n"; const auto s = juce::JSON::toString (json, true); body.append (s.toRawUTF8(), s.getNumBytesAsUTF8()); }
            auto r = toResult (http (method, juce::String (kSiteUrl) + path, h, hasBody ? &body : nullptr), "the store");
            if (r.status == 401 && attempt == 0 && refreshNow()) continue;
            return r;
        }
        return Result::failure ("Please sign in.", "sign_in", 401);
    }

    /** A call to Supabase (auth or REST). */
    Result supabase (const juce::String& method, const juce::String& path, const juce::var& json, bool signedIn, const juce::String& extraHeaders = {})
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            juce::String h;
            h << "apikey: " << kSupabaseKey << "\r\nAccept: application/json\r\n" << extraHeaders;
            if (signedIn)
            {
                auto token = freshToken();
                if (token.isEmpty()) return Result::failure ("Please sign in.", "sign_in", 401);
                h << "Authorization: Bearer " << token << "\r\n";
            }
            juce::MemoryBlock body;
            const bool hasBody = ! json.isVoid();
            if (hasBody) { h << "Content-Type: application/json\r\n"; const auto s = juce::JSON::toString (json, true); body.append (s.toRawUTF8(), s.getNumBytesAsUTF8()); }
            auto r = toResult (http (method, juce::String (kSupabaseUrl) + path, h, hasBody ? &body : nullptr), "the store");
            if (signedIn && r.status == 401 && attempt == 0 && refreshNow()) continue;
            return r;
        }
        return Result::failure ("Please sign in.", "sign_in", 401);
    }

    template <typename Work, typename Done>
    void run (Work work, Done done)
    {
        juce::WeakReference<Client> safe (this);
        pool.addJob ([safe, work, done]
        {
            if (safe.get() == nullptr) return;
            Result r = work();
            juce::MessageManager::callAsync ([safe, r, done] { if (safe.get() != nullptr) done (r); });
        });
    }

    //==========================================================================
    //  Tokens.
    //==========================================================================
    juce::String freshToken()
    {
        juce::String token;
        bool stale = false;
        {
            const juce::ScopedLock sl (lock);
            token = accessToken;
            stale = token.isNotEmpty() && juce::Time::currentTimeMillis() > expiresAtMs - 60000;
        }
        if (stale && refreshNow()) { const juce::ScopedLock sl (lock); token = accessToken; }
        return token;
    }

    bool refreshNow()
    {
        juce::String rt;
        { const juce::ScopedLock sl (lock); rt = refreshToken; }
        if (rt.isEmpty()) return false;
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty ("refresh_token", rt);
        juce::String h;
        h << "apikey: " << kSupabaseKey << "\r\nAccept: application/json\r\nContent-Type: application/json\r\n";
        const auto s = juce::JSON::toString (juce::var (body.get()), true);
        juce::MemoryBlock mb (s.toRawUTF8(), s.getNumBytesAsUTF8());
        auto r = toResult (http ("POST", juce::String (kSupabaseUrl) + "/auth/v1/token?grant_type=refresh_token", h, &mb), "the store");
        if (! r.ok) { if (r.status == 400 || r.status == 401) { const juce::ScopedLock sl (lock); accessToken.clear(); refreshToken.clear(); } return false; }
        adoptSession (r.body);
        return true;
    }

    void adoptSession (const juce::var& body)   // any thread
    {
        {
            const juce::ScopedLock sl (lock);
            accessToken  = body.getProperty ("access_token", "").toString();
            const auto rt = body.getProperty ("refresh_token", "").toString();
            if (rt.isNotEmpty()) refreshToken = rt;
            expiresAtMs = juce::Time::currentTimeMillis() + (juce::int64) ((int) body.getProperty ("expires_in", 3600)) * 1000;
            const auto user = body.getProperty ("user", {});
            if (user.isObject()) { userEmail = user.getProperty ("email", "").toString(); userIdValue = user.getProperty ("id", "").toString(); }
        }
        saveSession();
    }

    static juce::File sessionFile() { return productpaths::machineState().getChildFile ("store-session.dat"); }

    void saveSession()
    {
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        {
            const juce::ScopedLock sl (lock);
            o->setProperty ("access_token", accessToken);
            o->setProperty ("refresh_token", refreshToken);
            o->setProperty ("expires_at", expiresAtMs);
            o->setProperty ("email", userEmail);
            o->setProperty ("user_id", userIdValue);
        }
        const auto s = juce::JSON::toString (juce::var (o.get()));
        juce::MemoryBlock plain (s.toRawUTF8(), s.getNumBytesAsUTF8());
        const auto sealed = secrets::seal (plain);
        sessionFile().replaceWithData (sealed.getData(), sealed.getSize());
    }

    void loadSession()
    {
        const auto f = sessionFile();
        if (! f.existsAsFile() || f.getSize() > 65536) return;
        juce::MemoryBlock sealed;
        if (! f.loadFileAsData (sealed)) return;
        const auto plain = secrets::open (sealed);
        const auto v = juce::JSON::parse (plain.toString());
        if (! v.isObject()) return;
        const juce::ScopedLock sl (lock);
        accessToken  = v.getProperty ("access_token", "").toString();
        refreshToken = v.getProperty ("refresh_token", "").toString();
        expiresAtMs  = (juce::int64) v.getProperty ("expires_at", 0);
        userEmail    = v.getProperty ("email", "").toString();
        userIdValue  = v.getProperty ("user_id", "").toString();
    }

    //==========================================================================
    //  Install, on a pool thread.
    //==========================================================================
    Result installNow (const juce::String& versionId, const std::function<void (Progress)>& onProgress, std::optional<Installed>& out)
    {
        auto report = [&] (juce::String stage, double f) { if (onProgress) { Progress p { stage, f }; juce::MessageManager::callAsync ([onProgress, p] { onProgress (p); }); } };
        report ("Asking the store for the song", 0.0);

        auto r = worker ("GET", "/api/store/manifest/" + versionId, {});
        if (! r.ok || ! r.body.isObject()) return r.ok ? Result::failure ("The store sent something that isn't a song.", "bad_manifest") : r;
        Manifest m = parseManifest (r.body);
        if (m.versionId != versionId) return Result::failure ("The store answered with a different song.", "bad_manifest");
        if (m.tracks.empty()) return Result::failure (m.isPack() ? "That pack has no loops yet." : "That song has no tracks yet.", "no_tracks");

        const auto previous = readSavedManifestUnverified (versionId);
        const auto folder = versionFolder (versionId);
        folder.createDirectory();
        if (m.isPack()) folder.getChildFile ("loops").createDirectory();

        juce::int64 total = 0, done = 0;
        for (const auto& t : m.tracks) total += juce::jmax ((juce::int64) 1, t.bytes);

        Installed inst;
        inst.manifest = m;
        inst.folder = folder;
        int n = 0;
        for (const auto& t : m.tracks)
        {
            ++n;
            if (cancelRequested.load()) return Result::failure ("Install cancelled.", "cancelled");
            const auto dest = folder.getChildFile (t.fileName());
            bool unchanged = false;
            // already here, the same bytes, and readable on this device (plain from an older build, or sealed here)
            if (previous && dest.existsAsFile() && ezvault::plainSize (dest) == t.bytes && t.etag.isNotEmpty()
                 && (! ezvault::isSealed (dest) || ezvault::opensOnThisDevice (dest)))
                for (const auto& pt : previous->tracks)
                    if (pt.fileKey() == t.fileKey() && pt.etag == t.etag) { unchanged = true; break; }
            if (! unchanged)
            {
                const auto stage = "Downloading " + t.displayName() + " (" + juce::String (n) + " of " + juce::String ((int) m.tracks.size()) + ")";
                report (stage, total > 0 ? (double) done / (double) total : 0.0);
                const juce::int64 base = done;
                auto dr = download (t.url, dest, t.bytes, [&] (juce::int64 got) { report (stage, total > 0 ? (double) (base + got) / (double) total : 0.0); });
                if (dr.code == "expired_link")
                {
                    // the hour passed mid-download: fresh links, carry on
                    auto again = worker ("GET", "/api/store/manifest/" + versionId, {});
                    if (! again.ok) return again;
                    Manifest fresh = parseManifest (again.body);
                    juce::String url;
                    for (const auto& ft : fresh.tracks) if (ft.fileKey() == t.fileKey()) url = ft.url;
                    if (url.isEmpty()) return Result::failure ("The store no longer has " + t.displayName() + ".", "track_missing");
                    dr = download (url, dest, t.bytes, [&] (juce::int64 got) { report (stage, total > 0 ? (double) (base + got) / (double) total : 0.0); });
                }
                if (! dr.ok) return dr;
            }
            // encrypted where it stands: the plain file never outlives the download
            if (! ezvault::sealFile (dest)) return Result::failure ("Couldn't protect " + t.displayName() + " on disk. Check the free space and try again.", "seal_failed");
            inst.files[t.fileKey()] = dest;
            done += juce::jmax ((juce::int64) 1, t.bytes);
        }
        saveManifest (m);
        report (! m.isPack() ? "Building the song" : m.lane == "pads" ? "Adding the pad sound" : (m.lane == "fx" || m.lane == "textures") ? "Adding it to FX" : "Adding the loops to your library", 1.0);
        out = std::move (inst);
        return Result::success();
    }

    /** One track, resumed from a .part file if there is one. Plain GET, no header: the link is signed. */
    Result download (const juce::String& url, const juce::File& dest, juce::int64 expected, const std::function<void (juce::int64)>& onBytes)
    {
        if (expected <= 0 || expected > (juce::int64) 4 * 1024 * 1024 * 1024) return Result::failure ("The store gave an impossible file size.", "bad_size");
        const auto part = dest.getSiblingFile (dest.getFileName() + ".part");
        juce::int64 have = part.existsAsFile() ? part.getSize() : 0;
        if (have >= expected) have = 0;

        juce::String h;
        if (have > 0) h << "Range: bytes=" << have << "-\r\n";
        int status = 0;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withExtraHeaders (h).withConnectionTimeoutMs (20000).withStatusCode (&status);
        std::unique_ptr<juce::InputStream> in (juce::URL (url).createInputStream (options));
        if (in == nullptr) return Result::failure ("Couldn't start the download. Check your connection.", "network_error");
        if (status == 403 || status == 404 || status == 410) return Result::failure ("The download link has expired.", "expired_link", status);
        if (status != 200 && status != 206) return Result::failure ("The store refused the download (" + juce::String (status) + ").", "download_refused", status);

        const bool resuming = (status == 206 && have > 0);
        if (! resuming) { have = 0; part.deleteFile(); }
        std::unique_ptr<juce::FileOutputStream> outStream (part.createOutputStream());
        if (outStream == nullptr) return Result::failure ("Couldn't write to disk. Is there space free?", "disk_error");
        outStream->setPosition (resuming ? have : 0);

        juce::HeapBlock<char> buffer (1 << 16);
        juce::int64 received = have, lastReport = have;
        for (;;)
        {
            if (cancelRequested.load()) { outStream->flush(); return Result::failure ("Install cancelled.", "cancelled"); }
            const int got = in->read (buffer, 1 << 16);
            if (got <= 0) break;
            const int toWrite = (int) juce::jmin ((juce::int64) got, expected - received);   // never past the declared size
            if (toWrite <= 0) break;
            if (! outStream->write (buffer, (size_t) toWrite)) return Result::failure ("Ran out of disk space.", "disk_full");
            received += toWrite;
            if (received - lastReport > (1 << 18)) { lastReport = received; onBytes (received); }
        }
        outStream->flush();
        outStream.reset();
        if (received != expected) return Result::failure ("The download was cut short. Try again to resume it.", "incomplete");
        dest.deleteFile();
        if (! part.moveFileTo (dest)) return Result::failure ("Couldn't finish writing the track to disk.", "move_failed");
        return Result::success();
    }

    //==========================================================================
    //  Publish, on a pool thread.
    //==========================================================================
    Result publishNow (const PublishDraft& d, const Creator& creator, const std::function<void (Progress)>& onProgress, juce::String& versionIdOut)
    {
        auto report = [&] (juce::String stage, double f) { if (onProgress) { Progress p { stage, f }; juce::MessageManager::callAsync ([onProgress, p] { onProgress (p); }); } };
        const auto uid = userId();
        if (uid.isEmpty()) return Result::failure ("Please sign in.", "sign_in", 401);

        // 1. the song (slug -2, -3 on a clash) and the version
        report ("Creating the song", 0.0);
        juce::String songId;
        for (int suffix = 1; suffix <= 9; ++suffix)
        {
            juce::DynamicObject::Ptr s = new juce::DynamicObject();
            s->setProperty ("slug", suffix == 1 ? d.slug : d.slug + "-" + juce::String (suffix));
            s->setProperty ("title", d.title);
            s->setProperty ("writers", d.writers);
            s->setProperty ("created_by", uid);
            auto r = supabase ("POST", "/rest/v1/store_songs", juce::var (s.get()), true, "Prefer: return=representation\r\n");
            if (r.status == 409) continue;
            if (! r.ok) return r;
            const auto row = r.body.isArray() && r.body.size() > 0 ? r.body[0] : r.body;
            songId = row.getProperty ("id", "").toString();
            break;
        }
        if (songId.isEmpty()) return Result::failure ("Couldn't find a free name for the song. Try another title.", "slug_taken");

        juce::DynamicObject::Ptr v = new juce::DynamicObject();
        v->setProperty ("song_id", songId);
        v->setProperty ("creator_slug", creator.slug);
        v->setProperty ("status", "draft");
        v->setProperty ("label", d.label);
        v->setProperty ("is_original", d.label == "Original");
        v->setProperty ("key", d.key);
        v->setProperty ("bpm", d.bpm);
        v->setProperty ("time_sig", d.timeSig);
        v->setProperty ("year", d.year > 0 ? juce::var (d.year) : juce::var());
        v->setProperty ("album", d.album.isNotEmpty() ? juce::var (d.album) : juce::var());
        v->setProperty ("feat", d.feat.isNotEmpty() ? juce::var (d.feat) : juce::var());
        v->setProperty ("youtube", d.youtube.isNotEmpty() ? juce::var (d.youtube) : juce::var());
        v->setProperty ("consent", d.consent.isNotEmpty() ? juce::var (d.consent) : juce::var());
        auto vr = supabase ("POST", "/rest/v1/store_versions", juce::var (v.get()), true, "Prefer: return=representation\r\n");
        if (! vr.ok) return vr;
        const auto vrow = vr.body.isArray() && vr.body.size() > 0 ? vr.body[0] : vr.body;
        const auto versionId = vrow.getProperty ("id", "").toString();
        if (! versionIdLooksValid (versionId)) return Result::failure ("The store didn't give the song an id.", "bad_response");
        versionIdOut = versionId;

        // 2. the tracks, in parts, then the art
        juce::int64 total = 0, done = 0;
        for (const auto& [slot, file] : d.tracks) total += file.getSize();
        if (d.art.existsAsFile()) total += d.art.getSize();
        bool lengthSet = false;
        int n = 0;
        for (const auto& [slot, file] : d.tracks)
        {
            ++n;
            const auto stage = "Uploading " + prettySlot (slot) + " (" + juce::String (n) + " of " + juce::String ((int) d.tracks.size()) + ")";
            report (stage, total > 0 ? (double) done / (double) total : 0.0);
            const juce::int64 base = done;
            auto ur = upload (versionId, slot, file, "audio/wav", d, [&] (juce::int64 got) { report (stage, total > 0 ? (double) (base + got) / (double) total : 0.0); });
            if (! ur.ok) return ur;
            done += file.getSize();
            if (! lengthSet && d.lengthSeconds > 0.0)
            {
                juce::DynamicObject::Ptr p = new juce::DynamicObject();
                p->setProperty ("length_seconds", (int) std::lround (d.lengthSeconds));
                auto pr = supabase ("PATCH", "/rest/v1/store_versions?id=eq." + versionId, juce::var (p.get()), true);
                if (! pr.ok) return pr;
                lengthSet = true;
            }
        }
        if (d.art.existsAsFile())
        {
            report ("Uploading the cover", total > 0 ? (double) done / (double) total : 0.0);
            const auto type = d.art.hasFileExtension ("png") ? "image/png" : "image/jpeg";
            auto ar = upload (versionId, "art", d.art, type, d, [] (juce::int64) {});
            if (! ar.ok) return ar;
        }

        // 3. the sections, exactly as they are on the timeline
        if (! d.sections.empty())
        {
            report ("Sending the sections", 0.97);
            auto del = supabase ("DELETE", "/rest/v1/store_sections?version_id=eq." + versionId, {}, true);
            if (! del.ok && del.status != 404) return del;
            juce::Array<juce::var> rows;
            for (const auto& s : d.sections)
            {
                juce::DynamicObject::Ptr o = new juce::DynamicObject();
                o->setProperty ("version_id", versionId);
                o->setProperty ("position", s.position);
                o->setProperty ("name", s.name);
                o->setProperty ("seconds", s.seconds);
                o->setProperty ("bar", s.bar);
                rows.add (juce::var (o.get()));
            }
            auto sr = supabase ("POST", "/rest/v1/store_sections", juce::var (rows), true);
            if (! sr.ok) return sr;
        }

        // 4. price and submit
        report ("Submitting for review", 0.99);
        juce::DynamicObject::Ptr price = new juce::DynamicObject();
        price->setProperty ("rent_cents", d.rentCents);
        price->setProperty ("buy_cents", d.buyCents);
        auto pr = supabase ("PATCH", "/rest/v1/store_versions?id=eq." + versionId, juce::var (price.get()), true);
        if (! pr.ok) return pr;
        juce::DynamicObject::Ptr sub = new juce::DynamicObject();
        sub->setProperty ("p_version", versionId);
        auto sr = supabase ("POST", "/rest/v1/rpc/submit_version", juce::var (sub.get()), true);
        if (! sr.ok) return sr;
        report ("Submitted", 1.0);
        return Result::success (sr.body);
    }

    Result upload (const juce::String& versionId, const juce::String& slot, const juce::File& file, const juce::String& type,
                   const PublishDraft& d, const std::function<void (juce::int64)>& onBytes)
    {
        juce::DynamicObject::Ptr st = new juce::DynamicObject();
        st->setProperty ("version", versionId);
        st->setProperty ("slot", slot);
        st->setProperty ("type", type);
        auto start = worker ("POST", "/api/store/upload/start", juce::var (st.get()));
        if (! start.ok) return start;
        const auto key = start.body.getProperty ("key", "").toString();
        const auto uploadId = start.body.getProperty ("upload_id", "").toString();
        const juce::int64 partBytes = juce::jmax ((juce::int64) 5 * 1024 * 1024, (juce::int64) start.body.getProperty ("part_bytes", 52428800));
        if (key.isEmpty() || uploadId.isEmpty()) return Result::failure ("The store didn't open an upload.", "bad_response");

        auto abort = [&]
        {
            juce::DynamicObject::Ptr ab = new juce::DynamicObject();
            ab->setProperty ("key", key); ab->setProperty ("upload_id", uploadId);
            worker ("POST", "/api/store/upload/abort", juce::var (ab.get()));
        };

        std::unique_ptr<juce::FileInputStream> in (file.createInputStream());
        if (in == nullptr) { abort(); return Result::failure ("Couldn't read " + file.getFileName() + ".", "read_error"); }
        juce::Array<juce::var> parts;
        juce::int64 sent = 0;
        for (int partNumber = 1; sent < file.getSize(); ++partNumber)
        {
            if (cancelRequested.load()) { abort(); return Result::failure ("Publish cancelled.", "cancelled"); }
            const juce::int64 want = juce::jmin (partBytes, file.getSize() - sent);
            juce::MemoryBlock chunk ((size_t) want);
            if (in->read (chunk.getData(), (int) want) != (int) want) { abort(); return Result::failure ("Couldn't read " + file.getFileName() + ".", "read_error"); }
            Result pr;
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                auto token = freshToken();
                juce::String h;
                h << "Authorization: Bearer " << token << "\r\nContent-Type: application/octet-stream\r\n";
                const auto url = juce::String (kSiteUrl) + "/api/store/upload/part?key=" + juce::URL::addEscapeChars (key, true)
                               + "&id=" + juce::URL::addEscapeChars (uploadId, true) + "&n=" + juce::String (partNumber);
                pr = toResult (http ("PUT", url, h, &chunk, 120000), "the store");
                if (pr.ok) break;
                if (pr.status == 401 && refreshNow()) continue;
                if (pr.status == 403 || pr.status == 404) break;
            }
            if (! pr.ok) { abort(); return pr; }
            juce::DynamicObject::Ptr p = new juce::DynamicObject();
            p->setProperty ("part_number", (int) pr.body.getProperty ("part_number", partNumber));
            p->setProperty ("etag", pr.body.getProperty ("etag", "").toString());
            parts.add (juce::var (p.get()));
            sent += want;
            onBytes (sent);
        }

        juce::DynamicObject::Ptr c = new juce::DynamicObject();
        c->setProperty ("key", key);
        c->setProperty ("upload_id", uploadId);
        c->setProperty ("parts", juce::var (parts));
        if (type == "audio/wav")
        {
            int sr = 0, ch = 0; double dur = 0.0;
            wavInfo (file, sr, ch, dur);
            c->setProperty ("sample_rate", sr);
            c->setProperty ("channels", ch);
            c->setProperty ("duration", dur);
        }
        auto done = worker ("POST", "/api/store/upload/complete", juce::var (c.get()));
        if (! done.ok) { abort(); return done; }
        juce::ignoreUnused (d);
        return done;
    }

    static void wavInfo (const juce::File& f, int& sampleRate, int& channels, double& duration)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        if (r == nullptr) return;
        sampleRate = (int) r->sampleRate;
        channels = (int) r->numChannels;
        duration = r->sampleRate > 0 ? (double) r->lengthInSamples / r->sampleRate : 0.0;
    }

    //==========================================================================
    mutable juce::CriticalSection lock;
    juce::String accessToken, refreshToken, userEmail, userIdValue;
    juce::int64 expiresAtMs { 0 };
    std::atomic<bool> installing { false }, cancelRequested { false };
    std::vector<std::function<void()>> sessionListeners;
    juce::ThreadPool pool;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Client)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Client)
};

/** Windows: performlive:// -> this executable, for the current user, every
    start (so a build run from the repo works, not just the installer's). */
inline void registerUrlSchemeForThisUser()
{
   #if JUCE_WINDOWS
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    const juce::String base = "HKEY_CURRENT_USER\\Software\\Classes\\" + juce::String (kUrlScheme) + "\\";
    juce::WindowsRegistry::setValue (base, "URL:PerformLive");
    juce::WindowsRegistry::setValue (base + "URL Protocol", "");
    juce::WindowsRegistry::setValue (base + "DefaultIcon\\", "\"" + exe + "\",0");
    juce::WindowsRegistry::setValue (base + "shell\\open\\command\\", "\"" + exe + "\" \"%1\"");
   #endif
}

} // namespace ezamano
