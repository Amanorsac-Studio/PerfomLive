// ============================================================================
//  Glass.h -- the app's light "liquid glass" surface, in one place.
//
//  Owner: "add a light liquid glass feel to the UIs". Four layers make it:
//
//    backdrop   a dark ground with soft pools of colour. One picture per
//               window size, shared by every panel and lined up with the
//               window, so two neighbouring panes show one continuous light.
//    tint       a pane is see-through: a little white, or a little of its own
//               colour, over that ground.
//    sheen      light from above, strongest along the top and gone by half way.
//    rim        a hairline edge, bright at the top and fainter at the bottom,
//               as a real edge catches a lamp.
//
//  There is no live blur. JUCE has no cheap one, and a stage app must not
//  spend its frame on one; the ground is already soft, so a pane over it reads
//  as frosted. A pane costs three gradient fills.
//
//  Words stay readable: the ground stays near black and a pane lifts it only
//  slightly, so light text keeps the contrast it had on the old flat cards.
// ============================================================================
#pragma once

#include <JuceHeader.h>
#include <array>

namespace ezglass
{

/** JUCE draws an image at the opacity of the last colour set, so each helper
    ends with this: what is drawn next is never faded by the glass before it. */
inline void done (juce::Graphics& g) { g.setColour (juce::Colours::white); }

/** A component with this property is the one the backdrop lines up with. */
inline const juce::Identifier& rootProperty() { static const juce::Identifier id ("ezglassRoot"); return id; }
inline void markAsRoot (juce::Component& c) { c.getProperties().set (rootProperty(), true); }

inline const juce::Component& rootOf (const juce::Component& c)
{
    const juce::Component* last = &c;
    for (const juce::Component* p = &c; p != nullptr; p = p->getParentComponent())
    {
        last = p;
        if (p->getProperties().contains (rootProperty())) return *p;
    }
    return *last;
}

inline juce::Image renderBackdrop (int w, int h)
{
    juce::Image image (juce::Image::RGB, w, h, false);
    const float fw = (float) w, fh = (float) h;
    {
    juce::Graphics g (image);   // closed before the pixels are touched below: Windows draws when it closes

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff161629), fw * 0.5f, fh * -0.10f,
                                             juce::Colour (0xff09090f), fw * 0.5f, fh * 0.75f, true));
    g.fillAll();

    auto pool = [&] (float cx, float cy, float radius, juce::Colour c)
    {
        cx *= fw; cy *= fh; radius *= juce::jmax (fw, fh);
        juce::ColourGradient grad (c, cx, cy, c.withAlpha (0.0f), cx + radius, cy, true);
        grad.addColour (0.5, c.withMultipliedAlpha (0.38f));   // a soft shoulder, not a cone
        g.setGradientFill (grad);
        g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    };
    pool (0.12f, -0.02f, 0.55f, juce::Colour (0xff7c5cff).withAlpha (0.30f));   // indigo, top left
    pool (0.96f,  0.98f, 0.50f, juce::Colour (0xffd946ef).withAlpha (0.17f));   // magenta, bottom right
    pool (0.72f,  0.10f, 0.36f, juce::Colour (0xff2d7dff).withAlpha (0.13f));   // blue, upper right
    pool (0.10f,  1.02f, 0.38f, juce::Colour (0xff00d9ff).withAlpha (0.09f));   // cyan, bottom left
    }

    // Dark, slow gradients show as steps in 8 bits. A one-level random nudge
    // per pixel breaks the steps up; it is far too faint to see as grain.
    juce::Random random (20261216);
    juce::Image::BitmapData px (image, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < h; ++y)
    {
        auto* p = px.getLinePointer (y);
        for (int x = 0; x < w; ++x, p += px.pixelStride)
        {
            const int n = (int) ((juce::uint32) random.nextInt() % 3u) - 1;
            for (int i = 0; i < 3; ++i) p[i] = (juce::uint8) juce::jlimit (0, 255, (int) p[i] + n);
        }
    }
    return image;
}

