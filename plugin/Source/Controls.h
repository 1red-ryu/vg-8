// Colours and the small controls of the panel
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../gui/Skin.h"

namespace vg8ui
{
using namespace juce;
using vg8skin::real; using vg8skin::film; using vg8skin::kInk; using vg8skin::kInkDim; using vg8skin::kOrange;

inline const Colour kBody (0xff33363b), kCheek (0xff26282c), kLine (0xff15161a), kText (0xffd9dbdf), kDim (0xff8f949c),
    kKey (0xffc9ccd1), kKeyDown (0xff8e939b), kLcdOff (0xffbccab0), kLcdOn (0xff1c2a24), kRed (0xffff3a28), kRedOff (0xff33100d), kAccent (0xffe0a040);

inline Colour accent() { return real() ? kOrange : kAccent; }
inline Font font (float h, bool bold = false) { return Font (FontOptions ("Arial", h, bold ? Font::bold : Font::plain)); }

inline void text (Graphics& g, const String& s, float x, float y, float h, Colour c = kText, bool bold = false, Justification j = Justification::centred, float w = 200)
{
    g.setColour (c);
    g.setFont (font (h, bold));
    const float left = j.testFlags (Justification::left) ? x : x - w / 2;
    g.drawText (s, Rectangle<float> (left, y - h, w, h * 2), j, false);
}
// ---------------------------------------------------------------------------------------------------------------------

// A push button of the unit. The left button presses it; the right button holds it down until the next click, for
// combinations of two (PLAY + VALUE for the contrast, S1 + a pedal).
class Press : public Component, public SettableTooltipClient
{
public:
    std::function<void (bool)> onPress;
    std::function<void (Graphics&, Rectangle<float>, bool)> draw;
    bool down() const { return m_down || m_latched; }
    std::function<bool (Graphics&, const Press&)> rendered;     // the key is part of the rendered case
    void mouseDown (const MouseEvent& e) override
    {
        if (m_latched) { m_latched = false; set (false); return; }
        if (e.mods.isPopupMenu()) { m_latched = true; set (true); return; }
        m_down = true;
        set (true);
    }
    void mouseUp (const MouseEvent&) override { if (m_down) { m_down = false; set (false); } }
    void paint (Graphics& g) override
    {
        if (! real() || ! rendered || ! rendered (g, *this)) draw (g, getLocalBounds().toFloat(), down());
        if (m_latched) { g.setColour (accent()); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 3, 2); }
    }
private:
    void set (bool on) { onPress (on); repaint(); }
    bool m_down = false, m_latched = false;
};

// Endless VALUE dial: drag round it, or use the wheel. One detent is one click of the encoder.
class Dial final : public Component, public SettableTooltipClient
{
public:
    std::function<const Image&()> frames;   // 48 rendered ones, eight in a row, 112 points each
    std::function<void (int)> onTurn;
    void paint (Graphics& g) override
    {
        if (real() && frames)
        {
            const auto& f = frames();
            const int n = ((int) std::floor (m_angle / MathConstants<float>::twoPi * 48 + 0.5f) % 48 + 48) % 48, w = f.getWidth() / 8;
            const auto c = getLocalBounds().toFloat().getCentre();
            Path round; round.addEllipse (Rectangle<float> (103, 103).withCentre (c));
            const Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (round);
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (f, Rectangle<float> (112, 112).withCentre (c).toNearestInt().getX(), Rectangle<float> (112, 112).withCentre (c).toNearestInt().getY(), 112, 112, n % 8 * w, n / 8 * w, w, w);
            return;
        }
        const auto b = getLocalBounds().toFloat().reduced (2);
        g.setGradientFill (ColourGradient (Colour (0xff4a4d53), b.getCentreX(), b.getY(), Colour (0xff1f2024), b.getCentreX(), b.getBottom(), false));
        g.fillEllipse (b);
        g.setColour (kLine);
        g.drawEllipse (b, 1.5f);
        const float r = b.getWidth() / 2, d = r * 0.36f;
        const auto c = b.getCentre().getPointOnCircumference (r * 0.62f, m_angle);
        g.setGradientFill (ColourGradient (Colour (0xff17181b), c.x, c.y - d, Colour (0xff3d4046), c.x, c.y + d, false));
        g.fillEllipse (c.x - d, c.y - d, d * 2, d * 2);
    }
    void mouseDown (const MouseEvent& e) override { m_last = angle (e); m_rest = 0; }
    void mouseDrag (const MouseEvent& e) override
    {
        const float a = angle (e);
        float d = a - m_last;
        if (d > MathConstants<float>::pi) d -= MathConstants<float>::twoPi;
        if (d < -MathConstants<float>::pi) d += MathConstants<float>::twoPi;
        m_last = a;
        move (d);
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        m_wheel += (w.isReversed ? -w.deltaY : w.deltaY) / 0.234f;     // one notch of a wheel on Windows
        if (w.isInertial) return;
        const int n = (int) m_wheel;
        if (n != 0) { m_wheel -= (float) n; turn (n); m_angle += (float) n * kStep; repaint(); }
    }
private:
    static constexpr float kStep = MathConstants<float>::twoPi / 24;
    float angle (const MouseEvent& e) const { return getLocalBounds().toFloat().getCentre().getAngleToPoint (e.position); }
    void move (float d)
    {
        m_angle += d;
        m_rest += d / kStep;
        const int n = (int) m_rest;
        if (n != 0) { m_rest -= (float) n; turn (n); }
        repaint();
    }
    void turn (int n) { onTurn (n); }
    float m_angle = 1.1f, m_last = 0, m_rest = 0, m_wheel = 0;
};

