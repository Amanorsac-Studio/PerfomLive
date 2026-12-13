// ============================================================================
//  PhoneRemote.h -- a phone or iPad as a remote for PerformLive on a computer.
//
//  Owner: "the mobile and ipad versions can also act as remote".
//
//  Both ends are this same app, on the same Wi-Fi:
//
//      RemoteServer   on the computer. Off until the owner switches it on.
//                     Sends the PERFORM screen's state (PhonePerform.h) and
//                     runs the commands a paired remote sends back.
//      RemoteClient   on the phone / iPad. Shows that state and sends taps.
//
//  Pairing is a six-digit code the computer shows. A remote that sends the
//  wrong code is dropped; five wrong codes close the door for a minute. A
//  remote can only send the fixed list of commands in Command::isKnown --
//  never a file, a path or anything that is run -- and every message is
//  size-capped before it is read. The link is plain (not encrypted), which is
//  why it is local-network only and off by default.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include "PhonePerform.h"

namespace ezphone
{

inline constexpr int kRemotePort = 47810;
inline constexpr int kRemoteDiscoveryPort = 47811;
inline constexpr juce::uint32 kRemoteMagic = 0x504c5231;   // "PLR1"
inline const char* const kRemoteServiceId = "performlive-remote";

inline juce::String makeRemoteCode()
{
    juce::Random r;
    r.setSeedRandomly();
    return juce::String (r.nextInt (900000) + 100000);
}

inline bool remoteCodeLooksValid (const juce::String& code)
{
    return code.length() == 6 && code.containsOnly ("0123456789");
}

//==============================================================================
class RemoteServer : private juce::InterprocessConnectionServer
{
public:
    std::function<void (const Command&)> onCommand;
    std::function<void (const juce::String&)> onNotice;   // "iPhone connected", shown as a toast

    ~RemoteServer() override { stopServer(); }

    bool startServer (const juce::String& pairingCode, const juce::String& computerName)
    {
        stopServer();
        if (! remoteCodeLooksValid (pairingCode)) return false;
        code = pairingCode;
        if (! beginWaitingForSocket (kRemotePort)) return false;
        advertiser = std::make_unique<juce::NetworkServiceDiscovery::Advertiser> (kRemoteServiceId, computerName.substring (0, 40),
                                                                                  kRemoteDiscoveryPort, kRemotePort);
        running = true;
        return true;
    }

    void stopServer()
    {
        advertiser.reset();
        stop();   // joins the listening thread first, so nothing is added below
        const juce::ScopedLock sl (linksLock);
        connections.clear();
        running = false;
        lastSent.clear();
    }

    bool isRunning() const { return running; }

    int numRemotes() const
    {
        const juce::ScopedLock sl (linksLock);
        int n = 0;
        for (auto* c : connections) if (c->paired && c->isConnected()) ++n;
        return n;
    }

    /** Called from the app's own timer: the state goes out when it changed,
        and at least every two seconds so a remote knows the link is alive. */
    void publish (const PerformState& state)
    {
        if (! running) return;
        const juce::ScopedLock sl (linksLock);
        for (int i = connections.size(); --i >= 0;)
            if (! connections[i]->isConnected()) connections.remove (i);
        if (numRemotes() == 0) { lastSent.clear(); return; }

        const auto text = state.toJson();
        const auto now = juce::Time::getMillisecondCounter();
        if (text == lastSent && now - lastSentAt < 2000) return;
        lastSent = text; lastSentAt = now;
        const juce::MemoryBlock block (text.toRawUTF8(), text.getNumBytesAsUTF8());
        for (auto* c : connections) if (c->paired) c->sendMessage (block);
    }

private:
    struct Link : public juce::InterprocessConnection
    {
        explicit Link (RemoteServer& o) : juce::InterprocessConnection (true, kRemoteMagic), owner (o) {}
        ~Link() override { disconnect(); }

        void connectionMade() override {}
        void connectionLost() override { if (paired && owner.onNotice) owner.onNotice ("Remote disconnected"); paired = false; }

