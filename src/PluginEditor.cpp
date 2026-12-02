#include "PluginEditor.h"
#include "BinaryData.h"
#include <algorithm>
#include <cmath>

namespace {

using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::PathStrokeType;
using juce::String;
using Rectf = juce::Rectangle<float>;

constexpr float kW = 1200.0f;
constexpr float kH = 820.0f;

// ============================================================================
// Design tokens (Dark: espresso walnut, Light: warm parchment)
// ============================================================================

struct Palette
{
    Colour bg, surface, surface2, raised, raisedHi, well;
    Colour border, borderStrong;
    Colour ink, ink2, ink3;
    Colour accent, accentHi, accentInk, accentSoft;
    Colour knobTop, knobBot, knobTrack;
    Colour neoHi, neoLo, neoRim, neoInsetLo, neoInsetHi;
    Colour ok, warn, bad, overlay;
    Colour laneEven, laneOdd, rulerBg, keyWhite, keyBlack;
    Colour asSung, refLine, resLine, regFill, regStroke, playhead;
    Colour miniKeyW, miniKeyWOff, miniKeyB, miniKeyShadow;

    static Palette dark()
    {
        return {
            Colour(0xff181512), Colour(0xff1f1b18), Colour(0xff24201c), Colour(0xff25201c), Colour(0xff2d2722), Colour(0xff15120f),
            Colour(0x14f2ece4), Colour(0x24f2ece4),
            Colour(0xfff2ece4), Colour(0xffa89f95), Colour(0xff7c7369),
            Colour(0xffd13f3f), Colour(0xffe05050), Colour(0xfffcfaf6), Colour(0x29d13f3f),
            Colour(0xff2c2722), Colour(0xff1b1714), Colour(0x1cf2ece4),
            Colour(0x0bfff6ec), Colour(0x8c050302), Colour(0x0dfff6ec), Colour(0x99050302), Colour(0x0afff6ec),
            Colour(0xff62b884), Colour(0xffd9a452), Colour(0xffe05252), Colour(0xc715120f),
            Colour(0xff191613), Colour(0xff15120f), Colour(0xff1f1b18), Colour(0xffddd5c9), Colour(0xff231e1a),
            Colour(0x73f2ece4), Colour(0xffe04f4f), Colour(0xfff5efe6), Colour(0x38d13f3f), Colour(0xffe04f4f), Colour(0xffe04f4f),
            Colour(0xffdfd7cb), Colour(0xff665e55), Colour(0xff241f1b), Colour(0x47000000)
        };
    }

    static Palette light()
    {
        return {
            Colour(0xffede5d9), Colour(0xfff5efe6), Colour(0xffefe7db), Colour(0xfff7f2ea), Colour(0xfffbf8f3), Colour(0xffeae1d4),
            Colour(0x17483726), Colour(0x29483726),
            Colour(0xff231d18), Colour(0xff665c53), Colour(0xff8c8176),
            Colour(0xffbf3030), Colour(0xffab2727), Colour(0xfffcfaf6), Colour(0x24bf3030),
            Colour(0xfffdfbf7), Colour(0xffe6ddd0), Colour(0x1f483726),
            Colour(0xd9fffdf9), Colour(0x24483726), Colour(0xb8ffffff), Colour(0x28483726), Colour(0xd9fffdf9),
            Colour(0xff3a8f5e), Colour(0xffc4872b), Colour(0xffb02525), Colour(0xd1ede5d9),
            Colour(0xfff2ebe0), Colour(0xffebe2d5), Colour(0xfff5efe6), Colour(0xfffcfaf6), Colour(0xff2d2621),
            Colour(0x61231d18), Colour(0xffbf3030), Colour(0xff231d18), Colour(0x29bf3030), Colour(0xffbf3030), Colour(0xffbf3030),
            Colour(0xfffcfaf6), Colour(0xffd5ccc0), Colour(0xff2e2722), Colour(0x24483726)
        };
    }

    static Palette mix(const Palette& a, const Palette& b, float t)
    {
        auto m = [t](Colour x, Colour y) { return x.interpolatedWith(y, t); };
        return {
            m(a.bg, b.bg), m(a.surface, b.surface), m(a.surface2, b.surface2), m(a.raised, b.raised), m(a.raisedHi, b.raisedHi), m(a.well, b.well),
            m(a.border, b.border), m(a.borderStrong, b.borderStrong),
            m(a.ink, b.ink), m(a.ink2, b.ink2), m(a.ink3, b.ink3),
            m(a.accent, b.accent), m(a.accentHi, b.accentHi), m(a.accentInk, b.accentInk), m(a.accentSoft, b.accentSoft),
            m(a.knobTop, b.knobTop), m(a.knobBot, b.knobBot), m(a.knobTrack, b.knobTrack),
            m(a.neoHi, b.neoHi), m(a.neoLo, b.neoLo), m(a.neoRim, b.neoRim), m(a.neoInsetLo, b.neoInsetLo), m(a.neoInsetHi, b.neoInsetHi),
            m(a.ok, b.ok), m(a.warn, b.warn), m(a.bad, b.bad), m(a.overlay, b.overlay),
            m(a.laneEven, b.laneEven), m(a.laneOdd, b.laneOdd), m(a.rulerBg, b.rulerBg), m(a.keyWhite, b.keyWhite), m(a.keyBlack, b.keyBlack),
            m(a.asSung, b.asSung), m(a.refLine, b.refLine), m(a.resLine, b.resLine), m(a.regFill, b.regFill), m(a.regStroke, b.regStroke), m(a.playhead, b.playhead),
            m(a.miniKeyW, b.miniKeyW), m(a.miniKeyWOff, b.miniKeyWOff), m(a.miniKeyB, b.miniKeyB), m(a.miniKeyShadow, b.miniKeyShadow)
        };
    }
};

// ============================================================================
// Typography & helpers (100% offline embedded fonts, sentence case)
// ============================================================================

juce::Typeface::Ptr makeFace(const void* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor(data, (size_t) size);
}

juce::Font serif(float h)
{
    static auto tf = makeFace(BinaryData::DMSerifDisplayRegular_ttf, BinaryData::DMSerifDisplayRegular_ttfSize);
    return juce::Font(juce::FontOptions(tf)).withHeight(h);
}

juce::Font sans(float h, bool medium = false)
{
    static auto reg = makeFace(BinaryData::DMSansRegular_ttf, BinaryData::DMSansRegular_ttfSize);
    static auto med = makeFace(BinaryData::DMSansMedium_ttf, BinaryData::DMSansMedium_ttfSize);
    return juce::Font(juce::FontOptions(medium ? med : reg)).withHeight(h);
}

juce::Font mono(float h, bool medium = false)
{
    static auto reg = makeFace(BinaryData::DMMonoRegular_ttf, BinaryData::DMMonoRegular_ttfSize);
    static auto med = makeFace(BinaryData::DMMonoMedium_ttf, BinaryData::DMMonoMedium_ttfSize);
    return juce::Font(juce::FontOptions(medium ? med : reg)).withHeight(h);
}

inline float approach(float cur, float target, float dt, float rate)
{
    return cur + (target - cur) * (1.0f - std::exp(-rate * dt));
}

inline double nowSec() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

String noteName(int m)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return String(n[((m % 12) + 12) % 12]) + String(m / 12 - 1);
}

