// ============================================================================
//  StorePanels.h -- what the STORE page shows for the real store:
//
//    MySongsPanel    sign in with the website's email and password, then the
//                    songs this account can open, each with Install / Open
//                    and the rental clock. Refreshed when shown and when the
//                    app comes back to the front (never on a timer).
//    TransferWindow  one small window with a bar and a Cancel button, shared
//                    by installs and publishes.
//    PublishDialog   a creator's song from a PERFORM row: title, writers,
//                    label, key, price, which track goes to which slot; the
//                    app checks the files before a byte moves.
//
//  Everything network goes through ezamano::Client (AmanorsacStore.h).
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include "AmanorsacStore.h"
#include "StoreShowcase.h"   // ezstore::tokens

namespace ezamano
{

using ezstore::tokens::ground; using ezstore::tokens::card; using ezstore::tokens::cardHi; using ezstore::tokens::border;
using ezstore::tokens::bright; using ezstore::tokens::dim; using ezstore::tokens::faint; using ezstore::tokens::indigo; using ezstore::tokens::gold;

inline void styleField (juce::TextEditor& e, const juce::String& hint)
{
    e.setColour (juce::TextEditor::backgroundColourId, card);
    e.setColour (juce::TextEditor::outlineColourId, border);
    e.setColour (juce::TextEditor::focusedOutlineColourId, indigo);
    e.setColour (juce::TextEditor::textColourId, bright);
    e.setColour (juce::TextEditor::highlightColourId, indigo.withAlpha (0.4f));
    e.setTextToShowWhenEmpty (hint, faint);
    e.setFont (juce::Font (juce::FontOptions (15.0f)));
    e.setIndents (10, 6);
}

inline void styleButton (juce::TextButton& b, bool primary)
{
    b.setColour (juce::TextButton::buttonColourId, primary ? indigo : juce::Colour (0xff3a2f6b));
    b.setColour (juce::TextButton::textColourOffId, primary ? juce::Colours::black : bright);
    b.setColour (juce::TextButton::textColourOnId, primary ? juce::Colours::black : bright);
}

//==============================================================================
class TransferWindow final : public juce::DocumentWindow
{
public:
    TransferWindow (const juce::String& title, std::function<void()> onCancel)
        : DocumentWindow (title, card, 0), cancel (std::move (onCancel))
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (&content, false);
        content.setSize (420, 118);
        content.cancelButton.onClick = [this] { content.cancelButton.setEnabled (false); content.label.setText ("Cancelling...", juce::dontSendNotification); if (cancel) cancel(); };
        setResizable (false, false);
        centreWithSize (content.getWidth(), content.getHeight());
        setAlwaysOnTop (true);
        setVisible (true);
    }
    void closeButtonPressed() override {}
    void update (const Progress& p) { content.label.setText (p.stage, juce::dontSendNotification); content.fraction = juce::jlimit (0.0, 1.0, p.fraction); }
    void finish() { content.cancelButton.setEnabled (false); }

private:
    struct Content : public juce::Component
    {
        Content()
        {
            label.setColour (juce::Label::textColourId, bright);
            label.setFont (juce::Font (juce::FontOptions (14.0f)));
            addAndMakeVisible (label);
            addAndMakeVisible (bar);
            bar.setColour (juce::ProgressBar::backgroundColourId, ground);
            bar.setColour (juce::ProgressBar::foregroundColourId, indigo);
            bar.setPercentageDisplay (false);
            cancelButton.setButtonText ("Cancel");
            styleButton (cancelButton, false);
            addAndMakeVisible (cancelButton);
        }
        void paint (juce::Graphics& g) override { g.fillAll (card); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 14);
            label.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            bar.setBounds (r.removeFromTop (14));
            r.removeFromTop (10);
            cancelButton.setBounds (r.removeFromTop (30).removeFromRight (100));
        }
        double fraction { 0.0 };
        juce::Label label;
        juce::ProgressBar bar { fraction };
        juce::TextButton cancelButton;
    };
    Content content;
    std::function<void()> cancel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransferWindow)
};

//==============================================================================
class MySongsPanel : public juce::Component
{
public:
    std::function<void (const juce::String& versionId)> onInstall;   // fetch and build (also "install again")
    std::function<void (const juce::String& versionId)> onOpen;      // already on disk: put it on a row
    std::function<void()> onPublishHelp;                             // "Publish a song" pointer

