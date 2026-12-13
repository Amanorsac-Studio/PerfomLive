// ============================================================================
//  StoreVault.h -- what keeps a bought pack from being copied or forged.
//
//  Owner (Nov 2026): "tighten app security and files security of the loops
//  that will be available in the app... people are hacking apps now easily."
//
//  Three things live here:
//
//    sealed audio     Every track the store delivers is encrypted on disk
//                     (ChaCha20) with a key only this device's user has. The
//                     app decrypts while it reads; nothing plain is written.
//                     Copy the folder to another computer, or another user
//                     account, and the files are noise.
//    signed licences  The saved manifest (who owns what, until when) carries
//                     a keyed signature. Edit the file -- a rental's end date,
//                     "rent" to "buy" -- and the app no longer accepts it; the
//                     pack has to come from the store again, which checks the
//                     account.
//    a trusted clock  The latest time the app has seen is kept. Setting the
//                     computer's clock back does not bring a rental back.
//
//  The device secret behind all three is held by the operating system:
//  DPAPI on Windows (tied to the Windows user), the Keychain on Mac / iPhone /
//  iPad, the app's private storage on Android.
//
//  What this does not do: nothing on a customer's own machine can stop someone
//  recording the sound as it plays. This stops copying files and editing
//  licences, which is how packs actually leak.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <cstring>

#include "ProductPaths.h"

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
#elif JUCE_MAC || JUCE_IOS
 // Apple's MacTypes.h has its own Point and Component, which clash with JUCE's
 // once JuceHeader.h has opened the juce namespace. JUCE renames them the same way.
 #define Point CarbonDummyPointName
 #define Component CarbonDummyCompName
 #include <CoreFoundation/CoreFoundation.h>
 #include <Security/Security.h>
 #undef Point
 #undef Component
#endif

namespace ezvault
{

using Bytes32 = std::array<juce::uint8, 32>;

//==============================================================================
//  ChaCha20 (RFC 8439): a stream cipher that can start at any byte, which is
//  what lets an audio reader seek inside a sealed file.
//==============================================================================
struct ChaCha20
{
    juce::uint32 key[8] {}, nonce[3] {};

    ChaCha20 (const juce::uint8* key32, const juce::uint8* nonce12)
    {
        for (int i = 0; i < 8; ++i) key[i] = juce::ByteOrder::littleEndianInt (key32 + i * 4);
        for (int i = 0; i < 3; ++i) nonce[i] = juce::ByteOrder::littleEndianInt (nonce12 + i * 4);
    }

    static juce::uint32 rotl (juce::uint32 v, int n) { return (v << n) | (v >> (32 - n)); }
    static void quarter (juce::uint32* x, int a, int b, int c, int d)
    {
        x[a] += x[b]; x[d] ^= x[a]; x[d] = rotl (x[d], 16);
        x[c] += x[d]; x[b] ^= x[c]; x[b] = rotl (x[b], 12);
        x[a] += x[b]; x[d] ^= x[a]; x[d] = rotl (x[d], 8);
        x[c] += x[d]; x[b] ^= x[c]; x[b] = rotl (x[b], 7);
    }

    void block (juce::uint32 counter, juce::uint8 out[64]) const
    {
        juce::uint32 s[16] = { 0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
                               key[0], key[1], key[2], key[3], key[4], key[5], key[6], key[7],
                               counter, nonce[0], nonce[1], nonce[2] };
        juce::uint32 x[16];
        std::memcpy (x, s, sizeof (x));
        for (int i = 0; i < 10; ++i)
        {
            quarter (x, 0, 4, 8, 12); quarter (x, 1, 5, 9, 13); quarter (x, 2, 6, 10, 14); quarter (x, 3, 7, 11, 15);
            quarter (x, 0, 5, 10, 15); quarter (x, 1, 6, 11, 12); quarter (x, 2, 7, 8, 13); quarter (x, 3, 4, 9, 14);
        }
        for (int i = 0; i < 16; ++i)
        {
            const juce::uint32 v = x[i] + s[i];
            out[i * 4] = (juce::uint8) v; out[i * 4 + 1] = (juce::uint8) (v >> 8);
            out[i * 4 + 2] = (juce::uint8) (v >> 16); out[i * 4 + 3] = (juce::uint8) (v >> 24);
        }
    }

