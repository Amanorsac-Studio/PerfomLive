// ============================================================================
//  ProductPaths.h -- where PerformLive reads its bundled files from, and the
//  only two places it writes.
//
//  From the studio's File & Data Conventions (doc 04, sections 1.1 and 1.2):
//
//    user content   Documents/Amanorsac Studio/PerformLive/
//                   projects, the library -- what a person would back up.
//                   On iPad this is inside the app's own Documents folder,
//                   which the Files app shows under "On My iPad > PerformLive".
//
//    machine state  %LOCALAPPDATA%/Amanorsac Studio/PerformLive/   (Windows)
//                   ~/Library/Application Support/Amanorsac Studio/PerformLive/
//                                                                (Mac, iPad)
//                   settings, logs -- things nobody would miss if deleted
//
//  Never beside the executable, never under Program Files or inside the app
//  bundle (Build Standard B48/B49). Both folders are created on first use, so
//  a missing folder is never an error.
// ============================================================================
#pragma once

#include <JuceHeader.h>

namespace productpaths
{

inline constexpr const char* kCompany = "Amanorsac Studio";
inline constexpr const char* kProduct = "PerformLive";

/** The owner's private setup (their own multitracks, test sounds, projects)
    lives apart from the app everyone else gets: started with "--private",
    the app keeps everything in "PerformLive Private" folders instead. The
    shipped app never reads them. */
inline bool privateProfile()
{
    static const bool on = juce::JUCEApplicationBase::getCommandLineParameters().contains ("--private");
    return on;
}
inline juce::String productFolderName() { return privateProfile() ? juce::String (kProduct) + " Private" : juce::String (kProduct); }

inline juce::File userContent()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile (kCompany).getChildFile (productFolderName());
    dir.createDirectory();
    return dir;
}

inline juce::File machineState()
{
   #if JUCE_WINDOWS
    auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #elif JUCE_MAC || JUCE_IOS
    // JUCE's userApplicationDataDirectory is ~/Library on Apple platforms; the
    // convention (and Apple's) is the Application Support folder inside it.
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("Application Support");
   #else
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    auto dir = base.getChildFile (kCompany).getChildFile (productFolderName());
    dir.createDirectory();
    return dir;
}

/** The read-only folder the installed fonts/, art/ and logo.png live in.
    Windows: beside PerformLive.exe. Mac: PerformLive.app/Contents/Resources,
    because a signed bundle may only hold code in Contents/MacOS. iPad: the
    top of the (flat) app bundle. Callers still fall back to the working
    directory, which is what a development run from the repo uses. */
inline juce::File bundledResources()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::currentApplicationFile)
               .getChildFile ("Contents").getChildFile ("Resources");
   #elif JUCE_IOS
    // Flat bundle; if a build tool nests them under Resources/ after all,
    // use that instead of failing to find the fonts.
    const auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    const auto nested = app.getChildFile ("Resources");
    return nested.getChildFile ("fonts").isDirectory() ? nested : app;
   #else
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
   #endif
}

/** A bundled file's bytes. Android has no folder beside the app -- its
    fonts and art are compiled into the app (BinaryData, by the Projucer
    project) -- so every platform asks here first; elsewhere the embedded
    table simply doesn't have the file and the folders above are read. */
inline bool embeddedResource (const char* filename, juce::MemoryBlock& out)
{
   #if defined (JUCE_ANDROID) && JUCE_ANDROID
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == filename)
        {
            int size = 0;
            if (const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
            {
                out.replaceAll (data, (size_t) size);
                return true;
            }
        }
   #else
    juce::ignoreUnused (filename, out);
   #endif
    return false;
}

/** iPhone/iPad: every app update moves the app's own folder, so a full path an
    earlier build saved points nowhere. Maps it onto this build's folder; any
    other path comes back unchanged. (ezlibrary::relocatedIfAppMoved is the same
    rule for the library, which does not include this header.) */
inline juce::File relocatedIfAppMoved (const juce::File& f)
{
   #if JUCE_IOS
    const auto p = f.getFullPathName();
    if (p.isEmpty() || f.exists()) return f;
    const auto home = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getParentDirectory();
    for (const char* marker : { "/Documents/", "/Library/", "/tmp/" })
    {
        const int i = p.indexOf (marker);
        if (i < 0) continue;
        const auto moved = home.getChildFile (p.substring (i + 1));
        if (moved.isAChildOf (home) && moved.exists()) return moved;
    }
   #endif
    return f;
}

} // namespace productpaths