    explicit MySongsPanel (Client& c) : client (c)
    {
        styleField (emailField, "Email");
        emailField.setInputRestrictions (200);
        passwordField.setPasswordCharacter ((juce::juce_wchar) 0x2022);
        styleField (passwordField, "Password");
        passwordField.setInputRestrictions (200);
        emailField.onReturnKey = [this] { passwordField.grabKeyboardFocus(); };
        passwordField.onReturnKey = [this] { signIn(); };
        signInButton.setButtonText ("Sign in");
        styleButton (signInButton, true);
        signInButton.onClick = [this] { signIn(); };
        signOutButton.setButtonText ("Sign out");
        styleButton (signOutButton, false);
        signOutButton.onClick = [this] { client.signOut(); items.clear(); status.clear(); refreshLayout(); };
        resendButton.setButtonText ("Send the confirmation link again");
        styleButton (resendButton, false);
        resendButton.onClick = [this] { resendConfirmation(); };
        addChildComponent (resendButton);
        refreshButton.setButtonText ("Refresh");
        styleButton (refreshButton, false);
        refreshButton.onClick = [this] { refresh(); };
        siteLink.setButtonText ("New here, or forgot your password? amanorsac.studio");
        siteLink.setURL (juce::URL (juce::String (kSiteUrl) + "/store"));
        siteLink.setColour (juce::HyperlinkButton::textColourId, juce::Colour (0xffa08bff));
        siteLink.setFont (juce::Font (juce::FontOptions (13.5f)), false, juce::Justification::centred);
        storeLink.setButtonText ("Browse the store on amanorsac.studio");
        storeLink.setURL (juce::URL (juce::String (kSiteUrl) + "/store"));
        storeLink.setColour (juce::HyperlinkButton::textColourId, juce::Colour (0xffa08bff));
        storeLink.setFont (juce::Font (juce::FontOptions (14.0f)), false, juce::Justification::centredLeft);
        addAndMakeVisible (emailField); addAndMakeVisible (passwordField); addAndMakeVisible (signInButton);
        addAndMakeVisible (signOutButton); addAndMakeVisible (refreshButton);
        // iPhone/iPad: no links to the website at all (AmanorsacStore.h, storeBrowsingAllowed)
        if (storeBrowsingAllowed()) { addAndMakeVisible (siteLink); addAndMakeVisible (storeLink); }
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        client.addSessionListener ([safe = juce::Component::SafePointer<MySongsPanel> (this)]
                                   { if (safe != nullptr) { safe->refreshLayout(); if (safe->client.isSignedIn()) safe->refresh(); } });
        refreshLayout();
    }

    void visibilityChanged() override { if (isVisible() && client.isSignedIn()) refresh(); }