/** The cached picture for a window size. A few sizes are kept: the app, a
    phone's other way up, a dialog. Message thread only, as painting is. */
inline const juce::Image& backdropImage (int w, int h)
{
    static std::array<juce::Image, 4> kept;
    static size_t next = 0;
    w = juce::jlimit (1, 8192, w); h = juce::jlimit (1, 8192, h);
    for (const auto& i : kept) if (i.isValid() && i.getWidth() == w && i.getHeight() == h) return i;
    auto& slot = kept[next];
    next = (next + 1) % kept.size();
    slot = renderBackdrop (w, h);
    return slot;
}

/** Fills a component with its part of the window's ground. Opaque. */
inline void backdrop (juce::Graphics& g, const juce::Component& c)
{
    const auto& root = rootOf (c);
    const auto origin = &root == &c ? juce::Point<int>() : c.getLocalPoint (&root, juce::Point<int>());
    const auto area = c.getLocalBounds();
    const auto picture = juce::Rectangle<int> (root.getWidth(), root.getHeight()) + origin;
    if (! picture.contains (area)) { g.setColour (juce::Colour (0xff0a0a13)); g.fillRect (area); }
    g.setOpacity (1.0f);
    g.drawImageAt (backdropImage (root.getWidth(), root.getHeight()), origin.x, origin.y);
}

//==============================================================================
/** The lit edge. `edge` transparent = plain glass; otherwise the edge is that
    colour (selected, playing, queued) and keeps its full strength. */
inline void rim (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength = 1.0f,
                 juce::Colour edge = juce::Colours::transparentBlack, float thickness = 1.0f)
{
    if (r.isEmpty()) return;
    if (! edge.isTransparent())
    {
        g.setColour (edge);
        g.drawRoundedRectangle (r, radius, thickness);
        done (g);
        return;
    }
    juce::ColourGradient grad (juce::Colours::white.withAlpha (0.34f * strength), 0.0f, r.getY(),
                               juce::Colours::white.withAlpha (0.15f * strength), 0.0f, r.getBottom(), false);
    grad.addColour (0.45, juce::Colours::white.withAlpha (0.085f * strength));
    g.setGradientFill (grad);
    g.drawRoundedRectangle (r, radius, thickness);
    done (g);
}

/** Light from above, over whatever has been filled already. */
inline void sheen (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength = 1.0f)
{
    if (r.isEmpty()) return;
    juce::ColourGradient grad (juce::Colours::white.withAlpha (0.16f * strength), 0.0f, r.getY(),
                               juce::Colours::white.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.55f, false);
    grad.addColour (0.35, juce::Colours::white.withAlpha (0.055f * strength));
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, radius);
    done (g);
}

/** A pane: see-through body, sheen and edge. `tint` transparent = clear glass. */
inline void pane (juce::Graphics& g, juce::Rectangle<float> r, float radius,
                  juce::Colour tint = juce::Colours::transparentBlack, bool hover = false,
                  juce::Colour edge = juce::Colours::transparentBlack, float edgeThickness = 1.0f)
{
    if (r.isEmpty()) return;
    g.setColour (juce::Colour (0xffb9b4ff).withAlpha (hover ? 0.115f : 0.068f));
    g.fillRoundedRectangle (r, radius);
    if (! tint.isTransparent()) { g.setColour (tint); g.fillRoundedRectangle (r, radius); }
    // a big pane gets a thin band of light, not half a screen of haze
    const auto lit = r.getHeight() > 120.0f ? 0.45f : 0.8f;
    sheen (g, r, radius, lit);
    rim (g, r.reduced (edgeThickness * 0.5f), radius, hover ? 1.25f : 0.9f, edge, edgeThickness);
}

/** A recess: the tray the decks sit in, a text field, a track. */
inline void well (juce::Graphics& g, juce::Rectangle<float> r, float radius, float depth = 0.34f)
{
    if (r.isEmpty()) return;
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (juce::jmin (1.0f, depth * 1.35f)), 0.0f, r.getY(),
                                             juce::Colours::black.withAlpha (depth * 0.75f), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.075f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    done (g);
}