        void messageReceived (const juce::MemoryBlock& message) override
        {
            if (message.getSize() > 2048) { disconnect(); return; }   // nothing a remote says is this long
            const auto root = juce::JSON::parse (message.toString());
            if (! root.isObject()) return;

            if (! paired)
            {
                const auto now = juce::Time::getMillisecondCounter();
                if (owner.lockedUntil != 0 && now < owner.lockedUntil) { reply ("locked"); disconnect(); return; }
                const auto sent = root["code"].toString().substring (0, 8);
                if (remoteCodeLooksValid (sent) && sent == owner.code)
                {
                    paired = true;
                    owner.wrongCodes = 0;
                    owner.lastSent.clear();   // the newcomer gets the state at once
                    reply ("ok");
                    auto who = root["name"].toString().retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_'").substring (0, 32);
                    if (owner.onNotice) owner.onNotice ((who.isNotEmpty() ? who : juce::String ("A remote")) + " connected");
                }
                else
                {
                    if (++owner.wrongCodes >= 5) { owner.wrongCodes = 0; owner.lockedUntil = now + 60000; }
                    reply ("wrong");
                    disconnect();
                }
                return;
            }

            Command c;
            if (Command::fromVar (root, c) && owner.onCommand) owner.onCommand (c);
        }

        void reply (const char* what)
        {
            const juce::String text = "{\"pair\":\"" + juce::String (what) + "\"}";
            sendMessage (juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8()));
        }

        RemoteServer& owner;
        bool paired { false };
    };

    juce::InterprocessConnection* createConnectionObject() override
    {
        const juce::ScopedLock sl (linksLock);   // called on the listening thread
        if (connections.size() >= 4) return nullptr;   // a stage has a handful of remotes, not a crowd
        return connections.add (new Link (*this));
    }

    juce::CriticalSection linksLock;
    juce::OwnedArray<Link> connections;
    std::unique_ptr<juce::NetworkServiceDiscovery::Advertiser> advertiser;
    juce::String code, lastSent;
    juce::uint32 lastSentAt { 0 }, lockedUntil { 0 };
    int wrongCodes { 0 };
    bool running { false };
};

//==============================================================================
class RemoteClient : private juce::InterprocessConnection
{
public:
    std::function<void (const PerformState&)> onState;
    std::function<void (bool connected, const juce::String& message)> onStatus;

    RemoteClient() : juce::InterprocessConnection (true, kRemoteMagic) {}
    ~RemoteClient() override { disconnect(); }

    /** Blocks for up to two seconds while the computer is found. */
    bool connectTo (const juce::String& host, const juce::String& pairingCode, const juce::String& deviceName)
    {
        disconnect();
        linked = false;
        const auto address = host.trim().retainCharacters ("0123456789abcdefABCDEF.:").substring (0, 45);
        if (address.isEmpty() || ! remoteCodeLooksValid (pairingCode)) return false;
        if (! connectToSocket (address, kRemotePort, 2000)) return false;
        auto* o = new juce::DynamicObject();
        juce::var hello (o);
        o->setProperty ("code", pairingCode);
        o->setProperty ("name", deviceName.substring (0, 32));
        const auto text = juce::JSON::toString (hello, true);
        return sendMessage (juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8()));
    }

    void close() { disconnect(); linked = false; }
    bool isLinked() const { return linked && isConnected(); }

    void send (const Command& c)
    {
        if (! isLinked()) return;
        const auto text = c.toJson();
        sendMessage (juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8()));
    }

private:
    void connectionMade() override {}
    void connectionLost() override
    {
        const bool was = linked;
        linked = false;
        if (onStatus && ! refused) onStatus (false, was ? "The computer stopped answering." : "Couldn't pair with that computer.");
        refused = false;
    }

    void messageReceived (const juce::MemoryBlock& message) override
    {
        if (message.getSize() > 60000) return;
        const auto text = message.toString();
        if (! linked)
        {
            const auto root = juce::JSON::parse (text);
            const auto pair = root["pair"].toString();
            if (pair == "ok") { linked = true; if (onStatus) onStatus (true, {}); }
            else if (pair == "wrong")  { refused = true; if (onStatus) onStatus (false, "That code isn't the one the computer is showing."); }
            else if (pair == "locked") { refused = true; if (onStatus) onStatus (false, "Too many wrong codes. Wait a minute, then try again."); }
            return;
        }
        PerformState s;
        if (PerformState::fromJson (text, s) && onState) onState (s);
    }

    bool linked { false }, refused { false };
};

} // namespace ezphone