    void refresh()
    {
        if (! client.isSignedIn() || loading) return;
        loading = true;
        status = "Checking your songs...";
        repaint();
        juce::Component::SafePointer<MySongsPanel> safe (this);
        client.fetchLibrary ([safe] (Result r, std::vector<LibraryItem> got)
        {
            if (safe == nullptr) return;
            safe->loading = false;
            if (r.ok) { safe->items = std::move (got); safe->status = safe->items.empty() ? (storeBrowsingAllowed() ? "Nothing here yet. Songs and loop packs bought on amanorsac.studio appear here." : "Nothing in your library yet.") : juce::String(); }
            else safe->status = r.message;
            safe->rebuildList();
        });
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (ground);
        const bool quiet = status.startsWith ("Nothing") || status.startsWith ("Checking") || status.startsWith ("Signing");

        if (! client.isSignedIn())
        {
            // a soft glow behind the card, then the card itself
            const auto cf = cardArea.toFloat();
            g.setColour (indigo.withAlpha (0.07f));
            g.fillRoundedRectangle (cf.expanded (18.0f), 32.0f);
            g.setColour (card);
            g.fillRoundedRectangle (cf, 16.0f);
            g.setColour (border);
            g.drawRoundedRectangle (cf.reduced (0.5f), 16.0f, 1.0f);

            auto r = cardArea.reduced (32, 28);
            // the studio's mark sits on black, the one ground it is allowed on
            auto logoBox = r.removeFromTop (56).withSizeKeepingCentre (56, 56);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (logoBox.toFloat(), 12.0f);
            if (const auto& logo = performart::amanorsacLogo(); logo.isValid())
                g.drawImage (logo, logoBox.reduced (6).toFloat(), juce::RectanglePlacement::centred);
            r.removeFromTop (16);
            g.setColour (bright);
            g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)).withExtraKerningFactor (-0.01f));
            g.drawText (storeBrowsingAllowed() ? "Sign in to the Amanorsac Store" : "Sign in", r.removeFromTop (30), juce::Justification::centred, true);
            g.setColour (dim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawFittedText (storeBrowsingAllowed() ? "The same email and password as amanorsac.studio.\nYour songs and loop packs open here, on every device."
                                                     : "Use your Amanorsac account.\nYour songs and loop packs open here.",
                              r.removeFromTop (40), juce::Justification::centred, 2);

            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)).withExtraKerningFactor (0.08f));
            g.setColour (faint);
            g.drawText ("EMAIL", emailCaption, juce::Justification::centredLeft, false);
            g.drawText ("PASSWORD", passwordCaption, juce::Justification::centredLeft, false);

            if (status.isNotEmpty())
            {
                const auto box = statusArea.toFloat();
                g.setColour (quiet ? indigo.withAlpha (0.12f) : juce::Colour (0xffff3b5c).withAlpha (0.14f));
                g.fillRoundedRectangle (box, 8.0f);
                g.setColour (quiet ? bright : juce::Colour (0xffff8a9b));
                g.setFont (juce::Font (juce::FontOptions (13.0f)));
                g.drawFittedText (status, statusArea.reduced (12, 6), juce::Justification::centredLeft, 2);
            }
            return;
        }

        auto r = getLocalBounds().reduced (24, 20);
        g.setColour (bright);
        g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
        g.drawText ("YOUR LIBRARY", r.removeFromTop (30), juce::Justification::centredLeft, false);
        g.setColour (dim);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText ("Signed in as " + client.email(), r.removeFromTop (22), juce::Justification::centredLeft, true);
        if (status.isNotEmpty())
        {
            g.setColour (quiet ? dim : juce::Colour (0xffff3b5c));
            g.drawFittedText (status, statusArea, juce::Justification::centredLeft, 2);
        }
    }

    void resized() override
    {
        if (! client.isSignedIn())
        {
            const int w = juce::jlimit (300, 440, getWidth() - 48);
            const int h = 470 + (status.isNotEmpty() ? 52 : 0) + (needsConfirmation ? 46 : 0);
            cardArea = getLocalBounds().withSizeKeepingCentre (w, juce::jmin (h, getHeight() - 24));
            auto r = cardArea.reduced (32, 28);
            r.removeFromTop (56 + 16 + 30 + 40 + 20);   // logo, gap, heading, blurb, gap
            emailCaption = r.removeFromTop (16); r.removeFromTop (4);
            emailField.setBounds (r.removeFromTop (40)); r.removeFromTop (14);
            passwordCaption = r.removeFromTop (16); r.removeFromTop (4);
            passwordField.setBounds (r.removeFromTop (40)); r.removeFromTop (18);
            signInButton.setBounds (r.removeFromTop (42));
            r.removeFromTop (10);
            siteLink.setBounds (r.removeFromTop (24));
            r.removeFromTop (10);
            statusArea = status.isNotEmpty() ? r.removeFromTop (44) : juce::Rectangle<int>();
            resendButton.setVisible (needsConfirmation);
            if (needsConfirmation) { r.removeFromTop (8); resendButton.setBounds (r.removeFromTop (36)); }
            return;
        }
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (58);
        {
            auto row = r.removeFromTop (40);
            refreshButton.setBounds (row.removeFromLeft (100).reduced (0, 5)); row.removeFromLeft (8);
            signOutButton.setBounds (row.removeFromLeft (100).reduced (0, 5)); row.removeFromLeft (16);
            storeLink.setBounds (row.reduced (0, 5));
            statusArea = r.removeFromTop (status.isNotEmpty() ? 34 : 0);
            viewport.setBounds (r);
            // A phone held upright: each row puts its buttons under the title (Row::narrow).
            const int rowH = viewport.getMaximumVisibleWidth() < Row::kNarrowWidth ? 108 : 68;
            list.setSize (viewport.getMaximumVisibleWidth(), juce::jmax (1, (int) rows.size() * (rowH + 4)));
            for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * (rowH + 4), list.getWidth(), rowH);
        }
    }