bool isBlackKey(int m)
{
    const int pc = ((m % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

String timeText(double s)
{
    if (s < 0.0) s = 0.0;
    const int mins = (int) (s / 60.0);
    const double secs = std::fmod(s, 60.0);
    return String(mins) + ":" + (secs < 10.0 ? "0" : "") + String(secs, 1);
}

// ============================================================================
// Neumorphic drawing primitives (single top-left neutral light source)
// ============================================================================

void drawOuterNeoShadow(Graphics& g, Rectf r, float radius, const Palette& pal, bool large = true)
{
    const int steps = large ? 4 : 2;
    for (int i = steps; i >= 1; --i)
    {
        const float k = (float) i / (float) steps;
        const float alphaHi = (1.0f - k * 0.65f) * (large ? 0.45f : 0.40f);
        const float alphaLo = (1.0f - k * 0.65f) * (large ? 0.55f : 0.48f);
        const float dHi = large ? (1.0f + k * 2.5f) : (0.8f + k * 1.2f);
        const float dLo = large ? (1.5f + k * 3.5f) : (1.0f + k * 1.6f);
        g.setColour(pal.neoHi.withMultipliedAlpha(alphaHi));
        g.fillRoundedRectangle(r.translated(-dHi, -dHi), radius);
        g.setColour(pal.neoLo.withMultipliedAlpha(alphaLo));
        g.fillRoundedRectangle(r.translated(dLo, dLo * 1.15f), radius);
    }
}

void drawOuterEllipseShadow(Graphics& g, Rectf r, const Palette& pal, float scale = 1.0f)
{
    for (int i = 3; i >= 1; --i)
    {
        const float k = (float) i / 3.0f;
        const float d = (1.0f + k * 2.0f) * scale;
        g.setColour(pal.neoHi.withMultipliedAlpha((1.0f - k * 0.6f) * 0.42f));
        g.fillEllipse(r.translated(-d, -d));
        g.setColour(pal.neoLo.withMultipliedAlpha((1.0f - k * 0.6f) * 0.52f));
        g.fillEllipse(r.translated(d, d * 1.15f));
    }
}

void drawNeoCardSurface(Graphics& g, Rectf r, float radius, const Palette& pal)
{
    g.setColour(pal.surface);
    g.fillRoundedRectangle(r, radius);
    // Subtle 1px top-left inner rim
    g.saveState();
    Path clip;
    clip.addRoundedRectangle(r, radius);
    g.reduceClipRegion(clip);
    g.setColour(pal.neoRim);
    g.drawRoundedRectangle(r.translated(0.8f, 0.8f), radius, 1.0f);
    g.restoreState();
    // Hairline border
    g.setColour(pal.border);
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
}

void drawNeoRaised(Graphics& g, Rectf r, float radius, Colour fill, const Palette& pal,
                   bool pressed, bool isAccent, bool drawShadow = true, float alpha = 1.0f)
{
    if (drawShadow && !pressed)
    {
        const float d = 1.6f;
        g.setColour(pal.neoHi.withMultipliedAlpha(0.55f * alpha));
        g.fillRoundedRectangle(r.translated(-d, -d), radius);
        g.setColour(pal.neoLo.withMultipliedAlpha(0.60f * alpha));
        g.fillRoundedRectangle(r.translated(d, d * 1.25f), radius);
    }

    g.setColour(fill.withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(r, radius);

    g.saveState();
    Path clip;
    clip.addRoundedRectangle(r, radius);
    g.reduceClipRegion(clip);

    if (pressed)
    {
        g.setColour(pal.neoInsetLo.withMultipliedAlpha(0.75f * alpha));
        g.drawRoundedRectangle(r.translated(1.5f, 1.5f), radius, 2.0f);
        g.setColour(pal.neoInsetHi.withMultipliedAlpha(0.60f * alpha));
        g.drawRoundedRectangle(r.translated(-1.0f, -1.0f), radius, 1.5f);
    }
    else if (isAccent)
    {
        g.setColour(Colour(0x3dffffff).withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(r.translated(0.8f, 0.8f), radius, 1.0f);
        g.setColour(Colour(0x381a1310).withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(r.translated(-0.8f, -0.8f), radius, 1.0f);
    }
    else
    {
        g.setColour(pal.neoRim.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(r.translated(0.8f, 0.8f), radius, 1.0f);
    }
    g.restoreState();

    if (!isAccent)
    {
        g.setColour(pal.border.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
    }
}

void drawNeoInset(Graphics& g, Rectf r, float radius, Colour fill, const Palette& pal, float alpha = 1.0f)
{
    g.setColour(fill.withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(r, radius);

    g.saveState();
    Path clip;
    clip.addRoundedRectangle(r, radius);
    g.reduceClipRegion(clip);
    g.setColour(pal.neoInsetLo.withMultipliedAlpha(0.85f * alpha));
    g.drawRoundedRectangle(r.translated(1.6f, 1.6f), radius, 2.2f);
    g.setColour(pal.neoInsetHi.withMultipliedAlpha(0.75f * alpha));
    g.drawRoundedRectangle(r.translated(-1.2f, -1.2f), radius, 1.6f);
    g.restoreState();

    g.setColour(pal.border.withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
}

void drawNeoInsetCircle(Graphics& g, Rectf r, Colour fill, const Palette& pal, float alpha = 1.0f)
{
    g.setColour(fill.withMultipliedAlpha(alpha));
    g.fillEllipse(r);

    g.saveState();
    Path clip;
    clip.addEllipse(r);
    g.reduceClipRegion(clip);
    g.setColour(pal.neoInsetLo.withMultipliedAlpha(0.85f * alpha));
    g.drawEllipse(r.translated(1.5f, 1.5f), 2.2f);
    g.setColour(pal.neoInsetHi.withMultipliedAlpha(0.75f * alpha));
    g.drawEllipse(r.translated(-1.2f, -1.2f), 1.6f);
    g.restoreState();
}

// ============================================================================
// Animation timer (runs only while animating)
// ============================================================================

class AnimTimer : private juce::Timer
{
public:
    void startAnim()
    {
        if (!isTimerRunning())
        {
            last = nowSec();
            startTimerHz(60);
        }
    }
protected:
    virtual bool stepAnim(float dt) = 0;
    ~AnimTimer() override = default;
private:
    void timerCallback() override
    {
        const double n = nowSec();
        const float dt = (float) juce::jlimit(0.0, 0.05, n - last);
        last = n;
        if (!stepAnim(dt)) stopTimer();
    }
    double last = 0.0;
};

// ============================================================================
// Unified 16px line icons (1.5px stroke)
// ============================================================================

void drawUploadIcon(Graphics& g, Rectf r, Colour c)
{
    Path p;
    const float cx = r.getCentreX(), cy = r.getCentreY();
    p.startNewSubPath(cx, cy + 1.5f);
    p.lineTo(cx, cy - 5.0f);
    p.startNewSubPath(cx - 3.2f, cy - 2.0f);
    p.lineTo(cx, cy - 5.2f);
    p.lineTo(cx + 3.2f, cy - 2.0f);
    p.startNewSubPath(cx - 5.2f, cy + 1.5f);
    p.lineTo(cx - 5.2f, cy + 4.2f);
    p.lineTo(cx + 5.2f, cy + 4.2f);
    p.lineTo(cx + 5.2f, cy + 1.5f);
    g.setColour(c);
    g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void drawPowerGlyph(Graphics& g, Rectf r, Colour c)
{
    const float cx = r.getCentreX(), cy = r.getCentreY();
    const float rad = 5.0f;
    Path arc;
    arc.addCentredArc(cx, cy, rad, rad, 0.0f, 0.55f, juce::MathConstants<float>::twoPi - 0.55f, true);
    g.setColour(c);
    g.strokePath(arc, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    g.drawLine(cx, cy - rad - 1.2f, cx, cy - 0.5f, 1.5f);
}

void drawLockToolIcon(Graphics& g, int idx, Rectf r, Colour c)
{
    const float cx = r.getCentreX(), cy = r.getCentreY();
    g.setColour(c);
    Path p;
    switch (idx)
    {
        case 0: // Select pointer
            p.startNewSubPath(cx - 3.5f, cy - 4.5f);
            p.lineTo(cx + 4.0f, cy + 0.5f);
            p.lineTo(cx + 0.5f, cy + 1.4f);
            p.lineTo(cx - 1.2f, cy + 4.8f);
            p.closeSubPath();
            break;
        case 1: // Pitch arrows
            p.startNewSubPath(cx, cy - 5.0f); p.lineTo(cx, cy + 5.0f);
            p.startNewSubPath(cx - 2.5f, cy - 2.5f); p.lineTo(cx, cy - 5.0f); p.lineTo(cx + 2.5f, cy - 2.5f);
            p.startNewSubPath(cx - 2.5f, cy + 2.5f); p.lineTo(cx, cy + 5.0f); p.lineTo(cx + 2.5f, cy + 2.5f);
            break;
        case 2: // Vibrato wave
            p.startNewSubPath(cx - 6.0f, cy);
            p.cubicTo(cx - 4.0f, cy - 5.0f, cx - 2.0f, cy - 5.0f, cx, cy);
            p.cubicTo(cx + 2.0f, cy + 5.0f, cx + 4.0f, cy + 5.0f, cx + 6.0f, cy);
            break;
        case 3: // Drift
            p.startNewSubPath(cx - 5.0f, cy + 3.5f);
            p.cubicTo(cx - 1.0f, cy + 3.5f, cx + 1.0f, cy - 3.5f, cx + 5.0f, cy - 3.5f);
            break;
        case 4: // Formant bars
            p.startNewSubPath(cx - 4.5f, cy - 3.5f); p.lineTo(cx + 4.5f, cy - 3.5f);
            p.startNewSubPath(cx - 2.5f, cy);        p.lineTo(cx + 2.5f, cy);
            p.startNewSubPath(cx - 4.5f, cy + 3.5f); p.lineTo(cx + 4.5f, cy + 3.5f);
            break;
        case 5: // Level
            p.startNewSubPath(cx - 4.5f, cy + 2.0f); p.lineTo(cx - 4.5f, cy + 4.5f);
            p.startNewSubPath(cx - 1.5f, cy);        p.lineTo(cx - 1.5f, cy + 4.5f);
            p.startNewSubPath(cx + 1.5f, cy - 2.5f); p.lineTo(cx + 1.5f, cy + 4.5f);
            p.startNewSubPath(cx + 4.5f, cy - 4.5f); p.lineTo(cx + 4.5f, cy + 4.5f);
            break;
        case 6: // Timing
            p.startNewSubPath(cx - 5.0f, cy); p.lineTo(cx + 5.0f, cy);
            p.startNewSubPath(cx - 2.5f, cy - 2.5f); p.lineTo(cx - 5.0f, cy); p.lineTo(cx - 2.5f, cy + 2.5f);
            p.startNewSubPath(cx + 2.5f, cy - 2.5f); p.lineTo(cx + 5.0f, cy); p.lineTo(cx + 2.5f, cy + 2.5f);
            break;
        default: // Split
            p.addEllipse(cx - 4.8f, cy + 1.8f, 3.0f, 3.0f);
            p.addEllipse(cx + 1.8f, cy + 1.8f, 3.0f, 3.0f);
            p.startNewSubPath(cx - 2.4f, cy + 2.2f); p.lineTo(cx + 3.5f, cy - 4.5f);
            p.startNewSubPath(cx + 2.4f, cy + 2.2f); p.lineTo(cx - 3.5f, cy - 4.5f);
            break;
    }
    g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

// ============================================================================
// Controls: Neumorphic buttons, switches, power button, theme toggle
// ============================================================================

class NeoButton : public juce::Button, private AnimTimer
{
public:
    enum class Style { Raised, PillAccent, PillNeutral };

    NeoButton(const Palette& p, const String& text, Style st, bool withUploadIcon = false)
        : juce::Button(text), pal(p), style(st), uploadIcon(withUploadIcon)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setStyle(Style st)
    {
        if (style != st) { style = st; repaint(); }
    }

    void paintButton(Graphics& g, bool, bool) override
    {
        const float en = isEnabled() ? 1.0f : 0.45f;
        const auto r = getLocalBounds().toFloat().reduced(2.0f);
        const bool isAccent = (style == Style::PillAccent);
        const bool isPill = (style == Style::PillAccent || style == Style::PillNeutral);
        const float rad = isPill ? r.getHeight() * 0.5f : 10.0f;
        const bool pressed = isDown() && isEnabled();

        Colour fill = isAccent ? pal.accent.interpolatedWith(pal.accentHi, hover)
                               : pal.raised.interpolatedWith(pal.raisedHi, hover);
        if (pressed && !isAccent) fill = pal.surface2;
        if (!isEnabled()) fill = pal.well;

        drawNeoRaised(g, r, rad, fill, pal, pressed, isAccent && isEnabled(), isEnabled(), en);

        Colour textC = isAccent ? pal.accentInk : pal.ink;
        if (!isEnabled()) textC = pal.ink3;
        g.setColour(textC.withMultipliedAlpha(en));
        g.setFont(sans(12.5f, true));

        if (uploadIcon)
        {
            const float iconW = 16.0f;
            const float gap = 6.0f;
            const float tw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), getButtonText());
            const float startX = r.getCentreX() - (iconW + gap + tw) * 0.5f;
            drawUploadIcon(g, Rectf(startX, r.getCentreY() - 8.0f, iconW, 16.0f), textC.withMultipliedAlpha(en));
            g.drawText(getButtonText(), Rectf(startX + iconW + gap, r.getY(), tw + 4.0f, r.getHeight()), juce::Justification::centredLeft);
        }
        else
        {
            g.drawText(getButtonText(), r, juce::Justification::centred);
        }
    }

    void buttonStateChanged() override { startAnim(); }
    void enablementChanged() override { juce::Button::enablementChanged(); repaint(); }

private:
    bool stepAnim(float dt) override
    {
        const float tgt = (isOver() && isEnabled()) ? 1.0f : 0.0f;
        hover = approach(hover, tgt, dt, 18.0f);
        repaint();
        return std::fabs(hover - tgt) > 0.01f;
    }

    const Palette& pal;
    Style style;
    bool uploadIcon = false;
    float hover = 0.0f;
};

class PowerButton : public juce::Button, private AnimTimer
{
public:
    explicit PowerButton(const Palette& p, bool lockedSoon = false)
        : juce::Button("power"), pal(p), locked(lockedSoon)
    {
        setClickingTogglesState(!locked);
        setMouseCursor(locked ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(Graphics& g, bool, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced(2.0f);
        if (locked)
        {
            g.setColour(pal.raised.withAlpha(0.4f));
            g.fillEllipse(r);
            g.setColour(pal.border.withMultipliedAlpha(0.7f));
            g.drawEllipse(r.reduced(0.5f), 1.0f);
            drawPowerGlyph(g, r, pal.ink3.withAlpha(0.45f));
            return;
        }

        const bool on = getToggleState();
        const bool down = isDown();
        if (!down) drawOuterEllipseShadow(g, r, pal, 0.55f);

        const Colour fill = on ? pal.accent.interpolatedWith(pal.accentHi, hover * 0.5f)
                               : pal.raised.interpolatedWith(pal.raisedHi, hover * 0.5f);
        g.setColour(fill);
        g.fillEllipse(r);

        if (on)
        {
            g.setColour(Colour(0x3dffffff));
            g.drawEllipse(r.reduced(0.8f), 1.0f);
        }
        else
        {
            g.setColour(hover > 0.1f ? pal.accent.interpolatedWith(pal.border, 1.0f - hover) : pal.border);
            g.drawEllipse(r.reduced(0.5f), 1.0f);
        }

        drawPowerGlyph(g, r, on ? pal.accentInk : pal.ink2);
    }

    void buttonStateChanged() override { if (!locked) startAnim(); }
    void clicked() override { if (!locked) startAnim(); }

private:
    bool stepAnim(float dt) override
    {
        const float tgt = isOver() ? 1.0f : 0.0f;
        hover = approach(hover, tgt, dt, 18.0f);
        repaint();
        return std::fabs(hover - tgt) > 0.01f;
    }

    const Palette& pal;
    bool locked = false;
    float hover = 0.0f;
};

class TransportButton : public juce::Button, private AnimTimer
{
public:
    enum class Kind { Rewind, PlayPause };

    TransportButton(const Palette& p, Kind k) : juce::Button("transport"), pal(p), kind(k)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setPlayingState(bool p)
    {
        if (playing != p) { playing = p; repaint(); }
    }

    void paintButton(Graphics& g, bool, bool) override
    {
        const bool en = isEnabled();
        const auto r = getLocalBounds().toFloat().reduced(2.0f);
        const bool down = isDown() && en;

        if (kind == Kind::Rewind)
        {
            if (!down) drawOuterEllipseShadow(g, r, pal, 0.55f);
            g.setColour((down ? pal.surface2 : pal.raised.interpolatedWith(pal.raisedHi, hover)).withMultipliedAlpha(en ? 1.0f : 0.45f));
            g.fillEllipse(r);
            g.setColour(pal.border.withMultipliedAlpha(en ? 1.0f : 0.45f));
            g.drawEllipse(r.reduced(0.5f), 1.0f);

            const float cx = r.getCentreX(), cy = r.getCentreY();
            g.setColour((en ? pal.ink : pal.ink3));
            g.fillRoundedRectangle(cx - 4.5f, cy - 4.2f, 1.8f, 8.4f, 0.8f);
            Path tri;
            tri.addTriangle(cx + 4.5f, cy - 4.2f, cx + 4.5f, cy + 4.2f, cx - 1.5f, cy);
            g.fillPath(tri);
            return;
        }

        // PlayPause
        if (!down) drawOuterEllipseShadow(g, r, pal, 0.65f);
        const Colour fill = !en ? pal.well
                          : playing ? pal.ink.interpolatedWith(pal.ink2, hover * 0.25f)
                          : pal.accent.interpolatedWith(pal.accentHi, hover);
        g.setColour(fill);
        g.fillEllipse(r);
        if (!playing && en)
        {
            g.setColour(Colour(0x3dffffff));
            g.drawEllipse(r.reduced(0.8f), 1.0f);
        }
        else
        {
            g.setColour(pal.border);
            g.drawEllipse(r.reduced(0.5f), 1.0f);
        }

        const float cx = r.getCentreX(), cy = r.getCentreY();
        g.setColour(!en ? pal.ink3 : (playing ? pal.surface : pal.accentInk));
        if (playing)
        {
            g.fillRoundedRectangle(cx - 4.0f, cy - 4.5f, 2.8f, 9.0f, 1.0f);
            g.fillRoundedRectangle(cx + 1.2f, cy - 4.5f, 2.8f, 9.0f, 1.0f);
        }
        else
        {
            Path tri;
            tri.addTriangle(cx - 3.2f, cy - 4.8f, cx - 3.2f, cy + 4.8f, cx + 5.0f, cy);
            g.fillPath(tri);
        }
    }

    void buttonStateChanged() override { startAnim(); }
    void enablementChanged() override { juce::Button::enablementChanged(); repaint(); }

private:
    bool stepAnim(float dt) override
    {
        const float tgt = (isOver() && isEnabled()) ? 1.0f : 0.0f;
        hover = approach(hover, tgt, dt, 18.0f);
        repaint();
        return std::fabs(hover - tgt) > 0.01f;
    }

    const Palette& pal;
    Kind kind;
    bool playing = false;
    float hover = 0.0f;
};

class NeoSwitch : public juce::Button, private AnimTimer
{
public:
    NeoSwitch(const Palette& p, const String& text, bool lockedSoon = false)
        : juce::Button(text), pal(p), locked(lockedSoon)
    {
        setClickingTogglesState(!locked);
        setMouseCursor(locked ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    }

    void snap() { pos = getToggleState() ? 1.0f : 0.0f; repaint(); }

    void paintButton(Graphics& g, bool, bool) override
    {
        if (!locked && std::fabs(pos - (getToggleState() ? 1.0f : 0.0f)) > 0.005f) startAnim();
        const float alpha = locked ? 0.38f : 1.0f;
        const auto b = getLocalBounds().toFloat();
        const float tw = 32.0f, th = 18.0f;
        Rectf track(b.getX(), b.getCentreY() - th * 0.5f, tw, th);

        const Colour trackFill = pal.well.interpolatedWith(pal.accent, pos);
        if (locked)
        {
            g.setColour(pal.well.withMultipliedAlpha(alpha));
            g.fillRoundedRectangle(track, th * 0.5f);
            g.setColour(pal.border.withMultipliedAlpha(alpha));
            g.drawRoundedRectangle(track.reduced(0.5f), th * 0.5f, 1.0f);
        }
        else
        {
            drawNeoInset(g, track, th * 0.5f, trackFill, pal, 1.0f);
        }

        const float kr = 6.0f;
        const float cx = track.getX() + 3.0f + kr + pos * (tw - 6.0f - 2.0f * kr);
        const float cy = track.getCentreY();
        Rectf knobR(cx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
        if (!locked && pos < 0.5f) drawOuterEllipseShadow(g, knobR, pal, 0.4f);
        g.setColour((pos > 0.5f ? pal.accentInk : pal.raisedHi).withMultipliedAlpha(alpha));
        g.fillEllipse(knobR);

        g.setColour((pos > 0.5f ? pal.ink : pal.ink2.interpolatedWith(pal.ink, hover * 0.6f)).withMultipliedAlpha(alpha));
        g.setFont(sans(12.0f));
        g.drawText(getButtonText(), b.withTrimmedLeft(tw + 8.0f), juce::Justification::centredLeft, true);
    }

    void buttonStateChanged() override { if (!locked) startAnim(); }
    void clicked() override { if (!locked) startAnim(); }

private:
    bool stepAnim(float dt) override
    {
        const float t = getToggleState() ? 1.0f : 0.0f;
        const float h = isOver() ? 1.0f : 0.0f;
        pos = approach(pos, t, dt, 22.0f);
        hover = approach(hover, h, dt, 18.0f);
        repaint();
        return std::fabs(pos - t) > 0.005f || std::fabs(hover - h) > 0.01f;
    }

    const Palette& pal;
    bool locked = false;
    float pos = 0.0f, hover = 0.0f;
};

class ThemeToggle : public juce::Button, private AnimTimer
{
public:
    explicit ThemeToggle(const Palette& p) : juce::Button("theme"), pal(p)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setLight(bool light, bool snap = false)
    {
        target = light ? 1.0f : 0.0f;
        if (snap) pos = target;
        startAnim();
    }

    void paintButton(Graphics& g, bool, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced(1.0f);
        drawNeoInset(g, r, r.getHeight() * 0.5f, pal.well, pal);
        if (hover > 0.02f)
        {
            g.setColour(pal.accent.withAlpha(hover * 0.65f));
            g.drawRoundedRectangle(r.reduced(0.5f), r.getHeight() * 0.5f, 1.0f);
        }

        const float kr = 9.0f;
        const float cx = r.getX() + 3.0f + kr + pos * (r.getWidth() - 6.0f - 2.0f * kr);
        const float cy = r.getCentreY();
        Rectf knobR(cx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
        drawOuterEllipseShadow(g, knobR, pal, 0.5f);
        g.setColour(pal.raisedHi.interpolatedWith(pal.accent, pos));
        g.fillEllipse(knobR);
    }

    void buttonStateChanged() override { startAnim(); }

private:
    bool stepAnim(float dt) override
    {
        const float h = isOver() ? 1.0f : 0.0f;
        pos = approach(pos, target, dt, 18.0f);
        hover = approach(hover, h, dt, 18.0f);
        repaint();
        return std::fabs(pos - target) > 0.004f || std::fabs(hover - h) > 0.01f;
    }

    const Palette& pal;
    float pos = 0.0f, target = 0.0f, hover = 0.0f;
};

// ============================================================================
// Rotary Knob (carved trough + 270 deg red arc + machined matte cap)
// ============================================================================

class Knob : public juce::Slider, private AnimTimer
{
public:
    enum class Style { Normal, Hero, Mini, Inline, Locked };

    Knob(const Palette& p, const String& label, std::function<String(double)> fmt,
         Style st = Style::Normal, bool bip = false, String staticVal = {})
        : pal(p), title(label), format(std::move(fmt)), style(st), bipolar(bip), staticText(std::move(staticVal))
    {
        setSliderStyle(juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters(kStart, kEnd, true);
        setMouseDragSensitivity(st == Style::Hero ? 240 : 180);
        setScrollWheelEnabled(st != Style::Locked);
        setMouseCursor(st == Style::Locked ? juce::MouseCursor::NormalCursor : juce::MouseCursor::UpDownResizeCursor);
        setPopupMenuEnabled(false);
        if (st == Style::Locked) setInterceptsMouseClicks(false, false);
    }

    void snapDisplay() { disp = (float) valueToProportionOfLength(getValue()); }

    void paint(Graphics& g) override
    {
        const bool isLocked = (style == Style::Locked);
        const bool active = isEnabled() && !isLocked;
        const float en = isLocked ? 0.38f : (active ? 1.0f : 0.50f);
        const auto b = getLocalBounds().toFloat();

        if (style == Style::Inline)
        {
            const float dialSz = 30.0f;
            Rectf dialR(b.getX() + 1.0f, b.getCentreY() - dialSz * 0.5f, dialSz, dialSz);
            drawDial(g, dialR, 3.0f, 5.0f, false, en, active);
            auto textR = b.withTrimmedLeft(dialSz + 8.0f);
            g.setColour((active ? pal.ink : pal.ink3).withMultipliedAlpha(1.0f));
            g.setFont(mono(11.0f, true));
            g.drawText(format(valueFromProp()), textR.removeFromTop(textR.getHeight() * 0.5f), juce::Justification::bottomLeft, true);
            g.setColour((active ? pal.ink2 : pal.ink3));
            g.setFont(sans(10.5f));
            g.drawText(title, textR, juce::Justification::topLeft, true);
            return;
        }

        if (style == Style::Hero)
        {
            const float dialSz = 76.0f;
            Rectf dialR(b.getCentreX() - dialSz * 0.5f, b.getY() + 4.0f, dialSz, dialSz);
            drawDial(g, dialR, 4.5f, 9.0f, true, en, active);
            // Centered tabular readout inside hero dial
            g.setColour((active ? pal.ink : pal.ink3));
            g.setFont(mono(13.0f, true));
            g.drawText(staticText.isNotEmpty() ? staticText : format(valueFromProp()), dialR, juce::Justification::centred);
            g.setColour(active ? pal.ink2 : pal.ink3);
            g.setFont(sans(11.5f));
            g.drawText(title, Rectf(b.getX(), dialR.getBottom() + 4.0f, b.getWidth(), 16.0f), juce::Justification::centred, true);
            return;
        }

        const float dialSz = (style == Style::Mini || isLocked) ? 32.0f : 38.0f;
        const float capInset = (style == Style::Mini || isLocked) ? 5.0f : 6.0f;
        Rectf dialR(b.getCentreX() - dialSz * 0.5f, b.getY() + 2.0f, dialSz, dialSz);
        drawDial(g, dialR, 3.0f, capInset, false, en, active);

        const float valY = dialR.getBottom() + 4.0f;
        g.setColour(active ? pal.ink : pal.ink3.withMultipliedAlpha(isLocked ? 1.0f : 0.85f));
        g.setFont(mono(style == Style::Mini || isLocked ? 10.0f : 11.0f));
        g.drawText(staticText.isNotEmpty() ? staticText : format(valueFromProp()),
                   Rectf(b.getX(), valY, b.getWidth(), 14.0f), juce::Justification::centred, true);

        g.setColour(active ? pal.ink2 : pal.ink3);
        g.setFont(sans(style == Style::Mini || isLocked ? 9.5f : 10.5f));
        g.drawText(title, Rectf(b.getX(), valY + 14.0f, b.getWidth(), 14.0f), juce::Justification::centred, true);
    }

    void valueChanged() override { startAnim(); }
    void mouseEnter(const juce::MouseEvent& e) override { juce::Slider::mouseEnter(e); if (style != Style::Locked) startAnim(); }
    void mouseExit(const juce::MouseEvent& e) override { juce::Slider::mouseExit(e); if (style != Style::Locked) startAnim(); }
    void mouseDown(const juce::MouseEvent& e) override { juce::Slider::mouseDown(e); if (style != Style::Locked) startAnim(); }
    void mouseUp(const juce::MouseEvent& e) override { juce::Slider::mouseUp(e); if (style != Style::Locked) startAnim(); }
    void enablementChanged() override { juce::Slider::enablementChanged(); repaint(); }

private:
    void drawDial(Graphics& g, Rectf dialR, float trackW, float capInset, bool hero, float en, bool active)
    {
        const auto c = dialR.getCentre();
        const float R = dialR.getWidth() * 0.5f;
        const float ringR = R - trackW * 0.5f - 0.5f;
        const float a = kStart + disp * (kEnd - kStart);

        // Carved trough
        if (style == Style::Locked)
        {
            g.setColour(pal.well);
            g.fillEllipse(dialR);
        }
        else
        {
            drawNeoInsetCircle(g, dialR, pal.well, pal);
        }

        // 270 deg track
        Path track;
        track.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, kStart, kEnd, true);
        g.setColour(pal.knobTrack.withMultipliedAlpha(en));
        g.strokePath(track, PathStrokeType(trackW, PathStrokeType::curved, PathStrokeType::butt));

        // Crisp studio-red arc (zero glow)
        if (active)
        {
            const float from = bipolar ? (kStart + kEnd) * 0.5f : kStart;
            if (std::fabs(a - from) > 0.01f)
            {
                Path arc;
                arc.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, juce::jmin(from, a), juce::jmax(from, a), true);
                g.setColour(pal.accent);
                g.strokePath(arc, PathStrokeType(trackW, PathStrokeType::curved, PathStrokeType::butt));
            }
        }

        // Machined matte cap
        const Rectf capR = dialR.reduced(capInset);
        if (active) drawOuterEllipseShadow(g, capR, pal, 0.55f);
        g.setGradientFill(juce::ColourGradient(pal.knobTop, capR.getTopLeft(), pal.knobBot, capR.getBottomRight(), false));
        g.fillEllipse(capR);
        g.setColour(pal.border);
        g.drawEllipse(capR.reduced(0.5f), 1.0f);

        // Pointer tick (hero uses accent tick at top edge; smaller knobs use ink tick)
        if (!hero)
        {
            const float capRRad = capR.getWidth() * 0.5f;
            const float p0 = capRRad - (capRRad > 11.0f ? 8.5f : 6.5f);
            const float p1 = capRRad - 2.5f;
            g.setColour(active ? pal.ink : pal.ink3);
            g.drawLine(c.x + std::sin(a) * p0, c.y - std::cos(a) * p0,
                       c.x + std::sin(a) * p1, c.y - std::cos(a) * p1, 2.0f);
        }
        else
        {
            const float capRRad = capR.getWidth() * 0.5f;
            const float p0 = capRRad - 9.0f;
            const float p1 = capRRad - 2.5f;
            g.setColour(active ? pal.accent : pal.ink3);
            g.drawLine(c.x + std::sin(a) * p0, c.y - std::cos(a) * p0,
                       c.x + std::sin(a) * p1, c.y - std::cos(a) * p1, 2.5f);
        }
    }

    double valueFromProp() { return proportionOfLengthToValue(juce::jlimit(0.0, 1.0, (double) disp)); }

    bool stepAnim(float dt) override
    {
        const float tp = (float) valueToProportionOfLength(getValue());
        disp = approach(disp, tp, dt, 26.0f);
        repaint();
        return std::fabs(disp - tp) > 0.0008f;
    }

    const Palette& pal;
    String title;
    std::function<String(double)> format;
    Style style;
    bool bipolar = false;
    String staticText;
    float disp = 0.0f;
    static constexpr float kStart = juce::MathConstants<float>::pi * 1.25f;
    static constexpr float kEnd = juce::MathConstants<float>::pi * 2.75f;
};

// ============================================================================
// Carved NumberBox (Ref start & Nudge — drag, wheel, arrows, double-click edit)
// ============================================================================

class NumberBox : public juce::Component
{
public:
    NumberBox(const Palette& p, juce::RangedAudioParameter& prm, const String& label,
              std::function<String(double)> fmt, std::function<double(const String&)> parse,
              double dragPerPixel, double wheelStep, double clickStep)
        : pal(p), param(prm), title(label), format(std::move(fmt)), parseText(std::move(parse)),
          dragStep(dragPerPixel), wheel(wheelStep), click(clickStep),
          att(prm, [this](float v) { value = v; repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    }

    void paint(Graphics& g) override
    {
        const float en = isEnabled() ? 1.0f : 0.48f;
        const auto b = getLocalBounds().toFloat();
        drawNeoInset(g, b, 10.0f, pal.well, pal, en);
        if (hover > 0.1f || dragging)
        {
            g.setColour((dragging ? pal.accent : pal.borderStrong).withMultipliedAlpha(en));
            g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
        }

        g.setColour(pal.ink2.withMultipliedAlpha(en));
        g.setFont(sans(10.5f));
        g.drawText(title, b.withTrimmedLeft(12.0f).withTrimmedTop(4.0f).withHeight(14.0f), juce::Justification::centredLeft);

        if (!editor)
        {
            g.setColour((dragging ? pal.accent : pal.ink).withMultipliedAlpha(en));
            g.setFont(mono(14.0f, true));
            g.drawText(format(value), b.withTrimmedLeft(12.0f).withTrimmedTop(18.0f).withTrimmedBottom(4.0f).withTrimmedRight(28.0f),
                       juce::Justification::centredLeft);
        }

        auto arrows = b.withTrimmedRight(4.0f).removeFromRight(22.0f).reduced(0.0f, 6.0f);
        g.setColour((hover > 0.1f ? pal.ink : pal.ink3).withMultipliedAlpha(en));
        auto chevron = [&](Rectf r, bool up) {
            Path p;
            const float cx = r.getCentreX(), cy = r.getCentreY();
            const float dy = up ? -2.2f : 2.2f;
            p.startNewSubPath(cx - 3.5f, cy - dy);
            p.lineTo(cx, cy + dy);
            p.lineTo(cx + 3.5f, cy - dy);
            g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        };
        chevron(arrows.removeFromTop(arrows.getHeight() * 0.5f), true);
        chevron(arrows, false);
    }

    void resized() override
    {
        if (editor) editor->setBounds(getLocalBounds().withTrimmedTop(18).withTrimmedLeft(8).withTrimmedRight(26).reduced(0, 2));
    }

    void mouseEnter(const juce::MouseEvent&) override { hover = 1.0f; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = 0.0f; repaint(); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!isEnabled() || editor) return;
        if (e.x > getWidth() - 26)
        {
            const bool up = e.y < getHeight() / 2;
            att.setValueAsCompleteGesture(clampValue(value + (up ? click : -click)));
            return;
        }
        dragging = true;
        startValue = value;
        att.beginGesture();
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragging) return;
        const double k = e.mods.isShiftDown() ? 0.1 : 1.0;
        att.setValueAsPartOfGesture(clampValue(startValue - (double) e.getOffsetFromDragStart().y * dragStep * k));
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging) { dragging = false; att.endGesture(); repaint(); }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!isEnabled() || e.x > getWidth() - 26) return;
        dragging = false;
        beginEdit();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (!isEnabled() || editor) return;
        att.setValueAsCompleteGesture(clampValue(value + (w.deltaY > 0 ? wheel : -wheel)));
    }

private:
    double clampValue(double v) const
    {
        const auto& r = param.getNormalisableRange();
        return (double) r.snapToLegalValue((float) juce::jlimit((double) r.start, (double) r.end, v));
    }

    void beginEdit()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont(mono(14.0f, true));
        editor->setJustification(juce::Justification::centredLeft);
        editor->setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::textColourId, pal.accent);
        editor->setColour(juce::TextEditor::highlightColourId, pal.accentSoft);
        editor->setColour(juce::CaretComponent::caretColourId, pal.accent);
        editor->setText(format(value).retainCharacters("0123456789.-+:"), false);
        editor->setIndents(4, 0);
        addAndMakeVisible(*editor);
        resized();
        editor->onReturnKey = [this]() { commitEdit(true); };
        editor->onEscapeKey = [this]() { commitEdit(false); };
        editor->onFocusLost = [this]() { commitEdit(true); };
        editor->grabKeyboardFocus();
        editor->selectAll();
        repaint();
    }

    void commitEdit(bool apply)
    {
        if (!editor) return;
        const String txt = editor->getText();
        auto dead = std::move(editor);
        editor.reset();
        removeChildComponent(dead.get());
        if (apply) att.setValueAsCompleteGesture(clampValue(parseText(txt)));
        juce::MessageManager::callAsync([d = std::make_shared<std::unique_ptr<juce::TextEditor>>(std::move(dead))]() {});
        repaint();
    }

    const Palette& pal;
    juce::RangedAudioParameter& param;
    String title;
    std::function<String(double)> format;
    std::function<double(const String&)> parseText;
    double dragStep, wheel, click;
    juce::ParameterAttachment att;
    std::unique_ptr<juce::TextEditor> editor;
    double value = 0.0, startValue = 0.0;
    float hover = 0.0f;
    bool dragging = false;
};

// ============================================================================
// Pitch contour helper + Piano-Roll GraphView
// ============================================================================

bool latestHistory(const vc::Engine& e, double playF, float& tgt, float& out)
{
    const int32_t f0 = (int32_t) std::floor(playF);
    for (int d = 0; d < 90; ++d)
        if (f0 - d >= 0 && e.history(f0 - d, tgt, out) && !std::isnan(tgt) && !std::isnan(out)) return true;
    return false;
}

class GraphView : public juce::Component, private AnimTimer
{
public:
    GraphView(VocalContourProcessor& p, const Palette& pl) : proc(p), pal(pl) { startAnim(); }
    ~GraphView() override = default;

    bool showAsSung = true;
    bool showReference = true;
    bool showResult = true;

    double viewStartSec() const { return viewStartFrame * vc::kHop; }
    double viewSpanSec() const { return winFrames * vc::kHop; }
    double playheadSec() const { return playF * vc::kHop; }

    void zoomIn()  { winTarget = juce::jlimit(250.0, 3600.0, winTarget / 1.4); }
    void zoomOut() { winTarget = juce::jlimit(250.0, 3600.0, winTarget * 1.4); }
    void zoomFit()
    {
        manualPan = false;
        const auto info = proc.engine.referenceInfo();
        if (info.plan && info.plan->n > 50)
            winTarget = juce::jlimit(250.0, 3600.0, (double) info.plan->n * 1.15);
        else
            winTarget = 800.0;
    }
    void onRewind()
    {
        manualPan = false;
        playF = 0.0;
        lastTargetF = 0.0;
        anchorF = 0.0;
        anchorTime = nowSec();
        viewStartFrame = 0.0;
        repaint();
    }
    void setManualViewStartSec(double sec)
    {
        manualPan = true;
        viewStartFrame = juce::jmax(0.0, sec / vc::kHop);
        repaint();
    }

    bool hasSelection() const { return selected >= 0 && selected < (int) regs.size(); }
    float selectedPct() const { return hasSelection() ? regs[(size_t) selected].pct : 0.0f; }
    int selectedIndex() const { return selected; }
    const std::vector<VocalContourProcessor::Region>& regions() const { return regs; }
    bool markOpen() const { return markStart >= 0.0; }

    void setSelectedPct(float pct01)
    {
        if (!hasSelection()) return;
        regs[(size_t) selected].pct = juce::jlimit(0.0f, 1.0f, pct01);
        proc.setRegions(regs);
    }

    void removeSelected()
    {
        if (!hasSelection()) return;
        regs.erase(regs.begin() + selected);
        presence.erase(presence.begin() + selected);
        selected = -1;
        commit();
    }

    void toggleMark()
    {
        pull();
        if (!markOpen())
        {
            markStart = playheadSec();
        }
        else
        {
            const double a = markStart, b = playheadSec();
            markStart = -1.0;
            if (std::abs(b - a) >= 0.05)
            {
                regs.push_back({ std::min(a, b), std::max(a, b), 0.0f });
                presence.push_back(0.0f);
                selected = (int) regs.size() - 1;
                commit();
            }
        }
    }

    std::function<void()> onSelectionChanged;

    void resized() override
    {
        auto b = getLocalBounds().toFloat();
        ruler = Rectf(b.getX() + kGutter, b.getY(), b.getWidth() - kGutter, kRuler);
        plot = b;
        plot.removeFromLeft(kGutter);
        plot.removeFromTop(kRuler);
        updateView();
    }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(pal.laneOdd);
        g.fillRect(b);

        const auto info = proc.engine.referenceInfo();
        const float offsetMs = proc.apvts.getRawParameterValue("offset")->load() * 1000.0f
                             + proc.apvts.getRawParameterValue("nudge")->load();
        const int offsetFrames = (int) std::lround(offsetMs / (vc::kHop * 1000.0));
        updateView();

        auto xOf = [&](double frame) { return plot.getX() + (float) ((frame - viewStartFrame) * (double) ppf); };
        auto yOf = [&](float m) { return plot.getY() + plot.getHeight() * (1.0f - (m - yLo) / (yHi - yLo)); };

        // ---- Lanes & Piano Gutter ----
        const float laneH = plot.getHeight() / (yHi - yLo);
        for (int m = (int) std::floor(yLo) - 1; m <= (int) std::ceil(yHi) + 1; ++m)
        {
            const float top = yOf((float) m + 0.5f), bot = yOf((float) m - 0.5f);
            if (bot < plot.getY() - 1.0f || top > plot.getBottom() + 1.0f) continue;
            const float t0 = juce::jmax(top, plot.getY()), b0 = juce::jmin(bot, plot.getBottom());

            g.setColour(isBlackKey(m) ? pal.laneOdd : pal.laneEven);
            g.fillRect(plot.getX(), t0, plot.getWidth(), b0 - t0);

            if (laneH > 7.0f)
            {
                const bool isOct = ((m % 12) + 12) % 12 == 0;
                g.setColour(isOct ? pal.borderStrong : pal.border);
                g.fillRect(plot.getX(), bot - 0.5f, plot.getWidth(), 1.0f);
            }

            // Piano key
            Rectf key(b.getX(), t0, kGutter - 1.0f, b0 - t0);
            if (key.getHeight() > 0.5f)
            {
                const bool blk = isBlackKey(m);
                g.setColour(blk ? pal.keyBlack : pal.keyWhite);
                auto kr = blk ? key.withWidth(key.getWidth() * 0.62f) : key;
                g.fillRect(kr.reduced(0.0f, 0.5f));
                if (!blk && (((m % 12) + 12) % 12 == 0 || laneH > 15.0f))
                {
                    g.setColour(pal.keyBlack.withAlpha(0.75f));
                    g.setFont(mono(9.5f, true));
                    g.drawText(noteName(m), key.withTrimmedRight(6.0f), juce::Justification::centredRight);
                }
            }
        }

        g.setColour(pal.borderStrong);
        g.fillRect(plot.getX() - 1.0f, b.getY(), 1.0f, b.getHeight());

        // ---- Interactive Top Timeline Ruler ----
        {
            g.setColour(pal.rulerBg);
            g.fillRect(ruler);
            g.setColour(hoverRuler || drag == Drag::ScrubRuler ? pal.borderStrong : pal.border);
            g.fillRect(ruler.getX(), ruler.getBottom() - 1.0f, ruler.getWidth(), 1.0f);

            const double s0 = viewStartSec(), span = viewSpanSec();
            const double stepS = span <= 6.5 ? 0.5 : span <= 12.0 ? 1.0 : span <= 24.0 ? 2.0 : span <= 55.0 ? 5.0 : 10.0;
            g.setFont(mono(10.0f));
            for (double s = std::ceil(s0 / stepS) * stepS; s < s0 + span; s += stepS)
            {
                if (s < 0.0) continue;
                const float x = xOf(s / vc::kHop);
                if (x < plot.getX() || x > plot.getRight()) continue;
                g.setColour(pal.border);
                g.fillRect(x - 0.5f, ruler.getBottom() - 5.0f, 1.0f, plot.getBottom() - (ruler.getBottom() - 5.0f));
                g.setColour(hoverRuler || drag == Drag::ScrubRuler ? pal.ink2 : pal.ink3);
                g.drawText(timeText(s), Rectf(x + 4.0f, ruler.getY(), 46.0f, ruler.getHeight() - 2.0f), juce::Justification::centredLeft);
            }
        }

        // ---- Curves, Regions & Playhead (crisp, zero glow) ----
        g.saveState();
        g.reduceClipRegion(plot.toNearestInt());

        auto drawBand = [&](double a, double bb, float presenceAmt, bool sel, bool hov, const String& label) {
            const float xa = secToX(a), xb = secToX(bb);
            const float x0 = juce::jmax(plot.getX(), xa), x1 = juce::jmin(plot.getRight(), xb);
            if (x1 <= x0) return;

            Rectf band(x0, plot.getY() + 2.0f, x1 - x0, plot.getHeight() - 4.0f);
            g.setColour(pal.regFill.withMultipliedAlpha((sel ? 1.25f : hov ? 1.1f : 0.85f) * presenceAmt));
            g.fillRoundedRectangle(band, 4.0f);

            g.setColour(pal.regStroke.withMultipliedAlpha((sel ? 0.95f : hov ? 0.75f : 0.55f) * presenceAmt));
            g.drawRoundedRectangle(band.reduced(0.5f), 4.0f, sel ? 1.5f : 1.0f);

            if (sel || hov)
            {
                const float gy = plot.getCentreY() - 12.0f;
                if (xa >= plot.getX()) g.fillRoundedRectangle(xa - 2.5f, gy, 5.0f, 24.0f, 2.5f);
                if (xb <= plot.getRight()) g.fillRoundedRectangle(xb - 2.5f, gy, 5.0f, 24.0f, 2.5f);
            }

            if (label.isNotEmpty())
            {
                const float cw = 44.0f;
                const float cx = juce::jlimit(x0 + 4.0f, juce::jmax(x0 + 4.0f, x1 - cw - 4.0f), x0 + (x1 - x0) * 0.5f - cw * 0.5f);
                if (x1 - x0 > cw + 8.0f)
                {
                    Rectf chip(cx, plot.getY() + 6.0f, cw, 18.0f);
                    g.setColour((sel ? pal.accent : pal.surface).withMultipliedAlpha(presenceAmt));
                    g.fillRoundedRectangle(chip, 9.0f);
                    g.setColour((sel ? pal.accentInk : pal.ink).withMultipliedAlpha(presenceAmt));
                    g.setFont(mono(10.5f, true));
                    g.drawText(label, chip, juce::Justification::centred);
                }
            }
        };

        for (size_t i = 0; i < regs.size(); ++i)
            drawBand(regs[i].startSec, regs[i].endSec, presence[i], (int) i == selected,
                     (int) i == hoverIdx && drag == Drag::None,
                     String((int) std::round(regs[i].pct * 100.0f)) + " %");

        if (markOpen())
            drawBand(markStart, juce::jmax(markStart, playheadSec()), 0.75f, true, false, {});

        auto strokeSeries = [&](const std::function<float(int)>& get, Colour c, float w, float alpha) {
            Path path;
            bool open = false;
            const int pf0 = std::max(0, (int) std::floor(viewStartFrame) - 1);
            const int pf1 = (int) std::ceil(viewStartFrame + winFrames) + 1;
            const int stride = std::max(1, (int) std::floor(1.5f / juce::jmax(0.01f, ppf)));
            for (int pf = pf0; pf <= pf1; pf += stride)
            {
                const float v = get(pf);
                if (std::isnan(v)) { open = false; continue; }
                const float px = xOf((double) pf), py = yOf(v);
                if (!open) { path.startNewSubPath(px, py); path.lineTo(px + 0.1f, py); open = true; }
                else path.lineTo(px, py);
            }
            g.setColour(c.withMultipliedAlpha(alpha));
            g.strokePath(path, PathStrokeType(w, PathStrokeType::curved, PathStrokeType::rounded));
        };

        if (showReference)
        {
            if (info.clean)
                strokeSeries([&](int pf) {
                    const int rf = pf - offsetFrames;
                    return (rf >= 0 && rf < (int) info.clean->size()) ? (*info.clean)[(size_t) rf] : vc::kNaN;
                }, pal.refLine, 1.1f, 0.28f);
            if (info.plan)
                strokeSeries([&](int pf) {
                    const int rf = pf - offsetFrames;
                    return (rf >= 0 && rf < info.plan->n) ? info.plan->smooth[(size_t) rf] : vc::kNaN;
                }, pal.refLine, 2.4f, 1.0f);
        }

        if (showAsSung)
            strokeSeries([&](int pf) { float t, o; return proc.engine.history(pf, t, o) ? t : vc::kNaN; }, pal.asSung, 1.5f, 1.0f);

        if (showResult)
            strokeSeries([&](int pf) { float t, o; return proc.engine.history(pf, t, o) ? o : vc::kNaN; }, pal.resLine, 2.0f, 1.0f);

        // Crisp hairline playhead (zero glow) + top ruler triangle head
        const float hx = xOf(playF);
        if (hx >= plot.getX() && hx <= plot.getRight())
        {
            g.setColour(pal.playhead);
            g.fillRect(hx - 0.75f, ruler.getBottom() - 2.0f, 1.5f, plot.getHeight() + 2.0f);
            Path headTri;
            headTri.addTriangle(hx - 4.0f, ruler.getBottom() - 6.0f, hx + 4.0f, ruler.getBottom() - 6.0f, hx, ruler.getBottom());
            g.fillPath(headTri);

            float ht, ho;
            if (latestHistory(proc.engine, playF, ht, ho))
            {
                const float py = yOf(ho);
                g.setColour(pal.resLine);
                g.fillEllipse(hx - 3.5f, py - 3.5f, 7.0f, 7.0f);
                g.setColour(pal.playhead);
                g.drawEllipse(hx - 3.5f, py - 3.5f, 7.0f, 7.0f, 1.5f);
            }
        }

        g.restoreState();

        // Subtle recessed inner stage top shadow
        g.setGradientFill(juce::ColourGradient(Colour(0x28000000), 0.0f, b.getY(),
                                               Colour(0x00000000), 0.0f, b.getY() + 8.0f, false));
        g.fillRect(b.withHeight(8.0f));
    }

    // ---- Mouse interactions ----
    void mouseMove(const juce::MouseEvent& e) override
    {
        hoverRuler = ruler.contains(e.position);
        if (hoverRuler)
        {
            hoverIdx = -1;
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            return;
        }
        bool ns = false, ne = false;
        hoverIdx = plot.contains(e.position) ? hitRegion(e.position.x, ns, ne) : -1;
        setMouseCursor((hoverIdx >= 0 && (ns || ne)) ? juce::MouseCursor::LeftRightResizeCursor
                       : hoverIdx >= 0 ? juce::MouseCursor::DraggingHandCursor
                       : juce::MouseCursor::CrosshairCursor);
    }

    void mouseExit(const juce::MouseEvent&) override { hoverIdx = -1; hoverRuler = false; }

    void mouseDown(const juce::MouseEvent& e) override
    {
        pull();
        lastMouseX = e.position.x;

        // Top timeline ruler click: jump playhead & timer to clicked timestamp
        if (ruler.contains(e.position))
        {
            const double sec = juce::jmax(0.0, xToSec(e.position.x));
            proc.seekTimelineSeconds(sec);
            playF = sec / vc::kHop;
            lastTargetF = playF;
            anchorF = playF;
            anchorTime = nowSec();
            drag = Drag::ScrubRuler;
            repaint();
            return;
        }

        if (!plot.contains(e.position)) return;
        bool ns = false, ne = false;
        const int h = hitRegion(e.position.x, ns, ne);

        if (e.mods.isPopupMenu())
        {
            if (h >= 0) { selected = h; removeSelected(); }
            return;
        }

        // Middle mouse button: move selected region along timeline, or pan timeline
        if (e.mods.isMiddleButtonDown())
        {
            if (h >= 0)
            {
                selected = h;
                moveGrabOffsetSec = xToSec(e.position.x) - regs[(size_t) h].startSec;
                moveLenSec = regs[(size_t) h].endSec - regs[(size_t) h].startSec;
                drag = Drag::MoveBody;
                setMouseCursor(juce::MouseCursor::DraggingHandCursor);
                if (onSelectionChanged) onSelectionChanged();
            }
            else
            {
                panStartX = e.position.x;
                panStartViewFrame = viewStartFrame;
                manualPan = true;
                drag = Drag::PanTimeline;
                setMouseCursor(juce::MouseCursor::DraggingHandCursor);
            }
            return;
        }

        if (h >= 0)
        {
            selected = h;
            if (ns) drag = Drag::MoveStart;
            else if (ne) drag = Drag::MoveEnd;
            else
            {
                moveGrabOffsetSec = xToSec(e.position.x) - regs[(size_t) h].startSec;
                moveLenSec = regs[(size_t) h].endSec - regs[(size_t) h].startSec;
                drag = Drag::MoveBody;
            }
            if (onSelectionChanged) onSelectionChanged();
        }
        else
        {
            anchorSec = juce::jmax(0.0, xToSec(e.position.x));
            regs.push_back({ anchorSec, anchorSec, 0.0f });
            presence.push_back(0.0f);
            selected = (int) regs.size() - 1;
            drag = Drag::Create;
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        lastMouseX = e.position.x;
        applyDrag();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (drag == Drag::Create && hasSelection())
        {
            auto& r = regs[(size_t) selected];
            if (r.endSec - r.startSec < 0.05)
            {
                regs.erase(regs.begin() + selected);
                presence.erase(presence.begin() + selected);
                selected = -1;
            }
        }
        const bool shouldCommit = (drag == Drag::Create || drag == Drag::MoveStart || drag == Drag::MoveEnd || drag == Drag::MoveBody);
        drag = Drag::None;
        if (shouldCommit) commit();
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        bool ns, ne;
        const int h = (e.mods.isCtrlDown() || e.mods.isShiftDown()) ? -1 : hitRegion(e.position.x, ns, ne);
        if (h < 0)
        {
            if (e.mods.isShiftDown())
            {
                manualPan = true;
                viewStartFrame = juce::jmax(0.0, viewStartFrame - (double) w.deltaY * winFrames * 0.15);
                return;
            }
            winTarget = juce::jlimit(250.0, 3600.0, winTarget * (w.deltaY > 0 ? 0.85 : 1.18));
            return;
        }
        selected = h;
        const float step = (w.deltaY > 0 ? 0.02f : -0.02f) * (e.mods.isShiftDown() ? 0.5f : 1.0f);
        regs[(size_t) h].pct = juce::jlimit(0.0f, 1.0f, regs[(size_t) h].pct + step * std::max(1.0f, std::abs(w.deltaY) * 5.0f));
        commit();
    }

private:
    enum class Drag { None, Create, MoveStart, MoveEnd, MoveBody, PanTimeline, ScrubRuler };
    static constexpr float kGutter = 48.0f, kRuler = 24.0f;

    bool stepAnim(float dt) override
    {
        dtLast = dt;
        const auto info = proc.engine.referenceInfo();

        // Update stable vertical pitch range from full reference plan
        if (info.plan.get() != rangePlan)
        {
            rangePlan = info.plan.get();
            float lo = 1e9f, hi = -1e9f;
            if (info.plan)
            {
                for (int i = 0; i < info.plan->n; ++i)
                {
                    const float v = info.plan->smooth[(size_t) i];
                    if (!std::isnan(v)) { lo = std::min(lo, v); hi = std::max(hi, v); }
                }
            }
            if (hi < lo) { lo = 55.0f; hi = 71.0f; }
            lo -= 3.0f; hi += 3.0f;
            if (hi - lo < 16.0f) { const float m = 0.5f * (hi + lo); lo = m - 8.0f; hi = m + 8.0f; }
            refLo = lo; refHi = hi;
            yLo = refLo; yHi = refHi;
        }

        // Only expand Y range gently if live target/output exceeds bounds (never bounce)
        float targetYLo = refLo, targetYHi = refHi;
        {
            const int pf0 = std::max(0, (int) std::floor(viewStartFrame));
            const int pf1 = (int) std::ceil(viewStartFrame + winFrames);
            const int stride = std::max(1, (pf1 - pf0) / 120);
            for (int pf = pf0; pf <= pf1; pf += stride)
            {
                float t, o;
                if (proc.engine.history(pf, t, o))
                {
                    if (!std::isnan(t)) { targetYLo = std::min(targetYLo, t - 2.5f); targetYHi = std::max(targetYHi, t + 2.5f); }
                    if (!std::isnan(o)) { targetYLo = std::min(targetYLo, o - 2.5f); targetYHi = std::max(targetYHi, o + 2.5f); }
                }
            }
        }
        yLo = approach(yLo, targetYLo, dt, 4.0f);
        yHi = approach(yHi, targetYHi, dt, 4.0f);

        // Smooth jitter-free horizontal playhead
        const bool run = proc.isAnyPlaying();
        const double targetF = proc.currentTimelineSeconds() / vc::kHop;
        const double nowT = nowSec();
        if (std::fabs(targetF - lastTargetF) > 1e-4)
        {
            lastTargetF = targetF;
            anchorF = targetF;
            anchorTime = nowT;
        }

        if (drag != Drag::ScrubRuler)
        {
            if (run)
            {
                const double predF = anchorF + juce::jlimit(0.0, 0.08, nowT - anchorTime) / vc::kHop;
                if (std::fabs(predF - playF) > 25.0)
                    playF = predF;
                else
                {
                    const double nextF = playF + (predF - playF) * (1.0 - std::exp(-10.0 * (double) dt));
                    playF = std::max(playF, nextF);
                }
            }
            else
            {
                playF = targetF;
            }
        }

        winFrames = winFrames + (winTarget - winFrames) * (1.0 - std::exp(-14.0 * (double) dt));

        // Keep view stationary at playback start until playhead reaches 30% of window
        if (drag != Drag::PanTimeline)
        {
            if (manualPan && run && playF > viewStartFrame + winFrames * 0.92)
                manualPan = false;
            if (!manualPan)
            {
                const double desired = std::max(0.0, playF - 0.30 * winFrames);
                if (std::fabs(desired - viewStartFrame) > winFrames * 0.6)
                    viewStartFrame = desired;
                else
                    viewStartFrame += (desired - viewStartFrame) * (1.0 - std::exp(-10.0 * (double) dt));
            }
        }
        viewStartFrame = std::max(0.0, viewStartFrame);

        pull();
        for (auto& p : presence) p = approach(p, 1.0f, dt, 10.0f);
        applyDrag();
        repaint();
        return true;
    }

    void updateView()
    {
        viewStartFrame = std::max(0.0, viewStartFrame);
        ppf = plot.getWidth() / (float) winFrames;
    }

    double xToSec(float x) const { return (viewStartFrame + (double) (x - plot.getX()) / (double) ppf) * vc::kHop; }
    float secToX(double s) const { return plot.getX() + (float) ((s / vc::kHop - viewStartFrame) * (double) ppf); }

    void pull()
    {
        if (drag != Drag::None) return;
        auto now = proc.getRegions();
        bool same = now.size() == regs.size();
        for (size_t i = 0; same && i < now.size(); ++i)
            same = now[i].startSec == regs[i].startSec && now[i].endSec == regs[i].endSec && now[i].pct == regs[i].pct;
        if (!same)
        {
            regs = now;
            presence.resize(regs.size(), 0.0f);
            if (selected >= (int) regs.size()) selected = -1;
        }
    }

    void commit()
    {
        for (auto& r : regs)
        {
            if (r.endSec < r.startSec) std::swap(r.startSec, r.endSec);
            r.startSec = juce::jmax(0.0, r.startSec);
        }
        proc.setRegions(regs);
        if (onSelectionChanged) onSelectionChanged();
    }

    void applyDrag()
    {
        if (drag == Drag::None) return;
        if (drag == Drag::ScrubRuler)
        {
            const double sec = juce::jmax(0.0, xToSec(lastMouseX));
            proc.seekTimelineSeconds(sec);
            playF = sec / vc::kHop;
            lastTargetF = playF;
            anchorF = playF;
            anchorTime = nowSec();
            return;
        }
        if (drag == Drag::PanTimeline)
        {
            const double df = (double) (lastMouseX - panStartX) / (double) juce::jmax(0.01f, ppf);
            viewStartFrame = juce::jmax(0.0, panStartViewFrame - df);
            return;
        }
        if (!hasSelection()) return;
        auto& r = regs[(size_t) selected];
        const double s = juce::jmax(0.0, xToSec(lastMouseX));
        if (drag == Drag::Create) { r.startSec = std::min(anchorSec, s); r.endSec = std::max(anchorSec, s); }
        else if (drag == Drag::MoveStart) r.startSec = std::min(s, r.endSec - 0.05);
        else if (drag == Drag::MoveEnd) r.endSec = std::max(s, r.startSec + 0.05);
        else if (drag == Drag::MoveBody)
        {
            const double ns = juce::jmax(0.0, s - moveGrabOffsetSec);
            r.startSec = ns;
            r.endSec = ns + moveLenSec;
        }
        proc.setRegions(regs);
    }

    int hitRegion(float x, bool& nearStart, bool& nearEnd) const
    {
        nearStart = nearEnd = false;
        int best = -1;
        float bestD = 9.0f;
        for (size_t i = 0; i < regs.size(); ++i)
        {
            const float ds = std::abs(x - secToX(regs[i].startSec)), de = std::abs(x - secToX(regs[i].endSec));
            const float d = std::min(ds, de);
            if (d < bestD || (d == bestD && (int) i == selected))
            {
                bestD = d; best = (int) i; nearStart = ds <= de; nearEnd = !nearStart;
            }
        }
        if (best >= 0) return best;
        for (size_t i = regs.size(); i-- > 0;)
            if (x >= secToX(regs[i].startSec) && x <= secToX(regs[i].endSec)) return (int) i;
        return -1;
    }

    VocalContourProcessor& proc;
    const Palette& pal;
    Rectf plot, ruler;
    std::vector<VocalContourProcessor::Region> regs;
    std::vector<float> presence;
    int selected = -1, hoverIdx = -1;
    bool hoverRuler = false, manualPan = false;
    Drag drag = Drag::None;
    double anchorSec = 0.0, markStart = -1.0;
    double moveGrabOffsetSec = 0.0, moveLenSec = 0.0, panStartViewFrame = 0.0;
    float lastMouseX = 0.0f, panStartX = 0.0f;
    double playF = 0.0, lastTargetF = 0.0, anchorF = 0.0, anchorTime = 0.0;
    double viewStartFrame = 0.0, winFrames = 800.0, winTarget = 800.0;
    float ppf = 1.0f, yLo = 55.0f, yHi = 71.0f, refLo = 55.0f, refHi = 71.0f, dtLast = 0.016f;
    const void* rangePlan = nullptr;
};

// ============================================================================
// Overview strip docked at bottom of Editor card
// ============================================================================

class OverviewView : public juce::Component, private AnimTimer
{
public:
    OverviewView(VocalContourProcessor& p, GraphView& gv, const Palette& pl) : proc(p), graph(gv), pal(pl)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        startAnim();
    }

    void mouseDown(const juce::MouseEvent& e) override { panTo(e.position.x); }
    void mouseDrag(const juce::MouseEvent& e) override { panTo(e.position.x); }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(pal.surface);
        g.fillRect(b);
        g.setColour(pal.border);
        g.drawHorizontalLine((int) b.getY(), b.getX(), b.getRight());

        auto track = b.reduced(12.0f, 6.0f);
        drawNeoInset(g, track, 6.0f, pal.well, pal);
        auto inner = track.reduced(8.0f, 3.0f);

        const auto info = proc.engine.referenceInfo();
        const float offsetSec = proc.apvts.getRawParameterValue("offset")->load()
                              + proc.apvts.getRawParameterValue("nudge")->load() * 0.001f;
        double total = juce::jmax(10.0, graph.playheadSec() + 4.0);
        if (info.plan) total = juce::jmax(total, (double) offsetSec + (double) info.plan->n * vc::kHop + 1.0);
        for (auto& r : graph.regions()) total = juce::jmax(total, r.endSec + 1.0);
        auto xOf = [&](double s) { return inner.getX() + (float) (s / total) * inner.getWidth(); };

        for (size_t i = 0; i < graph.regions().size(); ++i)
        {
            const auto& r = graph.regions()[i];
            g.setColour(pal.regFill.withMultipliedAlpha((int) i == graph.selectedIndex() ? 1.4f : 0.9f));
            g.fillRoundedRectangle(xOf(r.startSec), inner.getY(),
                                   juce::jmax(2.0f, xOf(r.endSec) - xOf(r.startSec)), inner.getHeight(), 3.0f);
        }

        if (info.plan)
        {
            if (info.plan.get() != cachedPlan || std::fabs(total - cachedTotal) > 1e-6 || std::fabs(offsetSec - cachedOffset) > 1e-6
                || (int) inner.getWidth() != cachedW)
            {
                cachedPlan = info.plan.get(); cachedTotal = total; cachedOffset = offsetSec; cachedW = (int) inner.getWidth();
                cached.clear();
                float lo = 1e9f, hi = -1e9f;
                for (int i = 0; i < info.plan->n; ++i)
                {
                    const float v = info.plan->smooth[(size_t) i];
                    if (!std::isnan(v)) { lo = std::min(lo, v); hi = std::max(hi, v); }
                }
                if (hi < lo) { lo = 55.0f; hi = 71.0f; }
                if (hi - lo < 6.0f) { const float m = 0.5f * (hi + lo); lo = m - 3.0f; hi = m + 3.0f; }
                for (int x = 0; x < cachedW; ++x)
                {
                    const double s = (double) x / cachedW * total - offsetSec;
                    const int i0 = (int) std::floor(s / vc::kHop), i1 = (int) std::floor((s + total / cachedW) / vc::kHop);
                    float acc = 0.0f; int n = 0;
                    for (int i = juce::jmax(0, i0); i <= i1 && i < info.plan->n; ++i)
                    {
                        const float v = info.plan->smooth[(size_t) i];
                        if (!std::isnan(v)) { acc += v; ++n; }
                    }
                    cached.push_back(n ? 1.0f - ((acc / (float) n) - lo) / (hi - lo) : -1.0f);
                }
            }
            Path p;
            bool open = false;
            for (size_t x = 0; x < cached.size(); ++x)
            {
                if (cached[x] < 0.0f) { open = false; continue; }
                const float px = inner.getX() + (float) x;
                const float py = inner.getY() + 1.5f + cached[x] * (inner.getHeight() - 3.0f);
                if (!open) { p.startNewSubPath(px, py); open = true; } else p.lineTo(px, py);
            }
            g.setColour(pal.refLine);
            g.strokePath(p, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        const float vx0 = juce::jmax(inner.getX(), xOf(graph.viewStartSec()));
        const float vx1 = juce::jmin(inner.getRight(), xOf(graph.viewStartSec() + graph.viewSpanSec()));
        if (vx1 > vx0)
        {
            g.setColour(pal.ink.withAlpha(0.06f));
            g.fillRoundedRectangle(vx0, inner.getY(), juce::jmax(4.0f, vx1 - vx0), inner.getHeight(), 3.0f);
            g.setColour(pal.borderStrong);
            g.drawRoundedRectangle(vx0, inner.getY(), juce::jmax(4.0f, vx1 - vx0), inner.getHeight(), 3.0f, 1.0f);
        }

        const float px = xOf(graph.playheadSec());
        if (px >= inner.getX() && px <= inner.getRight())
        {
            g.setColour(pal.playhead);
            g.fillRect(px - 0.75f, inner.getY() - 1.0f, 1.5f, inner.getHeight() + 2.0f);
        }
        lastInner = inner;
        lastTotal = total;
    }

private:
    void panTo(float mx)
    {
        if (lastInner.getWidth() <= 1.0f || lastTotal <= 0.0) return;
        const double frac = juce::jlimit(0.0, 1.0, (double) (mx - lastInner.getX()) / (double) lastInner.getWidth());
        const double sec = frac * lastTotal;
        graph.setManualViewStartSec(sec - graph.viewSpanSec() * 0.5);
    }

    bool stepAnim(float) override { repaint(); return true; }
    VocalContourProcessor& proc;
    GraphView& graph;
    const Palette& pal;
    Rectf lastInner;
    double lastTotal = 10.0;
    const void* cachedPlan = nullptr;
    double cachedTotal = 0.0;
    float cachedOffset = 0.0f;
    int cachedW = 0;
    std::vector<float> cached;
};

// ============================================================================
// Stage Notice Overlay (Empty / Loading / Error inside Piano-Roll Stage)
// ============================================================================

class StageNotice : public juce::Component, private AnimTimer
{
public:
    StageNotice(VocalContourProcessor& p, const Palette& pl, std::function<void()> onLoad)
        : proc(p), pal(pl), loadCb(std::move(onLoad)),
          loadBtn(pl, "Load reference", NeoButton::Style::PillAccent, true)
    {
        addAndMakeVisible(loadBtn);
        loadBtn.onClick = [this]() { if (loadCb) loadCb(); };
        startAnim();
    }

    void resized() override
    {
        auto card = getLocalBounds().toFloat().withSizeKeepingCentre(420.0f, 148.0f);
        loadBtn.setBounds((int) (card.getX() + 24.0f), (int) (card.getBottom() - 24.0f - 32.0f), 148, 32);
    }

    bool hitTest(int x, int y) override
    {
        const auto st = proc.referenceState();
        if (st == VocalContourProcessor::RefReady) return false;
        auto card = getLocalBounds().toFloat().withSizeKeepingCentre(420.0f, 148.0f);
        return card.contains((float) x, (float) y);
    }

    void paint(Graphics& g) override
    {
        const auto st = proc.referenceState();
        if (st == VocalContourProcessor::RefReady) return;

        const auto b = getLocalBounds().toFloat();
        g.setColour(pal.overlay);
        g.fillRect(b);

        const auto card = b.withSizeKeepingCentre(420.0f, 148.0f);
        drawOuterNeoShadow(g, card, 16.0f, pal, true);
        drawNeoCardSurface(g, card, 16.0f, pal);
        g.setColour(pal.borderStrong);
        g.drawRoundedRectangle(card.reduced(0.5f), 16.0f, 1.0f);

        auto inner = card.reduced(24.0f, 20.0f);
        const bool isError = (st == VocalContourProcessor::RefFailed);
        const bool isLoading = (st == VocalContourProcessor::RefReading || st == VocalContourProcessor::RefAnalysing);

        String title, desc;
        if (isLoading)
        {
            title = "Tracking pitch";
            const int pct = st == VocalContourProcessor::RefAnalysing
                          ? (int) std::lround(proc.engine.referenceProgress() * 100.0f) : 0;
            desc = (proc.referenceName().isNotEmpty() ? proc.referenceName() : String("Reference"))
                 + ", " + String(pct) + "%";
        }
        else if (isError)
        {
            title = "That file can't be used";
            switch (proc.referenceError())
            {
                case VocalContourProcessor::ErrTooShort: desc = "The selected audio file is too short. Use a solo vocal longer than 0.5 s."; break;
                case VocalContourProcessor::ErrNoPitch:  desc = "No pitched vocal found. Try a clean, dry solo vocal."; break;
                default: desc = "Could not read that file. Try WAV, MP3, FLAC, OGG, or AIFF."; break;
            }
        }
        else
        {
            title = "No reference vocal yet";
            desc = "Drop a clean, solo vocal onto the stage or load a file to view its pitch contour and start retuning.";
        }

        g.setColour(isError ? pal.bad : pal.ink);
        g.setFont(sans(17.0f, true));
        g.drawText(title, inner.removeFromTop(24.0f), juce::Justification::centredLeft);

        inner.removeFromTop(6.0f);
        g.setColour(pal.ink2);
        g.setFont(sans(12.5f));
        g.drawFittedText(desc, inner.removeFromTop(36.0f).toNearestInt(), juce::Justification::topLeft, 2);

        if (isLoading)
        {
            auto bar = card.reduced(24.0f, 24.0f).removeFromBottom(8.0f);
            drawNeoInset(g, bar, 4.0f, pal.well, pal);
            const float p = st == VocalContourProcessor::RefAnalysing ? juce::jlimit(0.0f, 1.0f, proc.engine.referenceProgress()) : 0.04f;
            if (p > 0.0f)
            {
                g.setColour(pal.accent);
                g.fillRoundedRectangle(bar.withWidth(juce::jmax(8.0f, bar.getWidth() * p)), 4.0f);
            }
        }
    }

private:
    bool stepAnim(float) override
    {
        const auto st = proc.referenceState();
        const bool showBtn = (st == VocalContourProcessor::RefNone || st == VocalContourProcessor::RefFailed);
        if (loadBtn.isVisible() != showBtn) loadBtn.setVisible(showBtn);
        repaint();
        return true;
    }

    VocalContourProcessor& proc;
    const Palette& pal;
    std::function<void()> loadCb;
    NeoButton loadBtn;
};

// ============================================================================
// Live Pitch & Correction Telemetry (inside Row 3 right)
// ============================================================================

class LiveTelemetryView : public juce::Component, private AnimTimer
{
public:
    LiveTelemetryView(VocalContourProcessor& p, GraphView& gv, const Palette& pl) : proc(p), graph(gv), pal(pl) { startAnim(); }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawNeoInset(g, b, b.getHeight() * 0.5f, pal.well, pal);
        auto r = b.reduced(14.0f, 0.0f);

        auto formatPitch = [](float midi, bool isValid) -> String {
            if (!isValid) return "--";
            const int n = (int) std::lround(midi);
            const int c = (int) std::lround((midi - (float) n) * 100.0f);
            return noteName(n) + (c == 0 ? "" : ((c > 0 ? "+" : "") + String(c) + "c"));
        };

        // Target -> Output pitch readout
        g.setFont(sans(11.0f));
        g.setColour(pal.ink3);
        g.drawText("Target", r.removeFromLeft(36.0f), juce::Justification::centredLeft);

        g.setFont(mono(11.5f, true));
        g.setColour(valid ? pal.ink2 : pal.ink3);
        g.drawText(formatPitch(tgtShown, valid), r.removeFromLeft(58.0f), juce::Justification::centredLeft);

        g.setColour(pal.ink3);
        g.setFont(sans(11.0f));
        g.drawText(juce::CharPointer_UTF8("\xe2\x86\x92"), r.removeFromLeft(14.0f), juce::Justification::centred);

        g.setFont(sans(11.0f));
        g.setColour(pal.ink3);
        g.drawText("Output", r.removeFromLeft(38.0f), juce::Justification::centredLeft);

        g.setFont(mono(11.5f, true));
        g.setColour(valid ? pal.ink : pal.ink3);
        g.drawText(formatPitch(outShown, valid), r.removeFromLeft(58.0f), juce::Justification::centredLeft);

        // Divider
        g.setColour(pal.borderStrong);
        g.fillRect(r.getX(), r.getCentreY() - 6.0f, 1.0f, 12.0f);
        r.removeFromLeft(8.0f);

        // Correction label + bipolar bar + st readout
        g.setFont(sans(11.0f));
        g.setColour(pal.ink3);
        g.drawText("Correction", r.removeFromLeft(58.0f), juce::Justification::centredLeft);

        auto meterTrack = r.removeFromLeft(74.0f).withSizeKeepingCentre(74.0f, 6.0f);
        g.setColour(pal.surface2);
        g.fillRoundedRectangle(meterTrack, 3.0f);
        g.setColour(pal.border);
        g.drawRoundedRectangle(meterTrack, 3.0f, 1.0f);

        const float mid = meterTrack.getCentreX();
        const float span = meterTrack.getWidth() * 0.5f;
        const float v = juce::jlimit(-3.0f, 3.0f, corr) / 3.0f;
        Rectf fill(juce::jmin(mid, mid + v * span), meterTrack.getY(), std::abs(v * span), meterTrack.getHeight());
        if (fill.getWidth() > 0.5f)
        {
            g.setColour(pal.accent);
            g.fillRoundedRectangle(fill, 3.0f);
        }
        g.setColour(pal.ink3);
        g.fillRect(mid - 0.5f, meterTrack.getY() - 1.5f, 1.0f, meterTrack.getHeight() + 3.0f);

        r.removeFromLeft(8.0f);
        const float cShown = std::fabs(corr) < 0.005f ? 0.0f : corr;
        g.setFont(mono(11.5f, true));
        g.setColour(std::fabs(cShown) > 0.02f ? pal.accent : pal.ink2);
        g.drawText((cShown > 0 ? "+" : "") + String(cShown, 2) + " st", r, juce::Justification::centredRight);
    }

private:
    bool stepAnim(float dt) override
    {
        float t, o;
        valid = latestHistory(proc.engine, graph.playheadSec() / vc::kHop, t, o);
        if (valid)
        {
            if (!hadValid) { tgtShown = t; outShown = o; }
            tgtShown = approach(tgtShown, t, dt, 16.0f);
            outShown = approach(outShown, o, dt, 16.0f);
            corr = approach(corr, o - t, dt, 12.0f);
        }
        else
        {
            corr = approach(corr, 0.0f, dt, 8.0f);
        }
        hadValid = valid;
        repaint();
        return true;
    }

    VocalContourProcessor& proc;
    GraphView& graph;
    const Palette& pal;
    float tgtShown = 0.0f, outShown = 0.0f, corr = 0.0f;
    bool valid = false, hadValid = false;
};

// ============================================================================
// Region LCD readout (Row 3)
// ============================================================================

class RegionReadout : public juce::Component, private AnimTimer
{
public:
    RegionReadout(GraphView& gv, const Palette& pl) : graph(gv), pal(pl) { startAnim(); }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawNeoInset(g, b, b.getHeight() * 0.5f, pal.well, pal);
        auto r = b.reduced(12.0f, 0.0f);

        if (graph.markOpen())
        {
            g.setColour(pal.accent);
            g.setFont(mono(11.5f, true));
            g.drawText(String("Marking region ") + String(juce::CharPointer_UTF8("\xe2\x80\x94")) + " click End region to finish",
                       r, juce::Justification::centredLeft, true);
        }
        else if (graph.hasSelection())
        {
            const auto& reg = graph.regions()[(size_t) graph.selectedIndex()];
            g.setColour(pal.ink);
            g.setFont(mono(11.5f, true));
            g.drawText(timeStr(reg.startSec) + String(" ") + String(juce::CharPointer_UTF8("\xe2\x80\x93")) + " "
                       + timeStr(reg.endSec) + " (" + String(reg.endSec - reg.startSec, 2) + " s)",
                       r, juce::Justification::centredLeft, true);
        }
        else
        {
            const int n = (int) graph.regions().size();
            g.setColour(pal.ink2);
            g.setFont(mono(11.5f));
            g.drawText(String(n) + (n == 1 ? " region " : " regions ") + String(juce::CharPointer_UTF8("\xc2\xb7")) + " drag on graph",
                       r, juce::Justification::centredLeft, true);
        }
    }

private:
    static String timeStr(double s) { return String((int) s / 60) + ":" + String(std::fmod(s, 60.0), 2).paddedLeft('0', 5); }
    bool stepAnim(float) override { repaint(); return true; }
    GraphView& graph;
    const Palette& pal;
};

// ============================================================================
// Toolbar controls: Curve chips & Zoom pill
// ============================================================================

class CurveChips : public juce::Component
{
public:
    CurveChips(GraphView& gv, const Palette& pl) : graph(gv), pal(pl)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawNeoInset(g, b, b.getHeight() * 0.5f, pal.well, pal);

        const float w = b.getWidth() / 3.0f;
        struct Item { const char* name; Colour sw; bool on; };
        const Item items[] = {
            { "As sung",   pal.asSung.withAlpha(1.0f), graph.showAsSung },
            { "Reference", pal.refLine,                graph.showReference },
            { "Result",    pal.resLine,                graph.showResult }
        };

        g.setFont(sans(11.5f, true));
        for (int i = 0; i < 3; ++i)
        {
            Rectf cell(b.getX() + (float) i * w, b.getY(), w, b.getHeight());
            const float alpha = items[i].on ? 1.0f : 0.42f;
            const float x0 = cell.getX() + 10.0f;
            g.setColour(items[i].sw.withMultipliedAlpha(alpha));
            g.fillRoundedRectangle(x0, cell.getCentreY() - 1.0f, 10.0f, 2.0f, 1.0f);
            g.setColour((items[i].on ? pal.ink : pal.ink3).withMultipliedAlpha(alpha));
            g.drawText(items[i].name, cell.withTrimmedLeft(24.0f), juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int idx = juce::jlimit(0, 2, (int) (e.x / (getWidth() / 3.0f)));
        if (idx == 0) graph.showAsSung = !graph.showAsSung;
        else if (idx == 1) graph.showReference = !graph.showReference;
        else graph.showResult = !graph.showResult;
        graph.repaint();
        repaint();
    }

private:
    GraphView& graph;
    const Palette& pal;
};

class ZoomPill : public juce::Component
{
public:
    ZoomPill(GraphView& gv, const Palette& pl) : graph(gv), pal(pl)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paint(Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawNeoInset(g, b, b.getHeight() * 0.5f, pal.well, pal);

        auto cell0 = Rectf(b.getX() + 2.0f, b.getY() + 2.0f, 24.0f, b.getHeight() - 4.0f);
        auto cell1 = Rectf(cell0.getRight() + 2.0f, b.getY() + 2.0f, 24.0f, b.getHeight() - 4.0f);
        auto cell2 = Rectf(cell1.getRight() + 2.0f, b.getY() + 2.0f, b.getRight() - cell1.getRight() - 4.0f, b.getHeight() - 4.0f);

        auto drawHover = [&](Rectf r, int id) {
            if (hover == id)
                drawNeoRaised(g, r, r.getHeight() * 0.5f, pal.raised, pal, false, false, false);
        };
        drawHover(cell0, 1);
        drawHover(cell1, 2);
        drawHover(cell2, 3);

        g.setColour(hover == 1 ? pal.ink : pal.ink2);
        g.drawLine(cell0.getCentreX() - 4.0f, cell0.getCentreY(), cell0.getCentreX() + 4.0f, cell0.getCentreY(), 1.5f);

        g.setColour(hover == 2 ? pal.ink : pal.ink2);
        g.drawLine(cell1.getCentreX() - 4.0f, cell1.getCentreY(), cell1.getCentreX() + 4.0f, cell1.getCentreY(), 1.5f);
        g.drawLine(cell1.getCentreX(), cell1.getCentreY() - 4.0f, cell1.getCentreX(), cell1.getCentreY() + 4.0f, 1.5f);

        g.setColour(hover == 3 ? pal.ink : pal.ink2);
        g.setFont(sans(11.5f, true));
        g.drawText("Fit", cell2, juce::Justification::centred);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int next = e.x < 28 ? 1 : e.x < 54 ? 2 : 3;
        if (next != hover) { hover = next; repaint(); }
    }
    void mouseExit(const juce::MouseEvent&) override { hover = 0; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.x < 28) graph.zoomOut();
        else if (e.x < 54) graph.zoomIn();
        else graph.zoomFit();
    }

private:
    GraphView& graph;
    const Palette& pal;
    int hover = 0;
};

// ============================================================================
// Coming Soon Preview Content (Manual tune & Auto tune, non-interactive)
// ============================================================================

void paintDimmedFader(Graphics& g, Rectf r, const String& label, const String& val, const Palette& pal)
{
    g.setColour(pal.ink3);
    g.setFont(sans(11.0f));
    g.drawText(label, r.removeFromLeft(80.0f), juce::Justification::centredLeft);

    auto valR = r.removeFromRight(32.0f);
    g.setFont(mono(10.5f));
    g.drawText(val, valR, juce::Justification::centredRight);

    auto tr = r.reduced(6.0f, 0.0f).withSizeKeepingCentre(r.getWidth() - 12.0f, 5.0f);
    g.setColour(pal.well);
    g.fillRoundedRectangle(tr, 2.5f);
    g.setColour(pal.border);
    g.drawRoundedRectangle(tr, 2.5f, 1.0f);

    const float thumbR = 6.0f;
    g.setColour(pal.raisedHi);
    g.fillEllipse(tr.getX() - thumbR * 0.3f, tr.getCentreY() - thumbR, thumbR * 2.0f, thumbR * 2.0f);
    g.setColour(pal.ink3);
    g.drawEllipse(tr.getX() - thumbR * 0.3f, tr.getCentreY() - thumbR, thumbR * 2.0f, thumbR * 2.0f, 1.5f);
}

void paintDimmedSelect(Graphics& g, Rectf r, const String& label, const Palette& pal)
{
    g.setColour(pal.well);
    g.fillRoundedRectangle(r, 10.0f);
    g.setColour(pal.border);
    g.drawRoundedRectangle(r.reduced(0.5f), 10.0f, 1.0f);
    g.setColour(pal.ink3);
    g.setFont(sans(11.5f));
    g.drawText(label, r.withTrimmedLeft(10.0f).withTrimmedRight(20.0f), juce::Justification::centredLeft, true);

    Path chev;
    const float cx = r.getRight() - 12.0f, cy = r.getCentreY();
    chev.startNewSubPath(cx - 3.5f, cy - 1.5f);
    chev.lineTo(cx, cy + 2.0f);
    chev.lineTo(cx + 3.5f, cy - 1.5f);
    g.strokePath(chev, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void paintDimmedMiniKeys(Graphics& g, Rectf r, const Palette& pal)
{
    g.setColour(pal.well);
    g.fillRoundedRectangle(r, 10.0f);
    g.saveState();
    Path clip;
    clip.addRoundedRectangle(r, 10.0f);
    g.reduceClipRegion(clip);

    const float ww = r.getWidth() / 7.0f;
    for (int i = 0; i < 7; ++i)
    {
        Rectf wk(r.getX() + (float) i * ww, r.getY(), ww - 1.0f, r.getHeight());
        g.setColour(pal.miniKeyW);
        g.fillRoundedRectangle(wk, 3.0f);
        g.setColour(pal.ink3);
        g.fillEllipse(wk.getCentreX() - 2.5f, wk.getBottom() - 9.0f, 5.0f, 5.0f);
    }
    const int slots[] = { 1, 2, 4, 5, 6 };
    const float bw = r.getWidth() * 0.088f;
    for (int s : slots)
    {
        Rectf bk(r.getX() + (float) s * ww - bw * 0.5f, r.getY(), bw, r.getHeight() * 0.58f);
        g.setColour(pal.miniKeyB);
        g.fillRoundedRectangle(bk, 3.0f);
        g.setColour(pal.ink3);
        g.fillEllipse(bk.getCentreX() - 2.2f, bk.getBottom() - 8.0f, 4.4f, 4.4f);
    }
    g.restoreState();
    g.setColour(pal.border);
    g.drawRoundedRectangle(r.reduced(0.5f), 10.0f, 1.0f);
}

// ============================================================================
// Drag & Drop Overlay (crisp dashed studio-red target)
// ============================================================================

class DropOverlay : public juce::Component, private AnimTimer
{
public:
    explicit DropOverlay(const Palette& p) : pal(p) { setInterceptsMouseClicks(false, false); setVisible(false); }
    void setActive(bool a) { target = a ? 1.0f : 0.0f; if (a) setVisible(true); startAnim(); }

    void paint(Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(pal.overlay.withMultipliedAlpha(amt));
        g.fillRoundedRectangle(b, 16.0f);
        auto box = b.reduced(14.0f);
        Path outline, dashed;
        outline.addRoundedRectangle(box, 12.0f);
        const float dash[] = { 7.0f, 5.0f };
        PathStrokeType(1.5f).createDashedStroke(dashed, outline, dash, 2);
        g.setColour(pal.accent.withAlpha(amt));
        g.fillPath(dashed);
        g.setFont(sans(14.0f, true));
        g.drawText("Drop audio file to load as reference vocal", box, juce::Justification::centred);
    }

private:
    bool stepAnim(float dt) override
    {
        amt = approach(amt, target, dt, 18.0f);
        repaint();
        if (target == 0.0f && amt < 0.01f) { amt = 0.0f; setVisible(false); return false; }
        return std::fabs(amt - target) > 0.005f;
    }

    const Palette& pal;
    float amt = 0.0f, target = 0.0f;
};

class Root : public juce::Component
{
public:
    std::function<void(Graphics&)> paintFn;
    std::function<bool(const juce::KeyPress&)> keyFn;
    void paint(Graphics& g) override { if (paintFn) paintFn(g); }
    bool keyPressed(const juce::KeyPress& k) override { return keyFn ? keyFn(k) : false; }
};

} // namespace

// ============================================================================
// VocalContourEditor::Impl
// ============================================================================

struct VocalContourEditor::Impl : private juce::Timer
{
    explicit Impl(VocalContourEditor& e, VocalContourProcessor& p)
        : owner(e), proc(p),
          dark(Palette::dark()), light(Palette::light()), pal(Palette::dark()),
          loadBtn(pal, "Load reference", NeoButton::Style::PillAccent, true),
          themeToggle(pal),
          graph(p, pal), overview(p, graph, pal),
          curveChips(graph, pal), zoomPill(graph, pal),
          stageNotice(p, pal, [this]() { chooseFile(); }),
          dropOverlay(pal),
          rewindBtn(pal, TransportButton::Kind::Rewind),
          playBtn(pal, TransportButton::Kind::PlayPause),
          regionBtn(pal, "Start region", NeoButton::Style::PillNeutral),
          removeBtn(pal, "Remove", NeoButton::Style::Raised),
          regionReadout(graph, pal),
          regionPctKnob(pal, "Region", [](double v) { return String((int) std::lround(v)) + " %"; }, Knob::Style::Inline),
          regionFadeKnob(pal, "Slide", [](double v) { return String((int) std::lround(v)) + " ms"; }, Knob::Style::Inline),
          liveTelemetry(p, graph, pal),
          vcPower(pal, false),
          strengthKnob(pal, "Match", [](double v) { return String((int) std::lround(v)) + " %"; }, Knob::Style::Hero),
          smoothKnob(pal, "Smooth", [](double v) { return String((int) std::lround(v)) + " ms"; }),
          glitchKnob(pal, "Glitch", [](double v) { return v < 1.0 ? String("Off") : String((int) std::lround(v)) + " ms"; }),
          holdKnob(pal, "Hold", [](double v) { return v < 1.0 ? String("Off") : String(v / 1000.0, 2) + " s"; }),
          formantKnob(pal, "Formant", [](double v) { return String((int) std::lround(v)) + " %"; }),
          humanKnob(pal, "Humanize", [](double v) { return v < 1.0 ? String("Off") : String((int) std::lround(v)) + " %"; }),
          offsetBox(pal, *p.apvts.getParameter("offset"), "Ref start",
                    [](double v) { return String(v, 3) + " s"; },
                    [](const String& t) {
                        if (t.contains(":"))
                            return t.upToFirstOccurrenceOf(":", false, false).getDoubleValue() * 60.0
                                 + t.fromFirstOccurrenceOf(":", false, false).getDoubleValue();
                        return t.getDoubleValue();
                    }, 0.02, 0.01, 0.1),
          nudgeBox(pal, *p.apvts.getParameter("nudge"), "Nudge",
                   [](double v) { return String(v > 0.5 ? "+" : "") + String((int) std::lround(v)) + " ms"; },
                   [](const String& t) { return t.getDoubleValue(); }, 1.0, 1.0, 5.0),
          octaveSwitch(pal, "Keep target's octave"),
          consonantsSwitch(pal, "Bypass unvoiced consonants"),
          manualPower(pal, true),
          manualPitch(pal, "Pitch", nullptr, Knob::Style::Locked, false, "--"),
          manualVibrato(pal, "Vibrato", nullptr, Knob::Style::Locked, false, "--"),
          manualDrift(pal, "Drift", nullptr, Knob::Style::Locked, false, "--"),
          manualFormant(pal, "Formant", nullptr, Knob::Style::Locked, false, "--"),
          manualLevel(pal, "Level", nullptr, Knob::Style::Locked, false, "--"),
          manualSkipSwitch(pal, "Edits skip auto tune", true),
          autoPower(pal, true),
          autoSpeed(pal, "Retune speed", nullptr, Knob::Style::Hero, false, "20 ms"),
          autoFlex(pal, "Flex", nullptr, Knob::Style::Locked, false, "0 %"),
          autoHuman(pal, "Humanize", nullptr, Knob::Style::Locked, false, "0 %"),
          autoVibrato(pal, "Vibrato", nullptr, Knob::Style::Locked, false, "0.0"),
          autoTracking(pal, "Tracking", nullptr, Knob::Style::Locked, false, "50 %"),
          autoFormant(pal, "Formant", nullptr, Knob::Style::Locked, false, "0.0 st"),
          autoThroat(pal, "Throat", nullptr, Knob::Style::Locked, false, "100 %"),
          autoTranspose(pal, "Transpose", nullptr, Knob::Style::Locked, false, "0 st"),
          autoDetune(pal, "Detune", nullptr, Knob::Style::Locked, false, "0 ct")
    {
        owner.addAndMakeVisible(root);
        root.setWantsKeyboardFocus(true);
        root.paintFn = [this](Graphics& g) { paintRoot(g); };
        root.keyFn = [this](const juce::KeyPress& k) {
            if (k == juce::KeyPress::spaceKey)
            {
                if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) == nullptr)
                {
                    if (!proc.togglePreviewPlay() && !proc.hostPlaying.load())
                        noCaptureNoticeUntil = nowSec() + 3.0;
                    syncTransportUi();
                    return true;
                }
            }
            return false;
        };

        // Header
        root.addAndMakeVisible(loadBtn);
        root.addAndMakeVisible(themeToggle);

        // Editor card
        root.addAndMakeVisible(curveChips);
        root.addAndMakeVisible(zoomPill);
        root.addAndMakeVisible(graph);
        root.addAndMakeVisible(overview);
        root.addAndMakeVisible(stageNotice);
        root.addAndMakeVisible(dropOverlay);

        // Transport + Region & Live telemetry bar
        root.addAndMakeVisible(rewindBtn);
        root.addAndMakeVisible(playBtn);
        root.addAndMakeVisible(regionBtn);
        root.addAndMakeVisible(removeBtn);
        root.addAndMakeVisible(regionReadout);
        root.addAndMakeVisible(regionPctKnob);
        root.addAndMakeVisible(regionFadeKnob);
        root.addAndMakeVisible(liveTelemetry);

        // Rack Unit 1: Vocal Contour
        root.addAndMakeVisible(vcPower);
        root.addAndMakeVisible(offsetBox);
        root.addAndMakeVisible(nudgeBox);
        root.addAndMakeVisible(strengthKnob);
        for (auto* k : { &smoothKnob, &glitchKnob, &holdKnob, &formantKnob, &humanKnob })
            root.addAndMakeVisible(*k);
        root.addAndMakeVisible(octaveSwitch);
        root.addAndMakeVisible(consonantsSwitch);

        // Rack Unit 2: Manual tune (Coming soon)
        root.addAndMakeVisible(manualPower);
        for (auto* k : { &manualPitch, &manualVibrato, &manualDrift, &manualFormant, &manualLevel })
            root.addAndMakeVisible(*k);
        root.addAndMakeVisible(manualSkipSwitch);

        // Rack Unit 3: Auto tune (Coming soon)
        root.addAndMakeVisible(autoPower);
        autoSpeed.setEnabled(false);
        root.addAndMakeVisible(autoSpeed);
        for (auto* k : { &autoFlex, &autoHuman, &autoVibrato, &autoTracking, &autoFormant, &autoThroat, &autoTranspose, &autoDetune })
            root.addAndMakeVisible(*k);

        // APVTS attachments
        auto attachKnob = [&](Knob& k, const char* id, std::unique_ptr<juce::SliderParameterAttachment>& a) {
            auto* prm = p.apvts.getParameter(id);
            a = std::make_unique<juce::SliderParameterAttachment>(*dynamic_cast<juce::RangedAudioParameter*>(prm), k, nullptr);
            k.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
            k.snapDisplay();
        };
        attachKnob(strengthKnob, "strength", aStrength);
        attachKnob(smoothKnob, "smooth", aSmooth);
        attachKnob(glitchKnob, "glitch", aGlitch);
        attachKnob(holdKnob, "hold", aHold);
        attachKnob(formantKnob, "formant", aFormant);
        attachKnob(humanKnob, "human", aHuman);
        attachKnob(regionFadeKnob, "fade", aFade);

        regionPctKnob.setRange(0.0, 100.0, 1.0);
        regionPctKnob.setDoubleClickReturnValue(true, 0.0);
        regionPctKnob.snapDisplay();

        octaveSwitch.snap();
        consonantsSwitch.snap();
        aOctave = std::make_unique<juce::ButtonParameterAttachment>(*dynamic_cast<juce::RangedAudioParameter*>(p.apvts.getParameter("octave")), octaveSwitch, nullptr);
        aCons   = std::make_unique<juce::ButtonParameterAttachment>(*dynamic_cast<juce::RangedAudioParameter*>(p.apvts.getParameter("consonants")), consonantsSwitch, nullptr);

        // Callbacks
        loadBtn.onClick = [this]() { chooseFile(); };
        themeToggle.onClick = [this]() {
            proc.setDarkUi(!proc.isDarkUi());
            themeTarget = proc.isDarkUi() ? 0.0f : 1.0f;
            themeToggle.setLight(!proc.isDarkUi());
        };
        rewindBtn.onClick = [this]() {
            proc.rewindTimeline();
            graph.onRewind();
            syncTransportUi();
        };
        playBtn.onClick = [this]() {
            if (!proc.togglePreviewPlay() && !proc.hostPlaying.load())
                noCaptureNoticeUntil = nowSec() + 3.0;
            syncTransportUi();
        };

        regionBtn.onClick = [this]() { graph.toggleMark(); syncRegionUi(); };
        removeBtn.onClick = [this]() { graph.removeSelected(); syncRegionUi(); };
        regionPctKnob.onValueChange = [this]() {
            if (!syncingRegion) graph.setSelectedPct((float) regionPctKnob.getValue() / 100.0f);
        };
        graph.onSelectionChanged = [this]() { syncRegionUi(); };

        // Vocal Contour power toggle -> drives strength parameter cleanly
        vcPower.onClick = [this]() {
            auto* prm = dynamic_cast<juce::RangedAudioParameter*>(proc.apvts.getParameter("strength"));
            if (!prm) return;
            const float cur = proc.apvts.getRawParameterValue("strength")->load();
            if (vcPower.getToggleState())
            {
                const float restore = savedStrength > 1.0f ? savedStrength : 100.0f;
                prm->setValueNotifyingHost(prm->convertTo0to1(restore));
            }
            else
            {
                if (cur > 1.0f) savedStrength = cur;
                prm->setValueNotifyingHost(prm->convertTo0to1(0.0f));
            }
            syncPowerFromStrength();
        };

        strengthKnob.onValueChange = [this]() {
            const float cur = (float) strengthKnob.getValue();
            if (cur > 0.5f) savedStrength = cur;
            syncPowerFromStrength();
        };

        themeMix = themeTarget = proc.isDarkUi() ? 0.0f : 1.0f;
        pal = Palette::mix(dark, light, themeMix);
        themeToggle.setLight(!proc.isDarkUi(), true);

        syncPowerFromStrength();
        syncRegionUi();
        startTimerHz(30);
        layout();
    }

    ~Impl() override { stopTimer(); }

    // ------------------------------------------------------------------------
    // Strict 4px grid layout on 1200 x 820 canvas
    // ------------------------------------------------------------------------
    void layout()
    {
        root.setBounds(0, 0, (int) kW, (int) kH);

        // Row 1: Top bar (12, 12, 1176, 56)
        loadBtn.setBounds(536, 24, 136, 32);
        themeToggle.setBounds(1128, 28, 44, 24);

        // Row 2: Editor card (12, 80, 1176, 380)
        // Toolbar: y=80..124
        curveChips.setBounds(814, 88, 248, 28);
        zoomPill.setBounds(1070, 88, 102, 28);
        // Stage: y=124..424 (h=300)
        const juce::Rectangle<int> stageR(13, 124, 1174, 300);
        graph.setBounds(stageR);
        stageNotice.setBounds(stageR);
        dropOverlay.setBounds(12, 80, 1176, 380);
        // Overview strip: y=424..459 (h=35, inside bottom of editor card)
        overview.setBounds(13, 424, 1174, 35);

        // Row 3: Transport, Region & Live Telemetry bar (12, 472, 1176, 52)
        rewindBtn.setBounds(26, 484, 28, 28);
        playBtn.setBounds(60, 481, 34, 34);
        regionBtn.setBounds(112, 482, 108, 32);
        removeBtn.setBounds(226, 482, 68, 32);
        regionReadout.setBounds(302, 484, 218, 28);
        regionPctKnob.setBounds(528, 480, 88, 36);
        regionFadeKnob.setBounds(622, 480, 88, 36);
        liveTelemetry.setBounds(726, 482, 446, 32);

        // Row 4: 3-column Studio Rack (y=536, h=272)
        // Unit 1: Vocal Contour (x=12, w=420, h=272)
        const int u1x = 12, u1y = 536;
        vcPower.setBounds(u1x + 14, u1y + 6, 28, 28);
        offsetBox.setBounds(u1x + 16, u1y + 52, 190, 44);
        nudgeBox.setBounds(u1x + 214, u1y + 52, 190, 44);
        strengthKnob.setBounds(u1x + 12, u1y + 108, 86, 108);
        Knob* vcKnobs[] = { &smoothKnob, &glitchKnob, &holdKnob, &formantKnob, &humanKnob };
        for (int i = 0; i < 5; ++i)
            vcKnobs[i]->setBounds(u1x + 102 + i * 61, u1y + 116, 60, 88);
        octaveSwitch.setBounds(u1x + 16, u1y + 228, 166, 28);
        consonantsSwitch.setBounds(u1x + 188, u1y + 228, 218, 28);

        // Unit 2: Manual tune (x=444, w=252, h=272)
        const int u2x = 444, u2y = 536;
        manualPower.setBounds(u2x + 14, u2y + 6, 28, 28);
        Knob* mKnobs[] = { &manualPitch, &manualVibrato, &manualDrift, &manualFormant, &manualLevel };
        for (int i = 0; i < 5; ++i)
            mKnobs[i]->setBounds(u2x + 16 + i * 44, u2y + 88, 44, 72);
        manualSkipSwitch.setBounds(u2x + 16, u2y + 228, 152, 28);

        // Unit 3: Auto tune (x=708, w=480, h=272)
        const int u3x = 708, u3y = 536;
        autoPower.setBounds(u3x + 14, u3y + 6, 28, 28);
        autoSpeed.setBounds(u3x + 200, u3y + 108, 78, 104);
        Knob* aTop[] = { &autoFlex, &autoHuman, &autoVibrato, &autoTracking };
        Knob* aBot[] = { &autoFormant, &autoThroat, &autoTranspose, &autoDetune };
        for (int i = 0; i < 4; ++i)
        {
            aTop[i]->setBounds(u3x + 282 + i * 46, u3y + 56, 45, 76);
            aBot[i]->setBounds(u3x + 282 + i * 46, u3y + 144, 45, 76);
        }
    }

    void resized()
    {
        const float s = (float) owner.getWidth() / kW;
        root.setTransform(juce::AffineTransform::scale(s));
        layout();
    }

    // ------------------------------------------------------------------------
    // Root Canvas Painting (Cards, Headers, Recessed Wells, Coming Soon shells)
    // ------------------------------------------------------------------------
    void paintRoot(Graphics& g)
    {
        g.fillAll(pal.bg);

        const Rectf rTop(12.0f, 12.0f, 1176.0f, 56.0f);
        const Rectf rEdit(12.0f, 80.0f, 1176.0f, 380.0f);
        const Rectf rTrans(12.0f, 472.0f, 1176.0f, 52.0f);
        const Rectf rUnit1(12.0f, 536.0f, 420.0f, 272.0f);
        const Rectf rUnit2(444.0f, 536.0f, 252.0f, 272.0f);
        const Rectf rUnit3(708.0f, 536.0f, 480.0f, 272.0f);

        for (auto r : { rTop, rEdit, rTrans, rUnit1, rUnit2, rUnit3 })
            drawOuterNeoShadow(g, r, 16.0f, pal, true);

        drawNeoCardSurface(g, rTop, 16.0f, pal);
        drawNeoCardSurface(g, rEdit, 16.0f, pal);
        drawNeoCardSurface(g, rTrans, 16.0f, pal);
        drawNeoCardSurface(g, rUnit1, 16.0f, pal);
        drawNeoCardSurface(g, rUnit2, 16.0f, pal);
        drawNeoCardSurface(g, rUnit3, 16.0f, pal);

        paintHeader(g, rTop);
        paintEditorToolbar(g, rEdit);
        paintRegionBarDivider(g, rTrans);
        paintUnit1Chrome(g, rUnit1);
        paintUnit2Chrome(g, rUnit2);
        paintUnit3Chrome(g, rUnit3);
    }

    void paintHeader(Graphics& g, Rectf rTop)
    {
        // Brand mark: flat 32x32 rounded-square studio-red tile with vocal-contour wave stroke
        const Rectf mark(rTop.getX() + 16.0f, rTop.getCentreY() - 16.0f, 32.0f, 32.0f);
        drawNeoRaised(g, mark, 10.0f, pal.accent, pal, false, true, true);
        {
            Path w;
            const float x0 = mark.getX() + 6.0f, ym = mark.getCentreY();
            w.startNewSubPath(x0, ym + 1.0f);
            w.cubicTo(x0 + 3.0f, ym + 1.0f, x0 + 3.5f, ym - 5.5f, x0 + 6.5f, ym - 5.5f);
            w.cubicTo(x0 + 9.5f, ym - 5.5f, x0 + 10.0f, ym + 5.5f, x0 + 13.5f, ym + 5.5f);
            w.cubicTo(x0 + 16.5f, ym + 5.5f, x0 + 17.0f, ym - 1.0f, x0 + 20.0f, ym - 1.0f);
            g.setColour(pal.accentInk);
            g.strokePath(w, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        // Serif wordmark + subtitle
        g.setColour(pal.ink);
        g.setFont(serif(20.0f));
        g.drawText("Vocal Contour", Rectf(70.0f, 18.0f, 150.0f, 22.0f), juce::Justification::centredLeft);
        g.setColour(pal.ink3);
        g.setFont(sans(11.0f));
        g.drawText("Real-time pitch matching", Rectf(70.0f, 40.0f, 150.0f, 14.0f), juce::Justification::centredLeft);

        // Divider
        g.setColour(pal.border);
        g.fillRect(228.0f, rTop.getCentreY() - 16.0f, 1.0f, 32.0f);

        // Reference strip
        g.setColour(pal.ink3);
        g.setFont(sans(12.0f));
        g.drawText("Reference", Rectf(244.0f, 12.0f, 62.0f, 56.0f), juce::Justification::centredLeft);

        const auto st = proc.referenceState();
        const auto info = proc.engine.referenceInfo();
        String refTitle = proc.referenceName().isEmpty() ? String("No reference loaded") : proc.referenceName();
        String refMeta;
        Colour metaColor = pal.ink3;

        if (st == VocalContourProcessor::RefReading)
        {
            refMeta = "Reading audio file";
        }
        else if (st == VocalContourProcessor::RefAnalysing)
        {
            const int pct = (int) std::lround(proc.engine.referenceProgress() * 100.0f);
            refMeta = String("Tracking pitch ") + String(juce::CharPointer_UTF8("\xc2\xb7")) + " " + String(pct) + "%";
        }
        else if (st == VocalContourProcessor::RefReady)
        {
            int voiced = 0;
            if (info.clean) for (float v : *info.clean) if (!std::isnan(v)) ++voiced;
            const int pct = (info.clean && !info.clean->empty())
                          ? (int) std::lround(100.0 * voiced / (double) info.clean->size()) : 0;
            refMeta = timeText(info.seconds) + " " + String(juce::CharPointer_UTF8("\xc2\xb7")) + " " + String(pct) + "% pitched";
        }
        else if (st == VocalContourProcessor::RefFailed)
        {
            refMeta = "Unusable audio file";
            metaColor = pal.bad;
        }
        else
        {
            refMeta = "Drop a solo vocal or load a file";
        }

        const bool busy = (st == VocalContourProcessor::RefReading || st == VocalContourProcessor::RefAnalysing);
        g.setColour(pal.ink);
        g.setFont(sans(13.0f, true));
        g.drawText(refTitle, Rectf(314.0f, 20.0f, 212.0f, 16.0f), juce::Justification::centredLeft, true);

        g.setColour(metaColor);
        g.setFont(mono(11.0f));
        g.drawText(refMeta, Rectf(314.0f, busy ? 36.0f : 38.0f, 212.0f, 14.0f), juce::Justification::centredLeft, true);

        if (busy)
        {
            Rectf pbar(314.0f, 52.0f, 212.0f, 4.0f);
            drawNeoInset(g, pbar, 2.0f, pal.well, pal);
            const float p = st == VocalContourProcessor::RefAnalysing ? juce::jlimit(0.0f, 1.0f, proc.engine.referenceProgress()) : 0.05f;
            g.setColour(pal.accent);
            g.fillRoundedRectangle(pbar.withWidth(juce::jmax(6.0f, pbar.getWidth() * p)), 2.0f);
        }

        // Right block: Host pill + Latency pill
        const bool hostRun = proc.hostPlaying.load();
        const bool prevRun = !hostRun && proc.isPreviewPlaying();
        const bool showHint = !hostRun && !prevRun && nowSec() < noCaptureNoticeUntil;
        const double sr = juce::jmax(1.0, proc.engine.sampleRate());
        const double hostSec = proc.currentTimelineSeconds();
        const int latMs = (int) std::lround(1000.0 * proc.engine.latencySamples() / sr);

        const Rectf latPill(814.0f, 26.0f, 124.0f, 28.0f);
        drawNeoInset(g, latPill, 14.0f, pal.well, pal);
        g.setColour(pal.ink2);
        g.setFont(mono(11.5f));
        g.drawText("Latency " + String(latMs) + " ms", latPill, juce::Justification::centred);

        const Rectf hostPill(948.0f, 26.0f, 168.0f, 28.0f);
        drawNeoInset(g, hostPill, 14.0f, pal.well, pal);

        const Rectf led(hostPill.getX() + 12.0f, hostPill.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour(hostRun ? pal.ok : (prevRun ? pal.accent : (showHint ? pal.warn : pal.ink3.withAlpha(0.45f))));
        g.fillEllipse(led);

        if (showHint)
        {
            g.setColour(pal.ink);
            g.setFont(sans(11.5f));
            g.drawText("Play in DAW once first",
                       Rectf(led.getRight() + 8.0f, hostPill.getY(), hostPill.getWidth() - 32.0f, hostPill.getHeight()),
                       juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour(pal.ink2);
            g.setFont(sans(12.0f));
            g.drawText(hostRun ? "Host playing" : (prevRun ? "Playing tuned" : "Host stopped"),
                       Rectf(led.getRight() + 8.0f, hostPill.getY(), 82.0f, hostPill.getHeight()),
                       juce::Justification::centredLeft);

            g.setColour(pal.ink);
            g.setFont(mono(12.0f));
            g.drawText(timeText(hostSec), hostPill.withTrimmedRight(12.0f), juce::Justification::centredRight);
        }
    }

    void paintEditorToolbar(Graphics& g, Rectf rEdit)
    {
        const Rectf bar = rEdit.withHeight(44.0f);
        g.setColour(pal.border);
        g.drawHorizontalLine((int) bar.getBottom() - 1, bar.getX(), bar.getRight());

        // Locked Manual tune tools well (8 icons, 0.35 opacity)
        const Rectf toolsWell(bar.getX() + 16.0f, bar.getCentreY() - 14.0f, 232.0f, 28.0f);
        drawNeoInset(g, toolsWell, 10.0f, pal.well, pal);
        for (int i = 0; i < 8; ++i)
        {
            Rectf cell(toolsWell.getX() + 4.0f + (float) i * 28.0f, toolsWell.getY() + 3.0f, 28.0f, 22.0f);
            drawLockToolIcon(g, i, cell, pal.ink3.withAlpha(0.38f));
        }

        // Hint text
        g.setColour(pal.ink3);
        g.setFont(sans(12.0f));
        const String dot = String(" ") + String(juce::CharPointer_UTF8("\xc2\xb7")) + " ";
        g.drawText("Drag regions to edit" + dot + "Middle-drag to pan or move region" + dot + "Click ruler to seek",
                   Rectf(toolsWell.getRight() + 12.0f, bar.getY(), 530.0f, bar.getHeight()),
                   juce::Justification::centredLeft, true);
    }

    void paintRegionBarDivider(Graphics& g, Rectf rTrans)
    {
        g.setColour(pal.border);
        g.fillRect(102.0f, rTrans.getCentreY() - 14.0f, 1.0f, 28.0f);
        g.fillRect(716.0f, rTrans.getCentreY() - 14.0f, 1.0f, 28.0f);
    }

    void paintUnitHeader(Graphics& g, Rectf unitR, const String& title, const String& note, bool isSoon, bool isOn)
    {
        const Rectf head = unitR.withHeight(40.0f);
        g.setColour(pal.border);
        g.drawHorizontalLine((int) head.getBottom() - 1, head.getX(), head.getRight());

        g.setColour(isSoon ? pal.ink2 : (isOn ? pal.ink : pal.ink2));
        g.setFont(sans(14.0f, true));
        const float titleW = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), title) + 8.0f;
        g.drawText(title, Rectf(head.getX() + 48.0f, head.getY(), titleW, head.getHeight()), juce::Justification::centredLeft);

        if (note.isNotEmpty())
        {
            g.setColour(pal.ink3);
            g.setFont(sans(12.0f));
            g.drawText(note, Rectf(head.getX() + 48.0f + titleW + 4.0f, head.getY(), 160.0f, head.getHeight()),
                       juce::Justification::centredLeft, true);
        }

        if (isSoon)
        {
            const Rectf badge(head.getRight() - 16.0f - 86.0f, head.getCentreY() - 10.0f, 86.0f, 20.0f);
            drawNeoInset(g, badge, 10.0f, pal.well, pal);
            g.setColour(pal.ink3);
            g.setFont(sans(11.0f, true));
            g.drawText("Coming soon", badge, juce::Justification::centred);
        }
    }

    void paintUnit1Chrome(Graphics& g, Rectf u1)
    {
        paintUnitHeader(g, u1, "Vocal Contour", "Follows reference", false, vcPower.getToggleState());
    }

    void paintUnit2Chrome(Graphics& g, Rectf u2)
    {
        paintUnitHeader(g, u2, "Manual tune", "", true, false);
        const float x = u2.getX() + 16.0f, w = u2.getWidth() - 32.0f;

        g.beginTransparencyLayer(0.38f);

        // LCD
        Rectf lcd(x, u2.getY() + 52.0f, w, 28.0f);
        g.setColour(pal.well);
        g.fillRoundedRectangle(lcd, 10.0f);
        g.setColour(pal.border);
        g.drawRoundedRectangle(lcd.reduced(0.5f), 10.0f, 1.0f);
        g.setColour(pal.ink2);
        g.setFont(mono(11.5f));
        g.drawText("Note editing unavailable yet", lcd.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);

        // Dimmed faders
        paintDimmedFader(g, Rectf(x, u2.getY() + 168.0f, w, 20.0f), "Correct pitch", "0 %", pal);
        paintDimmedFader(g, Rectf(x, u2.getY() + 194.0f, w, 20.0f), "Flatten drift", "0 %", pal);

        // Dimmed Reset button
        Rectf resetR(u2.getRight() - 16.0f - 54.0f, u2.getY() + 230.0f, 54.0f, 24.0f);
        g.setColour(pal.raised);
        g.fillRoundedRectangle(resetR, 10.0f);
        g.setColour(pal.border);
        g.drawRoundedRectangle(resetR.reduced(0.5f), 10.0f, 1.0f);
        g.setColour(pal.ink2);
        g.setFont(sans(11.5f, true));
        g.drawText("Reset", resetR, juce::Justification::centred);

        g.endTransparencyLayer();
    }

    void paintUnit3Chrome(Graphics& g, Rectf u3)
    {
        paintUnitHeader(g, u3, "Auto tune", "Real time", true, false);
        const float x = u3.getX() + 16.0f;

        g.beginTransparencyLayer(0.38f);

        // Left column (176px wide)
        paintDimmedSelect(g, Rectf(x, u3.getY() + 54.0f, 58.0f, 28.0f), "C", pal);
        paintDimmedSelect(g, Rectf(x + 66.0f, u3.getY() + 54.0f, 110.0f, 28.0f), "Chromatic", pal);
        paintDimmedMiniKeys(g, Rectf(x, u3.getY() + 92.0f, 176.0f, 56.0f), pal);
        paintDimmedSelect(g, Rectf(x, u3.getY() + 158.0f, 96.0f, 28.0f), "Alto / tenor", pal);

        Rectf detBtn(x + 104.0f, u3.getY() + 158.0f, 72.0f, 28.0f);
        g.setColour(pal.raised);
        g.fillRoundedRectangle(detBtn, 10.0f);
        g.setColour(pal.border);
        g.drawRoundedRectangle(detBtn.reduced(0.5f), 10.0f, 1.0f);
        g.setColour(pal.ink2);
        g.setFont(sans(11.5f, true));
        g.drawText("Detect key", detBtn, juce::Justification::centred);

        // Pitch LCD
        Rectf pitchLcd(x, u3.getY() + 226.0f, 176.0f, 28.0f);
        g.setColour(pal.well);
        g.fillRoundedRectangle(pitchLcd, 10.0f);
        g.setColour(pal.border);
        g.drawRoundedRectangle(pitchLcd.reduced(0.5f), 10.0f, 1.0f);
        g.setColour(pal.ink2);
        g.setFont(mono(11.5f));
        g.drawText("--", pitchLcd.withTrimmedLeft(12.0f).withWidth(32.0f), juce::Justification::centredLeft);
        g.setColour(pal.ink);
        g.drawText("--", pitchLcd.withTrimmedRight(12.0f), juce::Justification::centredRight);
        Rectf centsBar(pitchLcd.getX() + 52.0f, pitchLcd.getCentreY() - 2.5f, 72.0f, 5.0f);
        g.setColour(pal.borderStrong);
        g.fillRect(centsBar.getCentreX() - 0.5f, centsBar.getY(), 1.0f, centsBar.getHeight());
        g.setColour(pal.border);
        g.drawVerticalLine((int) centsBar.getX(), centsBar.getY(), centsBar.getBottom());
        g.drawVerticalLine((int) centsBar.getRight(), centsBar.getY(), centsBar.getBottom());

        g.endTransparencyLayer();
    }

    // ------------------------------------------------------------------------
    // Timer & State sync
    // ------------------------------------------------------------------------
    void syncPowerFromStrength()
    {
        const float cur = proc.apvts.getRawParameterValue("strength")->load();
        const bool on = cur > 0.5f;
        if (vcPower.getToggleState() != on)
            vcPower.setToggleState(on, juce::dontSendNotification);

        const float bodyAlpha = on ? 1.0f : 0.48f;
        juce::Component* bodyComps[] = {
            &offsetBox, &nudgeBox, &strengthKnob,
            &smoothKnob, &glitchKnob, &holdKnob, &formantKnob, &humanKnob,
            &octaveSwitch, &consonantsSwitch
        };
        for (auto* c : bodyComps)
        {
            c->setAlpha(bodyAlpha);
        }
        for (auto* k : { &smoothKnob, &glitchKnob, &holdKnob, &formantKnob, &humanKnob })
            k->setEnabled(on);
        root.repaint(12, 536, 420, 44);
    }

    void syncRegionUi()
    {
        const bool sel = graph.hasSelection();
        const bool open = graph.markOpen();
        const String label = open ? "End region" : "Start region";
        if (regionBtn.getButtonText() != label) regionBtn.setButtonText(label);
        regionBtn.setStyle(open ? NeoButton::Style::PillAccent : NeoButton::Style::PillNeutral);
        removeBtn.setEnabled(sel);
        regionPctKnob.setEnabled(sel);
        if (!regionPctKnob.isMouseButtonDown())
        {
            syncingRegion = true;
            regionPctKnob.setValue(sel ? graph.selectedPct() * 100.0f : 0.0, juce::dontSendNotification);
            syncingRegion = false;
        }
    }

    void syncTransportUi()
    {
        const bool hostPlay = proc.hostPlaying.load();
        playBtn.setEnabled(!hostPlay);
        rewindBtn.setEnabled(!hostPlay);
        playBtn.setPlayingState(proc.isAnyPlaying());
    }

    void timerCallback() override
    {
        const float want = proc.isDarkUi() ? 0.0f : 1.0f;
        if (want != themeTarget) { themeTarget = want; themeToggle.setLight(!proc.isDarkUi()); }

        if (std::fabs(themeMix - themeTarget) > 0.002f)
        {
            themeMix = approach(themeMix, themeTarget, 0.033f, 16.0f);
            pal = Palette::mix(dark, light, themeMix);
            owner.repaint();
            repaintTree(&root);
        }
        else if (themeMix != themeTarget)
        {
            themeMix = themeTarget;
            pal = Palette::mix(dark, light, themeMix);
            owner.repaint();
            repaintTree(&root);
        }

        root.repaint(12, 12, 1176, 56);
        syncTransportUi();
        syncPowerFromStrength();
        syncRegionUi();
    }

    static void repaintTree(juce::Component* c)
    {
        c->repaint();
        for (auto* ch : c->getChildren()) repaintTree(ch);
    }

    void chooseFile()
    {
        juce::File start = proc.referencePath().isNotEmpty()
                         ? juce::File(proc.referencePath()).getParentDirectory()
                         : juce::File::getSpecialLocation(juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser>("Choose the reference vocal", start, "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& fc) {
                                 const auto f = fc.getResult();
                                 if (f.existsAsFile()) proc.loadReference(f);
                             });
    }

    VocalContourEditor& owner;
    VocalContourProcessor& proc;
    Palette dark, light, pal;
    float themeMix = 0.0f, themeTarget = 0.0f;
    float savedStrength = 100.0f;
    double noCaptureNoticeUntil = 0.0;
    bool syncingRegion = false;

    Root root;
    NeoButton loadBtn;
    ThemeToggle themeToggle;

    GraphView graph;
    OverviewView overview;
    CurveChips curveChips;
    ZoomPill zoomPill;
    StageNotice stageNotice;
    DropOverlay dropOverlay;

    TransportButton rewindBtn, playBtn;
    NeoButton regionBtn, removeBtn;
    RegionReadout regionReadout;
    Knob regionPctKnob, regionFadeKnob;
    LiveTelemetryView liveTelemetry;

    PowerButton vcPower;
    Knob strengthKnob, smoothKnob, glitchKnob, holdKnob, formantKnob, humanKnob;
    NumberBox offsetBox, nudgeBox;
    NeoSwitch octaveSwitch, consonantsSwitch;

    PowerButton manualPower;
    Knob manualPitch, manualVibrato, manualDrift, manualFormant, manualLevel;
    NeoSwitch manualSkipSwitch;

    PowerButton autoPower;
    Knob autoSpeed, autoFlex, autoHuman, autoVibrato, autoTracking, autoFormant, autoThroat, autoTranspose, autoDetune;

    std::unique_ptr<juce::SliderParameterAttachment> aStrength, aSmooth, aGlitch, aHold, aFormant, aHuman, aFade;
    std::unique_ptr<juce::ButtonParameterAttachment> aOctave, aCons;
    std::unique_ptr<juce::FileChooser> chooser;
};

// ============================================================================
// VocalContourEditor public methods
// ============================================================================

VocalContourEditor::VocalContourEditor(VocalContourProcessor& p) : AudioProcessorEditor(&p)
{
    constrainer.setFixedAspectRatio((double) kW / (double) kH);
    constrainer.setSizeLimits(900, 615, 1800, 1230);
    setConstrainer(&constrainer);
    setResizable(true, false);
    impl = std::make_unique<Impl>(*this, p);
    setSize((int) kW, (int) kH);
}

VocalContourEditor::~VocalContourEditor() = default;

void VocalContourEditor::paint(Graphics& g)
{
    g.fillAll(impl ? impl->pal.bg : Colour(0xff181512));
}

void VocalContourEditor::resized()
{
    if (impl) impl->resized();
}

bool VocalContourEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (auto& f : files)
    {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".ogg" || ext == ".aif" || ext == ".aiff")
            return true;
    }
    return false;
}

void VocalContourEditor::fileDragEnter(const juce::StringArray&, int, int)
{
    if (impl) impl->dropOverlay.setActive(true);
}

void VocalContourEditor::fileDragExit(const juce::StringArray&)
{
    if (impl) impl->dropOverlay.setActive(false);
}

void VocalContourEditor::filesDropped(const juce::StringArray& files, int, int)
{
    if (!impl) return;
    impl->dropOverlay.setActive(false);
    for (auto& f : files)
    {
        if (isInterestedInFileDrag(juce::StringArray(f)))
        {
            impl->proc.loadReference(juce::File(f));
            break;
        }
    }
}