/** A full-width bar (header, status bar, dock title): clear glass with a lit
    line along the edge that meets the content. */
inline void bar (juce::Graphics& g, juce::Rectangle<int> r, bool lineAtBottom = true)
{
    if (r.isEmpty()) return;
    const auto f = r.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.085f), 0.0f, f.getY(),
                                             juce::Colours::white.withAlpha (0.035f), 0.0f, f.getBottom(), false));
    g.fillRect (f);
    g.setColour (juce::Colours::white.withAlpha (0.11f));
    g.fillRect (lineAtBottom ? f.withTop (f.getBottom() - 1.0f) : f.withHeight (1.0f));
    done (g);
}

/** True for the app's dark neutral fills: those become clear glass, and a real
    colour (play green, the accent, a warning) keeps its colour. */
inline bool isNeutral (juce::Colour c) { return c.getBrightness() < 0.33f; }

/** A key: clear glass for a neutral fill, coloured glass for a colour. */
inline void key (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill, bool over, bool down)
{
    if (r.isEmpty() || fill.isTransparent()) return;
    if (isNeutral (fill))
    {
        const float lift = down ? 0.055f : over ? 0.175f : 0.115f;
        // a dark tinted fill (a dimmed accent) keeps a breath of its own hue
        g.setColour (fill.withMultipliedBrightness (1.7f).withAlpha (0.30f * fill.getFloatAlpha()));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colour (0xffc9c5ff).withAlpha (lift * fill.getFloatAlpha()));
        g.fillRoundedRectangle (r, radius);
    }
    else
    {
        auto c = over ? fill.brighter (0.10f) : fill;
        if (down) c = c.darker (0.20f);
        g.setGradientFill (juce::ColourGradient (c.brighter (0.14f), 0.0f, r.getY(), c.darker (0.16f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
    }
    if (! down) sheen (g, r, radius, over ? 1.15f : 0.9f);
    rim (g, r, radius, down ? 0.55f : over ? 1.35f : 1.05f);
}

/** The corner a control of this height wears: rounder than before, never a
    full capsule, so a row of keys still reads as keys. */
inline float keyRadius (float height) { return juce::jlimit (4.0f, 11.0f, height * 0.36f); }

/** Artwork drawn on black, with the black lifted off: each pixel's own light
    becomes its opacity, so it sits on the glass without a box around it. */
inline juce::Image liftOffBlack (const juce::Image& source)
{
    if (! source.isValid()) return source;
    auto out = source.convertedToFormat (juce::Image::ARGB);
    out.duplicateIfShared();
    juce::Image::BitmapData px (out, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < out.getHeight(); ++y)
        for (int x = 0; x < out.getWidth(); ++x)
        {
            const auto c = px.getPixelColour (x, y);
            const float light = juce::jmax (c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue());
            const float a = juce::jlimit (0.0f, 1.0f, (light - 0.045f) / 0.955f);   // the artwork's black is not quite zero
            px.setPixelColour (x, y, a <= 0.0f ? juce::Colours::transparentBlack
                                               : juce::Colour::fromFloatRGBA (juce::jmin (1.0f, c.getFloatRed() / light), juce::jmin (1.0f, c.getFloatGreen() / light),
                                                                              juce::jmin (1.0f, c.getFloatBlue() / light), a * c.getFloatAlpha()));
        }
    return out;
}

/** A drop-down, in both of the app's styles. */
inline void combo (juce::Graphics& g, int width, int height, bool down, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    const float radius = keyRadius (r.getHeight());
    key (g, r, radius, box.findColour (juce::ComboBox::backgroundColourId), box.isMouseOver (true), down);
    if (box.hasKeyboardFocus (true)) rim (g, r, radius, 1.0f, box.findColour (juce::ComboBox::focusedOutlineColourId));

    const float cx = r.getRight() - 13.0f, cy = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
    arrow.lineTo (cx, cy + 2.0f);
    arrow.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (box.findColour (juce::ComboBox::textColourId).withAlpha (box.isEnabled() ? 0.75f : 0.3f));
    g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace ezglass