private:
    class Row : public juce::Component
    {
    public:
        Row (MySongsPanel& p, LibraryItem it) : panel (p), item (std::move (it))
        {
            action.setButtonText (item.installed ? "Open" : "Install");
            styleButton (action, ! item.installed);
            action.onClick = [this]
            {
                if (item.installed) { if (panel.onOpen) panel.onOpen (item.versionId); }
                else if (panel.onInstall) panel.onInstall (item.versionId);
            };
            addAndMakeVisible (action);
            again.setButtonText ("Install again");
            styleButton (again, false);
            again.onClick = [this] { if (panel.onInstall) panel.onInstall (item.versionId); };
            again.setVisible (item.installed);
            addAndMakeVisible (again);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (card); g.fillRoundedRectangle (r, 10.0f);
            g.setColour (border); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            auto t = getLocalBounds().reduced (16, 10);
            if (narrow()) t = t.removeFromTop (44);
            else t.removeFromRight (item.installed ? 236 : 116);
            g.setColour (bright);
            g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
            const auto title = item.label.isEmpty() || item.label == "Original" ? item.title : item.title + " (" + item.label + ")";
            g.drawText (title, t.removeFromTop (22), juce::Justification::centredLeft, true);
            g.setColour (dim);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            Manifest m; m.licenceKind = item.kind; m.expiresAt = item.expiresAt;
            auto badge = licenceStateOf (m).badge();
            if (item.versionKind == "pack") badge = "Loop pack" + (badge.isEmpty() ? juce::String() : "   " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "   " + badge);
            g.drawText (item.creatorName + (badge.isEmpty() ? juce::String() : "   " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "   " + badge), t, juce::Justification::centredLeft, true);
        }
        static constexpr int kNarrowWidth = 460;
        bool narrow() const { return getWidth() < kNarrowWidth; }
        void resized() override
        {
            auto r = narrow() ? getLocalBounds().reduced (12, 10).removeFromBottom (40) : getLocalBounds().reduced (12, 18);
            action.setBounds (r.removeFromRight (96));
            if (item.installed) { r.removeFromRight (8); again.setBounds (r.removeFromRight (120)); }
        }
        MySongsPanel& panel;
        LibraryItem item;
        juce::TextButton action, again;
    };

    void signIn()
    {
        const auto e = emailField.getText().trim();
        const auto p = passwordField.getText();
        if (e.isEmpty() || ! e.contains ("@")) { status = "Type the email you use on amanorsac.studio."; resized(); repaint(); return; }
        if (p.isEmpty()) { status = "Type your password."; resized(); repaint(); return; }
        status = "Signing in..."; resized();
        signInButton.setEnabled (false);
        repaint();
        juce::Component::SafePointer<MySongsPanel> safe (this);
        client.signIn (e, p, [safe] (Result r)
        {
            if (safe == nullptr) return;
            safe->signInButton.setEnabled (true);
            if (r.ok) { safe->passwordField.clear(); safe->status.clear(); }
            else safe->status = r.message;
            safe->needsConfirmation = ! r.ok && r.code == "email_not_confirmed";
            safe->refreshLayout();
        });
    }

    void resendConfirmation()
    {
        status = "Sending the confirmation link...";
        resendButton.setEnabled (false);
        resized(); repaint();
        juce::Component::SafePointer<MySongsPanel> safe (this);
        client.resendConfirmation (emailField.getText(), [safe] (Result r)
        {
            if (safe == nullptr) return;
            safe->resendButton.setEnabled (true);
            safe->status = r.message;
            safe->resized(); safe->repaint();
        });
    }

    void refreshLayout()
    {
        const bool in = client.isSignedIn();
        emailField.setVisible (! in); passwordField.setVisible (! in); signInButton.setVisible (! in); siteLink.setVisible (! in);
        signOutButton.setVisible (in); refreshButton.setVisible (in); storeLink.setVisible (in); viewport.setVisible (in);
        if (in) needsConfirmation = false;
        resendButton.setVisible (! in && needsConfirmation);
        if (! in) { rows.clear(); items.clear(); }
        resized(); repaint();
    }

    void rebuildList()
    {
        rows.clear();
        for (const auto& it : items) { auto* row = new Row (*this, it); rows.emplace_back (row); list.addAndMakeVisible (row); }
        resized(); repaint();
    }

    Client& client;
    juce::TextEditor emailField, passwordField;
    juce::TextButton signInButton, signOutButton, refreshButton, resendButton;
    bool needsConfirmation { false };
    juce::HyperlinkButton siteLink, storeLink;
    juce::Viewport viewport;
    juce::Component list;
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<LibraryItem> items;
    juce::String status;
    juce::Rectangle<int> statusArea, cardArea, emailCaption, passwordCaption;
    bool loading { false };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MySongsPanel)
};

