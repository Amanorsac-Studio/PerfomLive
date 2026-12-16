// ============================================================================
//  SongsLibrary.h -- the owner's own multitracks, as songs.
//
//  Owner: "I have some multitracks in F:\Stems. I want all the songs in my
//  PerformLive browser, play them (the full multitrack), put them on the
//  PERFORM page, and when I do sections it should remember them."
//
//  A songs folder holds one folder per song, named the way the multitrack
//  sellers name them:  "Title-Album-Key-72.00bpm". The stems are WAVs in
//  the folder or in a MultiTracks/ sub-folder, with a Click Track and a
//  Guide among them, and an Album.jpg cover. Folders that hold only .zip
//  or .rar archives are listed as "not unpacked" and can't play.
//
//  Scanning runs on a worker and never decodes audio: it reads names. The
//  index is kept as JSON in the app's machine-state folder so the browser
//  opens instantly next time; Rescan rebuilds it.
//
//  Song memory (what the performer did to a song -- its sections, tempo
//  override, time signature) is saved per song folder in the same place,
//  so the same song loaded into any project, any day, comes back the way
//  it was last arranged. The project file still saves its own copy; the
//  memory is what carries it across projects.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <vector>
#include <map>
#include <functional>
#include <optional>
#include "StoreVault.h"      // ezvault::readerFor: sealed store files read like any other
#include "ProductPaths.h"

namespace ezsongs
{

struct Song
{
    juce::File   folder;            // the song's own folder (the key for memory)
    juce::String title, album, key;
    double       bpm { 0.0 };
    std::vector<juce::File> stems;  // music stems, no click/guide, sorted by name
    juce::File   clickFile, guideFile, cover;
    bool         archived { false };// only .zip/.rar inside: not playable until unpacked
    juce::String source { "mine" };  // "mine" (a folder of the owner's) or "store" (installed from the Amanorsac Store)
    juce::String versionId;          // store songs: the version the store knows it by
    juce::String badge;              // store songs: "BOUGHT", "RENTAL - 9 DAYS", "RENTAL ENDED"
    juce::int64  folderTimeMs { 0 };

    juce::String display() const { return title.isNotEmpty() ? title : folder.getFileName(); }
    int stemCount() const { return (int) stems.size() + (clickFile.existsAsFile() ? 1 : 0) + (guideFile.existsAsFile() ? 1 : 0); }
    juce::String details() const
    {
        juce::StringArray bits;
        if (key.isNotEmpty()) bits.add (key);
        if (bpm > 0.0) bits.add (juce::String (bpm, bpm == std::floor (bpm) ? 0 : 1) + " BPM");
        if (archived) bits.add ("not unpacked");
        else bits.add (juce::String (stemCount()) + (stemCount() == 1 ? " track" : " tracks"));
        return bits.joinIntoString (juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")));
    }
};

/** "Available-Graves Into Gardens-F-80.00bpm" -> title, album, key, bpm.
    Shorter names ("Greatly To Be Praised-A-85.00bpm") still give the bpm
    and key; anything without the bpm tail is just a title. */
inline void parseFolderName (const juce::String& name, juce::String& title, juce::String& album, juce::String& key, double& bpm)
{
    title = name; album.clear(); key.clear(); bpm = 0.0;
    auto parts = juce::StringArray::fromTokens (name, "-", "");
    parts.trim();
    if (parts.size() >= 2 && parts[parts.size() - 1].endsWithIgnoreCase ("bpm"))
    {
        bpm = parts[parts.size() - 1].dropLastCharacters (3).trim().getDoubleValue();
        parts.remove (parts.size() - 1);
        static const juce::StringArray keys { "A", "Ab", "B", "Bb", "C", "C#", "D", "Db", "E", "Eb", "F", "F#", "G", "Gb",
                                              "Am", "Abm", "Bm", "Bbm", "Cm", "C#m", "Dm", "Dbm", "Em", "Ebm", "Fm", "F#m", "Gm", "Gbm" };
        if (parts.size() >= 2 && keys.contains (parts[parts.size() - 1])) { key = parts[parts.size() - 1]; parts.remove (parts.size() - 1); }
        title = parts[0];
        if (parts.size() >= 2) album = parts[1];
    }
}

inline bool isJunk (const juce::File& f)
{
    const auto n = f.getFileName();
    return n.startsWith ("._") || n == ".DS_Store" || n.endsWithIgnoreCase (".asd") || f.isHidden();
}

inline bool isAudio (const juce::File& f) { return ! isJunk (f) && f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }

inline bool nameSaysClick (const juce::String& n) { const auto l = n.toLowerCase(); return l.contains ("click") || l == "cl" || l.startsWith ("clk"); }
inline bool nameSaysGuide (const juce::String& n) { const auto l = n.toLowerCase(); return l.contains ("guide") || l.contains ("cue") || l.contains ("gd"); }

/** One folder -> a Song, or nullopt when there is nothing musical in it. */
inline std::optional<Song> readSongFolder (const juce::File& folder)
{
    if (! folder.isDirectory() || isJunk (folder)) return std::nullopt;
    Song s;
    s.folder = folder;
    s.folderTimeMs = folder.getLastModificationTime().toMilliseconds();
    parseFolderName (folder.getFileName(), s.title, s.album, s.key, s.bpm);

    // stems: the MultiTracks sub-folder when there is one, else the folder itself
    juce::File stemsDir = folder.getChildFile ("MultiTracks");
    if (! stemsDir.isDirectory()) stemsDir = folder;
    juce::Array<juce::File> files;
    stemsDir.findChildFiles (files, juce::File::findFiles, false);
    for (const auto& f : files)
    {
        if (! isAudio (f)) continue;
        const auto n = f.getFileNameWithoutExtension();
        if (nameSaysClick (n) && s.clickFile == juce::File()) s.clickFile = f;
        else if (nameSaysGuide (n) && s.guideFile == juce::File()) s.guideFile = f;
        else s.stems.push_back (f);
    }
    std::sort (s.stems.begin(), s.stems.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });

    for (const char* c : { "Album.jpg", "album.jpg", "Cover.jpg", "cover.jpg", "Album.png", "cover.png", "folder.jpg" })
        if (folder.getChildFile (c).existsAsFile()) { s.cover = folder.getChildFile (c); break; }

    if (s.stems.empty() && s.clickFile == juce::File())
    {
        juce::Array<juce::File> archives;
        folder.findChildFiles (archives, juce::File::findFiles, false, "*.zip;*.rar;*.7z");
        if (archives.isEmpty()) return std::nullopt;
        s.archived = true;
    }
    return s;
}

/** Worker: every song folder under root. An artist folder (archives only)
    is listed once, as "not unpacked", so the owner knows it is there. */
inline std::vector<Song> scanSongsFolder (const juce::File& root, const std::function<bool()>& cancelled = {})
{
    std::vector<Song> songs;
    if (! root.isDirectory()) return songs;
    juce::Array<juce::File> folders;
    root.findChildFiles (folders, juce::File::findDirectories, false);
    folders.sort();
    for (const auto& f : folders)
    {
        if (cancelled && cancelled()) break;
        if (auto s = readSongFolder (f)) { songs.push_back (*s); continue; }
        // an artist folder holding song folders one level down
        juce::Array<juce::File> inner;
        f.findChildFiles (inner, juce::File::findDirectories, false);
        for (const auto& g : inner)
            if (auto s = readSongFolder (g)) { if (s->album.isEmpty()) s->album = f.getFileName(); songs.push_back (*s); }
    }
    return songs;
}

//==============================================================================
//  The index on disk, so the browser is instant on the next launch.
//==============================================================================
inline juce::File songsStateDir() { auto d = productpaths::machineState().getChildFile ("Songs"); d.createDirectory(); return d; }
inline juce::File indexFile() { return songsStateDir().getChildFile ("index.json"); }

inline juce::var songToVar (const Song& s)
{
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    o->setProperty ("folder", s.folder.getFullPathName());
    o->setProperty ("title", s.title); o->setProperty ("album", s.album); o->setProperty ("key", s.key); o->setProperty ("bpm", s.bpm);
    juce::Array<juce::var> stems; for (const auto& f : s.stems) stems.add (f.getFullPathName());
    o->setProperty ("stems", stems);
    o->setProperty ("click", s.clickFile.getFullPathName()); o->setProperty ("guide", s.guideFile.getFullPathName());
    o->setProperty ("cover", s.cover.getFullPathName()); o->setProperty ("archived", s.archived); o->setProperty ("folderTime", s.folderTimeMs);
    o->setProperty ("source", s.source);
    return juce::var (o.get());
}

inline Song songFromVar (const juce::var& v)
{
    Song s;
    s.folder = productpaths::relocatedIfAppMoved (juce::File (v.getProperty ("folder", "").toString()));
    s.title = v.getProperty ("title", "").toString(); s.album = v.getProperty ("album", "").toString();
    s.key = v.getProperty ("key", "").toString(); s.bpm = (double) v.getProperty ("bpm", 0.0);
    if (auto* arr = v.getProperty ("stems", {}).getArray()) for (const auto& f : *arr) s.stems.push_back (productpaths::relocatedIfAppMoved (juce::File (f.toString())));
    const auto click = v.getProperty ("click", "").toString(), guide = v.getProperty ("guide", "").toString(), cover = v.getProperty ("cover", "").toString();
    if (click.isNotEmpty()) s.clickFile = productpaths::relocatedIfAppMoved (juce::File (click));
    if (guide.isNotEmpty()) s.guideFile = productpaths::relocatedIfAppMoved (juce::File (guide));
    if (cover.isNotEmpty()) s.cover = productpaths::relocatedIfAppMoved (juce::File (cover));
    s.archived = (bool) v.getProperty ("archived", false);
    s.source = v.getProperty ("source", "mine").toString();
    s.folderTimeMs = (juce::int64) v.getProperty ("folderTime", 0);
    return s;
}

/** Every song under every root. */
inline std::vector<Song> scanSongsFolders (const juce::StringArray& roots, const std::function<bool()>& cancelled = {})
{
    std::vector<Song> all;
    for (const auto& r : roots)
    {
        auto found = scanSongsFolder (juce::File (r), cancelled);
        all.insert (all.end(), found.begin(), found.end());
    }
    return all;
}

inline void saveIndex (const juce::StringArray& roots, const std::vector<Song>& songs)
{
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    juce::Array<juce::var> rv; for (const auto& r : roots) rv.add (r);
    o->setProperty ("roots", rv);
    juce::Array<juce::var> arr; for (const auto& s : songs) arr.add (songToVar (s));
    o->setProperty ("songs", arr);
    indexFile().replaceWithText (juce::JSON::toString (juce::var (o.get())));
}

inline std::vector<Song> loadIndex (juce::StringArray& rootsOut)
{
    std::vector<Song> songs;
    rootsOut.clear();
    const auto f = indexFile();
    if (! f.existsAsFile() || f.getSize() > 50 * 1024 * 1024) return songs;
    const auto v = juce::JSON::parse (f.loadFileAsString());
    if (auto* arr = v.getProperty ("roots", {}).getArray()) for (const auto& r : *arr) rootsOut.add (r.toString());
    if (auto* arr = v.getProperty ("songs", {}).getArray()) for (const auto& sv : *arr) songs.push_back (songFromVar (sv));
    return songs;
}

//==============================================================================
//  Song memory: one JSON file per song folder.
//==============================================================================
inline juce::File memoryFileFor (const juce::File& songFolder)
{
    auto d = songsStateDir().getChildFile ("memory"); d.createDirectory();
    return d.getChildFile (juce::SHA256 (songFolder.getFullPathName().toUTF8()).toHexString().substring (0, 32) + ".json");
}

inline bool saveMemory (const juce::File& songFolder, const juce::var& memory)
{
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    o->setProperty ("folder", songFolder.getFullPathName());
    o->setProperty ("savedAt", juce::Time::getCurrentTime().toISO8601 (true));
    o->setProperty ("memory", memory);
    return memoryFileFor (songFolder).replaceWithText (juce::JSON::toString (juce::var (o.get())));
}

inline juce::var loadMemory (const juce::File& songFolder)
{
    const auto f = memoryFileFor (songFolder);
    if (! f.existsAsFile() || f.getSize() > 4 * 1024 * 1024) return {};
    const auto v = juce::JSON::parse (f.loadFileAsString());
    if (juce::File (v.getProperty ("folder", "").toString()) != songFolder) return {};   // a hash clash: not ours
    return v.getProperty ("memory", {});
}

//==============================================================================
//  Combining stems. Owner: "combine similar stems in one deck -- guitars,
//  aux keys, etc." A multitrack from the sellers has 12-25 stems (EG 1-7,
//  AG 1-3, Keys 1-6, BGVS, Choir, Tenor, Alto ...); a row has eight decks.
//  Stems of a kind are summed into one WAV, written once beside the stems
//  (in "PerformLive Mixes"), and that mix goes on the deck. The originals
//  are never touched; a mix is rebuilt only when its sources change.
//==============================================================================
inline juce::String stemGroup (const juce::String& stemName)
{
    const auto n = stemName.toLowerCase().trim();
    auto has = [&n] (const char* w) { return n.contains (w); };
    auto starts = [&n] (const char* w) { return n.startsWith (w); };
    if (has ("click") || has ("guide") || has ("cue") || has ("count"))                         return "Click";
    if (starts ("aux drum") || has ("aux drum"))                                                 return "Drums";
    if (has ("drum") || has ("kick") || has ("snare") || has ("hat") || has ("toms") || has ("cymbal")) return "Drums";
    if (has ("perc") || has ("tamb") || has ("shaker") || has ("clap") || has ("cong") || has ("bongo") || has ("djembe") || has ("cajon")) return "Perc";
    if (has ("bass") || has ("808"))                                                             return "Bass";
    if (starts ("eg") || starts ("ag") || has ("gtr") || has ("guitar") || has ("ag group") || has ("eg group")) return "Guitars";
    if (has ("piano") || has ("rhodes") || has ("wurli"))                                        return "Piano";
    if (has ("key") || has ("organ") || has ("clav"))                                            return "Keys";
    if (has ("pad") || has ("atmos") || has ("ambien") || has ("drone") || has ("swell"))        return "Pads";
    if (has ("bgv") || has ("choir") || has ("vox") || has ("vocal") || has ("tenor") || has ("alto") || has ("soprano") || has ("baritone") || has ("ooh") || has ("harmon")) return "Vocals";
    if (has ("string") || has ("cello") || has ("violin") || has ("orch") || has ("brass") || has ("horn") || has ("trumpet") || has ("sax")) return "Orchestra";
    if (has ("synth") || has ("arp") || has ("lead") || has ("fx") || has ("loop") || has ("bell") || has ("dulcimer") || has ("group")) return "Synth & FX";
    return "Other";
}

/** The order the groups take on a row's decks (drums first), and what folds
    into what when there are still more than `maxDecks`. */
inline const juce::StringArray& groupOrder()
{
    static const juce::StringArray g { "Drums", "Perc", "Bass", "Keys", "Piano", "Guitars", "Synth & FX", "Pads", "Vocals", "Orchestra", "Other" };
    return g;
}
inline juce::String foldGroup (const juce::String& g)
{
    if (g == "Perc") return "Drums";
    if (g == "Piano") return "Keys";
    if (g == "Orchestra" || g == "Other") return "Synth & FX";
    if (g == "Pads") return "Synth & FX";
    return g;
}

struct StemGroup { juce::String name; std::vector<juce::File> files; };

/** Stems -> at most maxDecks groups. A group with one file keeps that file. */
inline std::vector<StemGroup> groupStems (const std::vector<juce::File>& stems, int maxDecks)
{
    std::map<juce::String, std::vector<juce::File>> byGroup;
    for (const auto& f : stems) byGroup[stemGroup (f.getFileNameWithoutExtension())].push_back (f);
    // fold until it fits
    for (int pass = 0; pass < 3 && (int) byGroup.size() > maxDecks; ++pass)
        for (auto it = byGroup.begin(); it != byGroup.end() && (int) byGroup.size() > maxDecks;)
        {
            const auto into = foldGroup (it->first);
            if (into == it->first) { ++it; continue; }
            auto& dst = byGroup[into];
            dst.insert (dst.end(), it->second.begin(), it->second.end());
            it = byGroup.erase (it);
        }
    std::vector<StemGroup> out;
    for (const auto& name : groupOrder())
        if (auto f = byGroup.find (name); f != byGroup.end()) { out.push_back ({ name, f->second }); byGroup.erase (f); }
    for (auto& [name, files] : byGroup) out.push_back ({ name, files });
    if ((int) out.size() > maxDecks) out.resize ((size_t) maxDecks);   // whatever still doesn't fit is left off
    for (auto& g : out) std::sort (g.files.begin(), g.files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return out;
}

inline juce::File mixesFolderFor (const Song& song)
{
    auto base = song.stems.empty() ? song.folder : song.stems.front().getParentDirectory();
    return base.getChildFile ("PerformLive Mixes");
}

/** Worker: sums a group's stems into one 32-bit float WAV at the stems' own
    rate, unless an up-to-date mix is already there. Returns the mix file,
    or the single source when the group has one. */
inline juce::File renderGroupMix (const Song& song, const StemGroup& group, juce::AudioFormatManager& fm,
                                  const std::function<void (const juce::String&)>& progress = {})
{
    if (group.files.size() == 1) return group.files.front();
    const auto dir = mixesFolderFor (song);
    dir.createDirectory();
    const auto out = dir.getChildFile (group.name + ".wav");
    juce::int64 newest = 0;
    for (const auto& f : group.files) newest = juce::jmax (newest, f.getLastModificationTime().toMilliseconds());
    if (out.existsAsFile() && out.getLastModificationTime().toMilliseconds() >= newest && out.getSize() > 1000) return out;

    if (progress) progress ("Combining " + group.name + " (" + juce::String ((int) group.files.size()) + " stems)");
    std::vector<float> left, right;
    double rate = 0.0;
    for (const auto& f : group.files)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (ezvault::readerFor (fm, f).release());
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 200'000'000) continue;
        if (rate <= 0.0) rate = reader->sampleRate;
        if (std::abs (reader->sampleRate - rate) > 1.0) continue;
        const int len = (int) reader->lengthInSamples;
        const bool stereo = reader->numChannels > 1;
        juce::AudioBuffer<float> buf (stereo ? 2 : 1, len);
        reader->read (&buf, 0, len, 0, true, stereo);
        if ((int) left.size() < len) { left.resize ((size_t) len, 0.0f); right.resize ((size_t) len, 0.0f); }
        const float* l = buf.getReadPointer (0);
        const float* r = buf.getReadPointer (stereo ? 1 : 0);
        for (int i = 0; i < len; ++i) { left[(size_t) i] += l[i]; right[(size_t) i] += r[i]; }
    }
    if (left.empty() || rate <= 0.0) return group.files.front();
    float peak = 0.0f;
    for (float v : left) peak = juce::jmax (peak, std::abs (v));
    for (float v : right) peak = juce::jmax (peak, std::abs (v));
    if (peak > 0.98f) { const float g = 0.98f / peak; for (auto& v : left) v *= g; for (auto& v : right) v *= g; }

    juce::WavAudioFormat wav;
    out.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (out.createOutputStream());
    if (stream == nullptr) return group.files.front();
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2, 32, {}, 0));
    if (writer == nullptr) return group.files.front();
    stream.release();
    float* chans[2] { left.data(), right.data() };
    juce::AudioBuffer<float> mix (chans, 2, (int) left.size());
    writer->writeFromAudioSampleBuffer (mix, 0, mix.getNumSamples());
    writer.reset();
    // a mix of protected stems is protected too
    for (const auto& f : group.files)
        if (ezvault::isSealed (f)) { ezvault::sealFile (out); break; }
    return out.existsAsFile() ? out : group.files.front();
}

/** The song folder a stem file belongs to, or an invalid File: the child of
    `root` that contains it (the stem may sit in a MultiTracks/ sub-folder). */
inline juce::File songFolderOf (const juce::File& root, const juce::File& stem)
{
    if (root == juce::File() || stem == juce::File() || ! stem.isAChildOf (root)) return {};
    auto f = stem.getParentDirectory();
    if (f.getFileName().equalsIgnoreCase ("MultiTracks")) f = f.getParentDirectory();   // the stems sit one level down
    return f != root && f.isAChildOf (root) ? f : juce::File();
}

} // namespace ezsongs