    /** XORs the key stream into data, as if data began at byte `position` of
        the stream. firstCounter is 0 for files (1 in the RFC's test vector). */
    void apply (juce::int64 position, juce::uint8* data, size_t numBytes, juce::uint32 firstCounter = 0) const
    {
        juce::uint8 ks[64];
        while (numBytes > 0)
        {
            const auto blockIndex = (juce::uint32) (position / 64);
            const int offset = (int) (position % 64);
            block (firstCounter + blockIndex, ks);
            const size_t n = juce::jmin (numBytes, (size_t) (64 - offset));
            for (size_t i = 0; i < n; ++i) data[i] ^= ks[offset + (int) i];
            data += n; numBytes -= n; position += (juce::int64) n;
        }
    }
};

inline Bytes32 sha256 (const void* data, size_t size)
{
    const auto raw = juce::SHA256 (data, size).getRawData();
    Bytes32 out {};
    std::memcpy (out.data(), raw.getData(), juce::jmin ((size_t) 32, raw.getSize()));
    return out;
}

/** HMAC-SHA256. */
inline Bytes32 hmac (const Bytes32& key, const void* data, size_t size)
{
    juce::uint8 ipad[64], opad[64];
    for (int i = 0; i < 64; ++i) { const juce::uint8 k = i < 32 ? key[(size_t) i] : (juce::uint8) 0; ipad[i] = k ^ 0x36; opad[i] = k ^ 0x5c; }
    juce::MemoryBlock inner (ipad, 64);
    inner.append (data, size);
    const auto innerHash = sha256 (inner.getData(), inner.getSize());
    juce::MemoryBlock outer (opad, 64);
    outer.append (innerHash.data(), 32);
    return sha256 (outer.getData(), outer.getSize());
}

inline bool sameBytes (const juce::uint8* a, const juce::uint8* b, size_t n)   // no early exit
{
    juce::uint8 diff = 0;
    for (size_t i = 0; i < n; ++i) diff |= (juce::uint8) (a[i] ^ b[i]);
    return diff == 0;
}

inline void randomBytes (juce::uint8* out, size_t n)
{
   #if JUCE_WINDOWS
    HCRYPTPROV prov = 0;
    if (CryptAcquireContextW (&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
    {
        const BOOL ok = CryptGenRandom (prov, (DWORD) n, out);
        CryptReleaseContext (prov, 0);
        if (ok) return;
    }
   #elif JUCE_MAC || JUCE_IOS
    if (SecRandomCopyBytes (kSecRandomDefault, n, out) == errSecSuccess) return;
   #else
    {
        juce::FileInputStream urandom (juce::File ("/dev/urandom"));
        if (urandom.openedOk() && urandom.read (out, (int) n) == (int) n) return;
    }
   #endif
    juce::Random r;   // last resort; the paths above are the ones that run
    r.setSeedRandomly();
    for (size_t i = 0; i < n; ++i) out[i] = (juce::uint8) r.nextInt (256);
}

//==============================================================================
//  Sealing a small secret with the operating system's own protection.
//==============================================================================
namespace os
{
   #if JUCE_WINDOWS
    inline juce::MemoryBlock dpapi (const juce::MemoryBlock& input, bool protect)
    {
        if (input.getSize() == 0) return {};
        static const char* entropyText = "PerformLive/amanorsac-store/v1";
        DATA_BLOB in {}; in.pbData = (BYTE*) input.getData(); in.cbData = (DWORD) input.getSize();
        DATA_BLOB entropy {}; entropy.pbData = (BYTE*) entropyText; entropy.cbData = (DWORD) std::strlen (entropyText);
        DATA_BLOB out {};
        const BOOL ok = protect ? CryptProtectData (&in, L"PerformLive", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                                : CryptUnprotectData (&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
        if (! ok) return {};
        juce::MemoryBlock result (out.pbData, out.cbData);
        juce::zeromem (out.pbData, out.cbData);
        LocalFree (out.pbData);
        return result;
    }
    inline juce::MemoryBlock seal (const juce::MemoryBlock& plain)  { return dpapi (plain, true); }
    inline juce::MemoryBlock open (const juce::MemoryBlock& sealed) { return dpapi (sealed, false); }
   #else
    //  Mac / iPhone / iPad: a 32-byte master key in the Keychain (this device
    //  only, never synced). Android: the same key in the app's private
    //  storage, which other apps cannot read. Blobs are encrypted and signed
    //  with it.
    inline juce::File masterKeyFile() { return productpaths::machineState().getChildFile (".vault-key"); }

   #if JUCE_MAC || JUCE_IOS
    inline CFDictionaryRef keychainQuery (CFDataRef valueOrNull, bool wantData)
    {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable (kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue (d, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue (d, kSecAttrService, CFSTR ("com.amanorsac.performlive.vault"));
        CFDictionarySetValue (d, kSecAttrAccount, CFSTR ("master-key"));
        if (valueOrNull != nullptr)
        {
            CFDictionarySetValue (d, kSecValueData, valueOrNull);
            CFDictionarySetValue (d, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly);
        }
        if (wantData)
        {
            CFDictionarySetValue (d, kSecReturnData, kCFBooleanTrue);
            CFDictionarySetValue (d, kSecMatchLimit, kSecMatchLimitOne);
        }
        return d;
    }
    inline bool keychainRead (Bytes32& out)
    {
        CFDictionaryRef q = keychainQuery (nullptr, true);
        CFTypeRef found = nullptr;
        const OSStatus s = SecItemCopyMatching (q, &found);
        CFRelease (q);
        bool ok = false;
        if (s == errSecSuccess && found != nullptr && CFGetTypeID (found) == CFDataGetTypeID() && CFDataGetLength ((CFDataRef) found) == 32)
        {
            std::memcpy (out.data(), CFDataGetBytePtr ((CFDataRef) found), 32);
            ok = true;
        }
        if (found != nullptr) CFRelease (found);
        return ok;
    }
    inline bool keychainWrite (const Bytes32& key)
    {
        CFDataRef data = CFDataCreate (kCFAllocatorDefault, key.data(), 32);
        CFDictionaryRef add = keychainQuery (data, false);
        const OSStatus s = SecItemAdd (add, nullptr);
        CFRelease (add);
        CFRelease (data);
        return s == errSecSuccess;
    }
   #endif

    inline bool masterKey (Bytes32& key)
    {
       #if JUCE_MAC || JUCE_IOS
        if (keychainRead (key)) return true;
       #endif
        const auto f = masterKeyFile();
        juce::MemoryBlock saved;
        if (f.existsAsFile() && f.loadFileAsData (saved) && saved.getSize() == 32) { std::memcpy (key.data(), saved.getData(), 32); return true; }
        randomBytes (key.data(), 32);
       #if JUCE_MAC || JUCE_IOS
        if (keychainWrite (key)) return true;
       #endif
        f.getParentDirectory().createDirectory();   // Android (private to the app), or a Keychain that refused
        return f.replaceWithData (key.data(), 32);
    }

    inline juce::MemoryBlock seal (const juce::MemoryBlock& plain)
    {
        Bytes32 key {};
        if (plain.getSize() == 0 || ! masterKey (key)) return {};
        juce::MemoryBlock out ("PLV1", 4);
        juce::uint8 nonce[12];
        randomBytes (nonce, 12);
        out.append (nonce, 12);
        juce::MemoryBlock body (plain);
        ChaCha20 (key.data(), nonce).apply (0, (juce::uint8*) body.getData(), body.getSize());
        out.append (body.getData(), body.getSize());
        const auto mac = hmac (key, out.getData(), out.getSize());
        out.append (mac.data(), 32);
        return out;
    }
    inline juce::MemoryBlock open (const juce::MemoryBlock& sealed)
    {
        Bytes32 key {};
        if (sealed.getSize() < 4 + 12 + 32 || std::memcmp (sealed.getData(), "PLV1", 4) != 0 || ! masterKey (key)) return {};
        const auto* p = (const juce::uint8*) sealed.getData();
        const size_t signedSize = sealed.getSize() - 32;
        const auto mac = hmac (key, p, signedSize);
        if (! sameBytes (mac.data(), p + signedSize, 32)) return {};
        juce::MemoryBlock body (p + 16, signedSize - 16);
        ChaCha20 (key.data(), p + 4).apply (0, (juce::uint8*) body.getData(), body.getSize());
        return body;
    }
   #endif
}

//==============================================================================
//  The device's own state: the secret every sealed file hangs off, and the
//  latest time the app has seen. One small OS-sealed file.
//==============================================================================
class Device
{
public:
    static Device& get() { static Device d; return d; }

    Bytes32 secret()
    {
        const juce::ScopedLock sl (lock);
        load();
        return secretBytes;
    }

    /** The time, never earlier than the app has already seen: a clock set
        back does not revive a rental. Saved at most every ten minutes. */
    juce::int64 trustedNow()
    {
        const juce::ScopedLock sl (lock);
        load();
        const auto now = juce::Time::currentTimeMillis();
        if (now > lastSeenMs)
        {
            const bool worthSaving = now - lastSavedMs > 10 * 60 * 1000;
            lastSeenMs = now;
            if (worthSaving) save();
        }
        return lastSeenMs;
    }

    /** --selftest-vault: a throw-away secret, nothing read or written. */
    void useTestSecret (const Bytes32& s)
    {
        const juce::ScopedLock sl (lock);
        secretBytes = s; loaded = true; testing = true; lastSeenMs = 0;
    }
    void setLastSeenForTest (juce::int64 ms) { const juce::ScopedLock sl (lock); lastSeenMs = ms; }

private:
    static juce::File file() { return productpaths::machineState().getChildFile ("vault.dat"); }

    void load()
    {
        if (loaded) return;
        loaded = true;
        juce::MemoryBlock sealed;
        const auto f = file();
        if (f.existsAsFile() && f.getSize() < 4096 && f.loadFileAsData (sealed))
        {
            const auto plain = os::open (sealed);
            if (plain.getSize() == 40)   // 32 bytes of secret, 8 of time
            {
                std::memcpy (secretBytes.data(), plain.getData(), 32);
                lastSeenMs = (juce::int64) juce::ByteOrder::littleEndianInt64 ((const juce::uint8*) plain.getData() + 32);
                return;
            }
        }
        // first run, or the file was removed or carried from another machine:
        // a fresh secret. Anything sealed before can no longer be opened and
        // comes from the store again.
        randomBytes (secretBytes.data(), 32);
        lastSeenMs = juce::Time::currentTimeMillis();
        save();
    }

    void save()
    {
        if (testing) return;
        juce::MemoryBlock plain (secretBytes.data(), 32);
        juce::uint8 t[8];
        const auto v = (juce::uint64) lastSeenMs;
        for (int i = 0; i < 8; ++i) t[i] = (juce::uint8) (v >> (8 * i));
        plain.append (t, 8);
        const auto sealed = os::seal (plain);
        if (sealed.getSize() == 0) return;
        const auto f = file();
        f.getParentDirectory().createDirectory();
        f.replaceWithData (sealed.getData(), sealed.getSize());
        lastSavedMs = lastSeenMs;
    }

    juce::CriticalSection lock;
    Bytes32 secretBytes {};
    juce::int64 lastSeenMs { 0 }, lastSavedMs { 0 };
    bool loaded { false }, testing { false };
};

inline juce::int64 trustedNow() { return Device::get().trustedNow(); }

//==============================================================================
//  Signed text (the saved manifest).
//==============================================================================
inline juce::String signText (const juce::String& text)
{
    const auto secret = Device::get().secret();
    const auto mac = hmac (secret, text.toRawUTF8(), text.getNumBytesAsUTF8());
    return juce::String::toHexString (mac.data(), 32, 0);
}

inline bool signatureMatches (const juce::String& text, const juce::String& signatureHex)
{
    const auto expected = signText (text);
    const auto given = signatureHex.trim().toLowerCase();
    if (given.length() != expected.length()) return false;
    return sameBytes ((const juce::uint8*) expected.toRawUTF8(), (const juce::uint8*) given.toRawUTF8(), (size_t) expected.length());
}

//==============================================================================
//  Sealed audio files.
//
//      "PLS1"   4 bytes
//      salt    16 bytes   the file's key is SHA-256 (device secret + salt)
//      nonce   12 bytes
//      check    4 bytes   tells "sealed for this device" from "sealed elsewhere"
//      ...                the audio file, encrypted, byte for byte
//==============================================================================
inline constexpr int kSealHeaderBytes = 36;

struct SealHeader
{
    juce::uint8 salt[16] {}, nonce[12] {}, check[4] {};
    Bytes32 key {};

    void deriveKey()
    {
        const auto secret = Device::get().secret();
        juce::uint8 buf[48];
        std::memcpy (buf, secret.data(), 32);
        std::memcpy (buf + 32, salt, 16);
        key = sha256 (buf, 48);
    }
    void expectedCheck (juce::uint8 out[4]) const
    {
        juce::uint8 buf[37];
        std::memcpy (buf, key.data(), 32);
        std::memcpy (buf + 32, "check", 5);
        const auto h = sha256 (buf, 37);
        std::memcpy (out, h.data(), 4);
    }
};

/** Reads the header. false: not a sealed file. opensHere says whether this
    device's secret is the one it was sealed with. */
inline bool readSealHeader (juce::InputStream& in, SealHeader& h, bool& opensHere)
{
    juce::uint8 raw[kSealHeaderBytes];
    if (in.read (raw, kSealHeaderBytes) != kSealHeaderBytes || std::memcmp (raw, "PLS1", 4) != 0) return false;
    std::memcpy (h.salt, raw + 4, 16);
    std::memcpy (h.nonce, raw + 20, 12);
    std::memcpy (h.check, raw + 32, 4);
    h.deriveKey();
    juce::uint8 expected[4];
    h.expectedCheck (expected);
    opensHere = sameBytes (expected, h.check, 4);
    return true;
}

inline bool isSealed (const juce::File& f)
{
    juce::FileInputStream in (f);
    char magic[4];
    return in.openedOk() && in.read (magic, 4) == 4 && std::memcmp (magic, "PLS1", 4) == 0;
}

/** Sealed, and by this device. */
inline bool opensOnThisDevice (const juce::File& f)
{
    juce::FileInputStream in (f);
    SealHeader h; bool here = false;
    return in.openedOk() && readSealHeader (in, h, here) && here;
}

/** The size of the audio inside: the file's own size when it isn't sealed. */
inline juce::int64 plainSize (const juce::File& f)
{
    return isSealed (f) ? juce::jmax ((juce::int64) 0, f.getSize() - kSealHeaderBytes) : f.getSize();
}

/** Reads a sealed file as if it were the plain one, seeking included. */
class SealedInputStream : public juce::InputStream
{
public:
    explicit SealedInputStream (const juce::File& f) : in (f)
    {
        bool here = false;
        ok = in.openedOk() && readSealHeader (in, header, here) && here;
        if (ok) cipher = std::make_unique<ChaCha20> (header.key.data(), header.nonce);
    }
    bool openedOk() const { return ok; }

    juce::int64 getTotalLength() override { return ok ? juce::jmax ((juce::int64) 0, in.getTotalLength() - kSealHeaderBytes) : 0; }
    bool isExhausted() override { return ! ok || pos >= getTotalLength(); }
    juce::int64 getPosition() override { return pos; }
    bool setPosition (juce::int64 newPosition) override
    {
        if (! ok) return false;
        pos = juce::jlimit ((juce::int64) 0, getTotalLength(), newPosition);
        return in.setPosition (pos + kSealHeaderBytes);
    }
    int read (void* dest, int maxBytes) override
    {
        if (! ok || maxBytes <= 0) return 0;
        if (in.getPosition() != pos + kSealHeaderBytes && ! in.setPosition (pos + kSealHeaderBytes)) return 0;
        const int got = in.read (dest, maxBytes);
        if (got <= 0) return 0;
        cipher->apply (pos, (juce::uint8*) dest, (size_t) got);
        pos += got;
        return got;
    }

private:
    juce::FileInputStream in;
    SealHeader header;
    std::unique_ptr<ChaCha20> cipher;
    juce::int64 pos { 0 };
    bool ok { false };
};

/** Encrypts a plain file where it stands. True when the file ends up sealed
    for this device (including when it already was). */
inline bool sealFile (const juce::File& f)
{
    if (! f.existsAsFile()) return false;
    if (isSealed (f)) return opensOnThisDevice (f);

    SealHeader h;
    randomBytes (h.salt, 16);
    randomBytes (h.nonce, 12);
    h.deriveKey();
    h.expectedCheck (h.check);

    const auto temp = f.getSiblingFile (f.getFileName() + ".sealing");
    temp.deleteFile();
    {
        juce::FileInputStream in (f);
        juce::FileOutputStream out (temp);
        if (! in.openedOk() || ! out.openedOk()) return false;
        out.write ("PLS1", 4); out.write (h.salt, 16); out.write (h.nonce, 12); out.write (h.check, 4);
        const ChaCha20 cipher (h.key.data(), h.nonce);
        juce::HeapBlock<juce::uint8> buffer (1 << 16);
        juce::int64 pos = 0;
        for (;;)
        {
            const int got = in.read (buffer, 1 << 16);
            if (got <= 0) break;
            cipher.apply (pos, buffer, (size_t) got);
            if (! out.write (buffer, (size_t) got)) { out.flush(); temp.deleteFile(); return false; }
            pos += got;
        }
        out.flush();
        if (out.getStatus().failed() || pos != in.getTotalLength()) { temp.deleteFile(); return false; }
    }
    return temp.replaceFileIn (f);
}

inline bool isAudioFileName (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;aac;caf;wma");
}

/** Seals every plain audio file under a folder (the store's). Returns how many it sealed. */
inline int sealFolder (const juce::File& folder)
{
    int n = 0;
    if (! folder.isDirectory()) return 0;
    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
    {
        const auto f = entry.getFile();
        if (isAudioFileName (f) && ! isSealed (f) && sealFile (f)) ++n;
    }
    return n;
}

/** The app's one way to open an audio file: sealed or plain, the caller
    gets a reader. nullptr for a file sealed on another device. */
inline std::unique_ptr<juce::AudioFormatReader> readerFor (juce::AudioFormatManager& formats, const juce::File& f)
{
    if (! isSealed (f))
        return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (f));
    auto stream = std::make_unique<SealedInputStream> (f);
    if (! stream->openedOk()) return nullptr;
    return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (std::move (stream)));
}

} // namespace ezvault