//==============================================================================
//  Publish a row. The caller hands over what the row has (files per deck,
//  the click and guide files, tempo, meter, sections); the dialog lets the
//  creator say which deck is which slot, fills in the details and checks the
//  files, then hands back a PublishDraft.
//==============================================================================
struct RowForPublish
{
    juce::String rowName;
    std::vector<std::pair<juce::String, juce::File>> layers;   // display name, file (loaded decks only)
    juce::File clickFile, guideFile;
    double bpm { 0.0 };
    juce::String meter { "4/4" };
    std::vector<SectionInfo> sections;
    double lengthSeconds { 0.0 };
};

/** A slot guessed from a stem's name: "Drums-L" -> drums, "Aux Keys" -> aux_keys, "BGV" -> bgv. */
inline juce::String guessSlot (const juce::String& name)
{
    const auto l = name.toLowerCase();
    if (l.contains ("drum") || l.contains ("perc") || l.contains ("kick") || l.contains ("snare")) return "drums";
    if (l.contains ("bass")) return "bass";
    if (l.contains ("aux") || l.contains ("synth") || l.contains ("organ") || l.contains ("pad")) return "aux_keys";
    if (l.contains ("piano") || l.contains ("rhodes") || l.contains ("ep")) return "piano";
    if (l.contains ("key")) return "keys";
    if (l.contains ("guitar") || l.contains ("gtr") || l.contains ("eg") || l.contains ("ag")) return "guitars";
    if (l.contains ("horn") || l.contains ("brass") || l.contains ("sax") || l.contains ("trumpet") || l.contains ("string")) return "horns";
    if (l.contains ("bgv") || l.contains ("vox") || l.contains ("vocal") || l.contains ("choir") || l.contains ("bv")) return "bgv";
    return {};
}

class PublishDialog : public juce::Component
{
public:
    std::function<void (Client::PublishDraft)> onPublish;