// Knob on a parameter
class Knob final : public Slider
{
public:
    Knob (AudioProcessorValueTreeState& s, const char* id) : Slider (RotaryHorizontalVerticalDrag, NoTextBox)
    {
        setPopupDisplayEnabled (true, false, nullptr);
        m_att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, id, *this);
        setDoubleClickReturnValue (true, s.getParameterRange (id).convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    }
    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced (2);
        const float a = jmap ((float) valueToProportionOfLength (getValue()), -2.4f, 2.4f);
        if (real())     // the body is in the picture
        {
            const auto c = b.getCentre(); const float r = b.getWidth() / 2 - 2;
            const auto p = c.getPointOnCircumference (r * 0.62f, a), q = c.getPointOnCircumference (r * 0.30f, a);
            g.setColour (Colours::black.withAlpha (0.6f)); g.drawLine ({ q.translated (0.8f, 1), p.translated (0.8f, 1) }, 2.4f);
            g.setColour (kInk); g.drawLine ({ q, p }, 2.f);
            return;
        }
        g.setGradientFill (ColourGradient (Colour (0xff4a4d53), b.getCentreX(), b.getY(), Colour (0xff1a1b1e), b.getCentreX(), b.getBottom(), false));
        g.fillEllipse (b);
        g.setColour (kLine);
        g.drawEllipse (b, 1.2f);
        const auto c = b.getCentre();
        g.setColour (kText);
        g.drawLine ({ c.getPointOnCircumference (b.getWidth() * 0.18f, a), c.getPointOnCircumference (b.getWidth() * 0.44f, a) }, 2.2f);
    }
private:
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> m_att;
};

// A row of names, one of them picked
class Segments : public Component, public SettableTooltipClient
{
public:
    explicit Segments (StringArray labels) : m_labels (std::move (labels)) {}
    std::function<void (int)> onPick;
    void set (int v) { if (v != m_value) { m_value = v; repaint(); } }
    void setLabels (const StringArray& l) { if (l != m_labels) { m_labels = l; repaint(); } }
    int value() const { return m_value; }
    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced (0.5f);
        if (real())
        {
            const float w = b.getWidth() / (float) jmax (1, m_labels.size());
            for (int i = 0; i < m_labels.size(); ++i)
            {
                const Rectangle<float> r (b.getX() + w * (float) i, b.getY(), w, b.getHeight());
                g.setFont (font (11.5f, true));
                if (i == m_value) { vg8skin::cap (g, r.reduced (2), false); vg8skin::glowText (g, m_labels[i], r, Justification::centred, kOrange); }
                else { g.setColour (i == m_hover ? kInk : kInkDim); g.drawText (m_labels[i], r, Justification::centred, false); }
            }
            return;
        }
        g.setColour (kLine);
        g.fillRoundedRectangle (b, 4);
        const float w = b.getWidth() / (float) jmax (1, m_labels.size());
        for (int i = 0; i < m_labels.size(); ++i)
        {
            const Rectangle<float> r (b.getX() + w * (float) i, b.getY(), w, b.getHeight());
            if (i == m_value) { g.setColour (kKey); g.fillRoundedRectangle (r.reduced (2), 3); }
            g.setColour (i == m_value ? Colours::black : i == m_hover ? kText : kDim);
            g.setFont (font (11.5f, true));
            g.drawText (m_labels[i], r, Justification::centred, false);
        }
    }
    void mouseDown (const MouseEvent& e) override { if (onPick) onPick (at (e)); }
    void mouseMove (const MouseEvent& e) override { if (const int h = at (e); h != m_hover) { m_hover = h; repaint(); } }
    void mouseExit (const MouseEvent&) override { m_hover = -1; repaint(); }
private:
    int at (const MouseEvent& e) const { return jlimit (0, m_labels.size() - 1, e.x * m_labels.size() / jmax (1, getWidth())); }
    StringArray m_labels;
    int m_value = 0, m_hover = -1;
};

// The same on a choice (or on/off) parameter
class Selector final : public Segments
{
public:
    Selector (AudioProcessorValueTreeState& s, const char* id, StringArray labels)
        : Segments (std::move (labels)), m_att (*s.getParameter (id), [this] (float v) { set (roundToInt (v)); })
    {
        onPick = [this] (int i) { m_att.setValueAsCompleteGesture ((float) i); };
        m_att.sendInitialUpdate();
    }
private:
    ParameterAttachment m_att;
};
}