    PublishDialog (RowForPublish row, const Creator& creatorIn) : source (std::move (row)), creator (creatorIn)
    {
        auto field = [this] (juce::TextEditor& e, const juce::String& hint, const juce::String& text, int limit = 200)
        { styleField (e, hint); e.setText (text, false); e.setInputRestrictions (limit); addAndMakeVisible (e); };
        field (titleField, "Title", source.rowName);
        field (writersField, "Writers", creator.name);
        field (keyField, "Key, e.g. Eb", {}, 6);
        field (yearField, "Year", juce::String (juce::Time::getCurrentTime().getYear()), 4);
        yearField.setInputRestrictions (4, "0123456789");
        field (youtubeField, "YouTube video id (optional)", {}, 40);
        field (albumField, "Album (optional)", {}, 120);
        field (rentField, "Rent price, USD", "4.00", 8);
        rentField.setInputRestrictions (8, "0123456789.");
        field (buyField, "Buy price, USD", "12.00", 8);
        buyField.setInputRestrictions (8, "0123456789.");
        styleField (consentField, "Whose song this is and how the rights are cleared, in your words");
        consentField.setMultiLine (true, true);
        consentField.setReturnKeyStartsNewLine (true);
        consentField.setInputRestrictions (2000);
        addAndMakeVisible (consentField);

        labelBox.addItemList ({ "Original", "Live", "Arrangement", "Medley", "Cover" }, 1);
        labelBox.setSelectedId (1, juce::dontSendNotification);
        labelBox.onChange = [this] { resized(); repaint(); };
        addAndMakeVisible (labelBox);

        // one slot box per loaded deck, guessed from the name
        juce::StringArray slotChoices { "(don't send)" };
        for (int i = 2; i < slotNames().size(); ++i) slotChoices.add (prettySlot (slotNames()[i]));
        for (size_t i = 0; i < source.layers.size(); ++i)
        {
            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (slotChoices, 1);
            const auto guess = guessSlot (source.layers[i].first);
            int id = guess.isEmpty() ? (int) i + 2 : slotNames().indexOf (guess);
            if (id < 2 || id >= slotNames().size()) id = (int) juce::jmin ((int) i + 2, slotNames().size() - 1);
            box->setSelectedId (id, juce::dontSendNotification);   // ids: 1 = don't send, 2.. = slotNames()[id]
            addAndMakeVisible (*box);
            slotBoxes.push_back (std::move (box));
        }

        publishButton.setButtonText ("Publish to the store");
        styleButton (publishButton, true);
        publishButton.onClick = [this] { publish(); };
        addAndMakeVisible (publishButton);
        setSize (640, 560 + (int) source.layers.size() * 30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (ground);
        auto r = getLocalBounds().reduced (20, 16);
        g.setColour (bright);
        g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
        g.drawText ("Publish \"" + source.rowName + "\" as " + creator.name, r.removeFromTop (28), juce::Justification::centredLeft, true);
        g.setColour (dim);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText ("The studio reviews it before it goes on sale. Click, guide, drums, bass, keys and BGV are required; every track must be a WAV of the same length.",
                          r.removeFromTop (36), juce::Justification::topLeft, 2);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        g.setColour (faint);
        for (const auto& [text, area] : captions) g.drawText (text, area, juce::Justification::centredLeft, true);
        g.setColour (bright);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        for (const auto& [text, area] : trackLabels) g.drawText (text, area, juce::Justification::centredLeft, true);
        if (problem.isNotEmpty())
        {
            g.setColour (juce::Colour (0xffff3b5c));
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawFittedText (problem, problemArea, juce::Justification::centredLeft, 3);
        }
    }

    void resized() override
    {
        captions.clear(); trackLabels.clear();
        auto r = getLocalBounds().reduced (20, 16);
        r.removeFromTop (70);
        auto twoUp = [&] (juce::Component& a, juce::Component& b, const juce::String& ca, const juce::String& cb)
        {
            auto row = r.removeFromTop (54);
            auto left = row.removeFromLeft (row.getWidth() / 2 - 6); row.removeFromLeft (12);
            captions.push_back ({ ca, left.removeFromTop (18) }); a.setBounds (left.removeFromTop (30));
            captions.push_back ({ cb, row.removeFromTop (18) });  b.setBounds (row.removeFromTop (30));
            r.removeFromTop (6);
        };
        twoUp (titleField, writersField, "TITLE", "WRITERS");
        twoUp (labelBox, keyField, "VERSION", "KEY");
        twoUp (yearField, youtubeField, "YEAR", "YOUTUBE");
        twoUp (rentField, buyField, "RENT (14 DAYS), USD", "BUY, USD");
        const bool needsConsent = labelBox.getSelectedId() >= 3;
        consentField.setVisible (needsConsent);
        if (needsConsent) { captions.push_back ({ "RIGHTS (REQUIRED FOR ARRANGEMENTS, MEDLEYS AND COVERS)", r.removeFromTop (18) }); consentField.setBounds (r.removeFromTop (64)); r.removeFromTop (6); }
        captions.push_back ({ "TRACKS  (tempo " + juce::String (source.bpm, 1) + " BPM, " + source.meter + ", click " + (source.clickFile.existsAsFile() ? "yes" : "MISSING") + ", guide " + (source.guideFile.existsAsFile() ? "yes" : "MISSING") + ")", r.removeFromTop (18) });
        for (size_t i = 0; i < slotBoxes.size(); ++i)
        {
            auto row = r.removeFromTop (30);
            slotBoxes[i]->setBounds (row.removeFromRight (160).reduced (0, 2));
            trackLabels.push_back ({ source.layers[i].first + "  -  " + source.layers[i].second.getFileName(), row.reduced (0, 2) });
        }
        r.removeFromTop (8);
        problemArea = r.removeFromTop (48);
        publishButton.setBounds (r.removeFromTop (36).removeFromRight (200));
    }

private:
    static int cents (const juce::String& s) { return (int) std::lround (s.trim().getDoubleValue() * 100.0); }

    void publish()
    {
        Client::PublishDraft d;
        d.title = titleField.getText().trim();
        d.writers = writersField.getText().trim();
        d.label = labelBox.getText();
        d.key = keyField.getText().trim();
        d.timeSig = source.meter.upToFirstOccurrenceOf (" ", false, false);
        d.bpm = source.bpm;
        d.year = yearField.getText().getIntValue();
        d.youtube = youtubeField.getText().trim();
        d.album = albumField.getText().trim();
        d.consent = consentField.getText().trim();
        d.rentCents = cents (rentField.getText());
        d.buyCents = cents (buyField.getText());
        d.sections = source.sections;
        d.lengthSeconds = source.lengthSeconds;
        juce::String slug;
        for (auto c : (creator.slug + "-" + d.title).toLowerCase())
            slug << (juce::CharacterFunctions::isLetterOrDigit (c) ? juce::String::charToString (c) : juce::String ("-"));
        while (slug.contains ("--")) slug = slug.replace ("--", "-");
        d.slug = slug.trimCharactersAtStart ("-").trimCharactersAtEnd ("-");

        if (d.title.isEmpty()) return fail ("Give the song a title.");
        if (d.writers.isEmpty()) return fail ("Say who wrote it.");
        if (d.key.isEmpty() || d.bpm <= 0.0) return fail ("Key and tempo are needed. Set the row's tempo first (Tempo & time signature).");
        if (labelBox.getSelectedId() >= 3 && d.consent.length() < 10) return fail ("Say whose song this is and how the rights are cleared.");
        if (d.buyCents <= 0 && d.rentCents <= 0) return fail ("Set a price to buy or rent.");
        if (! source.clickFile.existsAsFile() || ! source.guideFile.existsAsFile()) return fail ("A click and a guide track are required. Load them with Click & guide tracks... first.");

        d.tracks["click"] = source.clickFile;
        d.tracks["guide"] = source.guideFile;
        for (size_t i = 0; i < slotBoxes.size(); ++i)
        {
            const int id = slotBoxes[i]->getSelectedId();
            if (id < 2) continue;
            const auto slot = slotNames()[id];
            if (d.tracks.count (slot)) return fail ("Two tracks are set to " + prettySlot (slot) + ". Each slot takes one track.");
            d.tracks[slot] = source.layers[i].second;
        }
        for (const char* need : { "drums", "bass", "keys", "bgv" })
            if (! d.tracks.count (need)) return fail ("A " + prettySlot (need) + " track is required.");

        // the checks the website makes, before a byte moves
        juce::WavAudioFormat wav;
        juce::int64 length = -1;
        for (const auto& [slot, file] : d.tracks)
        {
            if (! file.hasFileExtension ("wav")) return fail (prettySlot (slot) + " is not a WAV file (" + file.getFileName() + "). The store takes PCM WAV only.");
            std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
            if (reader == nullptr) return fail ("Couldn't read " + file.getFileName() + " as a WAV.");
            const int sr = (int) reader->sampleRate;
            if (sr != 44100 && sr != 48000 && sr != 88200 && sr != 96000) return fail (file.getFileName() + " is " + juce::String (sr) + " Hz. The store takes 44.1 or 48 kHz.");
            if (length < 0) length = reader->lengthInSamples;
            else if (std::abs (reader->lengthInSamples - length) > sr / 100) return fail (file.getFileName() + " is a different length from the other tracks. Every track must be the same length.");
            if (slot == "click" && d.lengthSeconds <= 0.0) d.lengthSeconds = (double) reader->lengthInSamples / reader->sampleRate;
        }
        problem.clear();
        if (onPublish) onPublish (d);
    }

    void fail (const juce::String& why) { problem = why; repaint(); }

    RowForPublish source;
    Creator creator;
    juce::TextEditor titleField, writersField, keyField, yearField, youtubeField, albumField, rentField, buyField, consentField;
    juce::ComboBox labelBox;
    std::vector<std::unique_ptr<juce::ComboBox>> slotBoxes;
    juce::TextButton publishButton;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> captions, trackLabels;
    juce::Rectangle<int> problemArea;
    juce::String problem;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PublishDialog)
};

} // namespace ezamano
