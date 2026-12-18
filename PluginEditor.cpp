#include "PluginEditor.h"

using namespace juce;
using APVTS = AudioProcessorValueTreeState;

// =====================================================================================
//  theme / drawing helpers
// =====================================================================================
Colour theme::rainbow (float t)
{
    static const Colour stops[] = { red, orange, yellow, green, cyan, blue, purple };
    t = jlimit (0.0f, 1.0f, t) * 6.0f;
    const int i = jmin (5, (int) t);
    return stops[i].interpolatedWith (stops[i + 1], t - (float) i);
}

namespace
{
    Font fnt (float h, bool bold = false)
    {
        return Font (FontOptions (h, bold ? Font::bold : Font::plain));
    }

    void styleLabel (Label& l, const String& text, float size = 11.0f, Colour c = theme::dim,
                     Justification j = Justification::centred)
    {
        l.setText (text, dontSendNotification);
        l.setJustificationType (j);
        l.setColour (Label::textColourId, c);
        l.setFont (fnt (size, true));
        l.setMinimumHorizontalScale (0.7f);
    }

    // chunky pixel box: square corners are notched, so it reads as pixel art at any size
    void pixelBox (Graphics& g, Rectangle<int> r, Colour fill, Colour border, int px = 2)
    {
        g.setColour (border);
        g.fillRect (r.reduced (px, 0));
        g.fillRect (r.reduced (0, px));
        const auto in = r.reduced (px);
        g.setColour (fill);
        g.fillRect (in.reduced (px, 0));
        g.fillRect (in.reduced (0, px));
    }

    void rainbowStripe (Graphics& g, Rectangle<int> r)
    {
        const int n = 7;
        for (int i = 0; i < n; ++i)
        {
            g.setColour (theme::rainbow ((float) i / (float) (n - 1)));
            const int x0 = r.getX() + r.getWidth() * i / n, x1 = r.getX() + r.getWidth() * (i + 1) / n;
            g.fillRect (x0, r.getY(), x1 - x0, r.getHeight());
        }
    }

    Colour bmColour (char c)
    {
        switch (c)
        {
            case 'K': return Colour (0xff15152e);
            case 'W': return Colour (0xfff4f8ff);
            case 'L': return Colour (0xffb7d8f5);
            case 'b': return Colour (0xff6fb4ee);
            case 'R': return theme::red;
            case 'O': return theme::orange;
            case 'Y': return theme::yellow;
            case 'G': return theme::green;
            case 'C': return theme::cyan;
            case 'P': return theme::purple;
            case 'M': return theme::pink;
            case 'm': return theme::pinkLight;
            default:  return Colours::transparentBlack;
        }
    }

    void drawBitmap (Graphics& g, int x, int y, int scale, std::initializer_list<const char*> rows)
    {
        int ry = 0;
        for (auto* row : rows)
        {
            for (int rx = 0; row[rx] != 0; ++rx)
            {
                if (row[rx] == '.') continue;
                g.setColour (bmColour (row[rx]));
                g.fillRect (x + rx * scale, y + ry * scale, scale, scale);
            }
            ++ry;
        }
    }

    void drawPixelPlanet (Graphics& g, int cx, int cy, int radius, int bs, Colour base, Colour ring)
    {
        auto block = [&] (int bx, int by, Colour c) { g.setColour (c); g.fillRect (cx + bx * bs, cy + by * bs, bs, bs); };
        auto ringPass = [&] (bool front)
        {
            for (int k = 0; k < 90; ++k)
            {
                const float a = MathConstants<float>::twoPi * (float) k / 90.0f;
                if ((std::sin (a) > 0.0f) != front) continue;
                const float ex = std::cos (a) * (float) radius * 1.75f, ey = std::sin (a) * (float) radius * 0.38f;
                const float rot = -0.35f;
                const int bx = (int) std::lround (ex * std::cos (rot) - ey * std::sin (rot));
                const int by = (int) std::lround (ex * std::sin (rot) + ey * std::cos (rot));
                block (bx, by, ring);
            }
        };
        ringPass (false);
        for (int by = -radius; by <= radius; ++by)
            for (int bx = -radius; bx <= radius; ++bx)
                if (bx * bx + by * by <= radius * radius + radius / 2)
                {
                    Colour c = base;
                    if (bx + by < -radius * 2 / 3) c = base.brighter (0.5f);
                    else if (bx + by > radius) c = base.darker (0.35f);
                    block (bx, by, c);
                }
        ringPass (true);
    }

    // big pixel logo: 5x7 glyphs, one rainbow colour per row, dark outline
    void drawPixelLogo (Graphics& g, int x, int y, int s)
    {
        static const char* P[7] = { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." };
        static const char* S[7] = { ".###.", "#...#", "#....", ".###.", "....#", "#...#", ".###." };
        static const char* Y[7] = { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." };
        static const char* C[7] = { ".####", "#....", "#....", "#....", "#....", "#....", ".####" };
        static const char* U[7] = { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." };
        static const char* T[7] = { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." };
        const char** glyphs[6] = { P, S, Y, C, U, T };

        for (int pass = 0; pass < 2; ++pass)
            for (int gi = 0; gi < 6; ++gi)
                for (int row = 0; row < 7; ++row)
                    for (int col = 0; col < 5; ++col)
                    {
                        if (glyphs[gi][row][col] != '#') continue;
                        const int px = x + (gi * 6 + col) * s, py = y + row * s;
                        if (pass == 0)
                        {
                            g.setColour (Colour (0xff15152e));
                            g.fillRect (px - 2, py - 2, s + 4, s + 4);
                            g.fillRect (px + 2, py + 3, s + 2, s + 2);      // drop shadow
                        }
                        else
                        {
                            g.setColour (theme::rainbow ((float) row / 6.0f));
                            g.fillRect (px, py, s, s);
                        }
                    }
    }

    Image makeSunburst (int w, int h)
    {
        Image img (Image::ARGB, jmax (1, w), jmax (1, h), true);
        Graphics g (img);
        const float cx = (float) w * 0.5f, cy = (float) h * 0.48f, R = (float) (w + h);
        const int horizon = (int) ((float) h * 0.58f);

        auto rays = [&] (Rectangle<int> clip, Colour light, Colour dark)
        {
            g.saveState();
            g.reduceClipRegion (clip);
            g.fillAll (light);
            g.setColour (dark);
            const int N = 30;
            for (int i = 0; i < N; i += 2)
            {
                const float a0 = MathConstants<float>::twoPi * (float) i / (float) N + 0.12f;
                const float a1 = MathConstants<float>::twoPi * (float) (i + 1) / (float) N + 0.12f;
                Path p;
                p.addTriangle (cx, cy, cx + R * std::cos (a0), cy + R * std::sin (a0), cx + R * std::cos (a1), cy + R * std::sin (a1));
                g.fillPath (p);
            }
            g.restoreState();
        };
        rays ({ 0, 0, w, horizon }, theme::blueLight, theme::blue);
        rays ({ 0, horizon, w, h - horizon }, theme::pinkLight, theme::pink);

        // soft pixel clouds in the background
        drawBitmap (g, (int) ((float) w * 0.04f), horizon - 70, 5,
                    { "....LLLL........", "..LLWWWWLL.LLL..", ".LWWWWWWWLLWWWL.", "LWWWWWWWWWWWWWWL", "LWWWWWWWWWWWWWWL", ".LLLLLLLLLLLLLL." });
        drawBitmap (g, (int) ((float) w * 0.80f), horizon - 90, 5,
                    { "....LLLL........", "..LLWWWWLL.LLL..", ".LWWWWWWWLLWWWL.", "LWWWWWWWWWWWWWWL", "LWWWWWWWWWWWWWWL", ".LLLLLLLLLLLLLL." });
        return img;
    }

    Colour accentOf (const Component& c, Colour fallback)
    {
        const auto v = c.getProperties()["accent"];
        return v.isVoid() ? fallback : Colour ((uint32) (int) v);
    }

    // ------------------------------------------------------------------------------
    class Knob : public Component
    {
    public:
        Knob (APVTS& s, const String& id, const String& title)
        {
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (Slider::TextBoxBelow, false, 64, 16);
            addAndMakeVisible (slider);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            label.setBounds (r.removeFromTop (15));
            slider.setTextBoxStyle (Slider::TextBoxBelow, false, jmin (68, getWidth() - 2), 16);
            slider.setBounds (r);
        }
        Slider slider;
        Label label;
    private:
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    class Choice : public Component
    {
    public:
        Choice (APVTS& s, const String& id, const String& title)
        {
            if (auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id)))
                box.addItemList (p->choices, 1);
            addAndMakeVisible (box);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 0);
            label.setBounds (r.removeFromTop (15));
            box.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
        }
        ComboBox box;
        Label label;
    private:
        std::unique_ptr<APVTS::ComboBoxAttachment> att;
    };

    class Toggle : public Component
    {
    public:
        Toggle (APVTS& s, const String& id, const String& title, const String& buttonText, Colour accent = theme::pink)
        {
            button.setButtonText (buttonText);
            button.setClickingTogglesState (true);
            button.getProperties().set ("accent", (int) accent.getARGB());
            addAndMakeVisible (button);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 0);
            label.setBounds (r.removeFromTop (15));
            button.setBounds (r.withSizeKeepingCentre (jmin (96, r.getWidth()), 30));
        }
        TextButton button;
        Label label;
    private:
        std::unique_ptr<APVTS::ButtonAttachment> att;
    };

    // full-width plain button bound to a bool parameter (latching) ...
    class MiniToggle : public Component
    {
    public:
        MiniToggle (APVTS& s, const String& id, const String& text, Colour accent)
        {
            button.setButtonText (text);
            button.setClickingTogglesState (true);
            button.getProperties().set ("accent", (int) accent.getARGB());
            addAndMakeVisible (button);
            att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
        }
        void resized() override { button.setBounds (getLocalBounds().reduced (4, 3)); }
        TextButton button;
    private:
        std::unique_ptr<APVTS::ButtonAttachment> att;
    };

    // ... and a momentary one: the parameter is on only while the mouse is held down (or the host / a pad drives it)
    class MiniMomentary : public Component
    {
    public:
        MiniMomentary (APVTS& s, const String& id, const String& text, Colour accent)
            : param (s.getParameter (id))
        {
            button.setButtonText (text);
            button.setClickingTogglesState (false);
            button.getProperties().set ("accent", (int) accent.getARGB());
            addAndMakeVisible (button);
            att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
            button.onStateChange = [this]
            {
                const bool d = button.isDown();
                if (param == nullptr || d == held) return;
                held = d;
                if (d) param->beginChangeGesture();
                param->setValueNotifyingHost (d ? 1.0f : 0.0f);
                if (! d) param->endChangeGesture();
            };
        }
        void resized() override { button.setBounds (getLocalBounds().reduced (4, 3)); }
        TextButton button;
    private:
        RangedAudioParameter* param = nullptr;
        bool held = false;
        std::unique_ptr<APVTS::ButtonAttachment> att;
    };

    class HSlider : public Component
    {
    public:
        HSlider (APVTS& s, const String& id, const String& title)
        {
            slider.setSliderStyle (Slider::LinearHorizontal);
            slider.setTextBoxStyle (Slider::TextBoxRight, false, 44, 22);
            addAndMakeVisible (slider);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 0);
            label.setBounds (r.removeFromTop (15));
            slider.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
        }
        Slider slider;
        Label label;
    private:
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    void layoutRow (Rectangle<int> area, const std::vector<Component*>& items)
    {
        if (items.empty()) return;
        const int w = area.getWidth() / (int) items.size();
        for (auto* c : items)
            c->setBounds (area.removeFromLeft (w));
    }

    void drawGroup (Graphics& g, Rectangle<int> r, const String& title, Colour accent = theme::pink)
    {
        pixelBox (g, r, theme::panel, theme::line);
        g.setColour (accent);
        g.fillRect (r.getX() + 8, r.getY() + 2, 6, 4);          // small pixel tab
        g.setColour (theme::text);
        g.setFont (fnt (11.0f, true));
        g.drawText (title, r.getX() + 20, r.getY() + 3, 400, 16, Justification::centredLeft);
    }

    // ------------------------------------------------------------------------------
    class MainPage : public Component
    {
    public:
        explicit MainPage (PsyCutProcessor& p)
            : phrase (p.apvts, "phrase", "PHRASE"), algo (p.apvts, "algo", "RANDOM ALGORITHM"),
              source (p.apvts, "seqMode", "SOURCE"), seed (p.apvts, "seed", "SEED"),
              hits (p.apvts, "euclidHits", "EUCLID HITS"), rot (p.apvts, "euclidRot", "EUCLID ROTATE"),
              bmin (p.apvts, "blockMin", "BLOCK MIN"), bmax (p.apvts, "blockMax", "BLOCK MAX"),
              cut (p.apvts, "cut", "CUT AMOUNT"), reps (p.apvts, "repeats", "MAX REPEATS"),
              shuf (p.apvts, "shuffle", "SHUFFLE"), reach (p.apvts, "reach", "REACH"),
              rev (p.apvts, "reverse", "REVERSE"),
              cutOn (p.apvts, "cutOn", "CUT ENGINE", "ON", theme::pink),
              fillP (p.apvts, "fillProb", "FILL PROB"), fillL (p.apvts, "fillLen", "FILL LENGTH"),
              hold (p.apvts, "hold", "MANUAL STUTTER", "HOLD", theme::yellow), holdR (p.apvts, "holdRate", "HOLD RATE"),
              mix (p.apvts, "mix", "MIX"), fade (p.apvts, "fade", "DECLICK")
        {
            for (auto* c : std::initializer_list<Component*> { &phrase, &algo, &source, &seed, &hits, &rot,
                                                              &bmin, &bmax, &cut, &reps, &shuf, &reach, &rev,
                                                              &cutOn, &fillP, &fillL, &hold, &holdR, &mix, &fade })
                addAndMakeVisible (c);
        }

        void paint (Graphics& g) override
        {
            drawGroup (g, r1, "STRUCTURE", theme::cyan);
            drawGroup (g, r2, "CUTS", theme::pink);
            drawGroup (g, r3, "ENGINE  /  FILL  /  HOLD  /  OUTPUT", theme::yellow);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (2);
            const int h = (a.getHeight() - 20) / 3;
            r1 = a.removeFromTop (h); a.removeFromTop (10);
            r2 = a.removeFromTop (h); a.removeFromTop (10);
            r3 = a;
            layoutRow (r1.reduced (10, 0).withTrimmedTop (26).withTrimmedBottom (6), { &phrase, &algo, &source, &seed, &hits, &rot });
            layoutRow (r2.reduced (10, 0).withTrimmedTop (26).withTrimmedBottom (6), { &bmin, &bmax, &cut, &reps, &shuf, &reach, &rev });
            layoutRow (r3.reduced (10, 0).withTrimmedTop (26).withTrimmedBottom (6), { &cutOn, &fillP, &fillL, &hold, &holdR, &mix, &fade });
        }

    private:
        Rectangle<int> r1, r2, r3;
        Choice phrase, algo, source;
        Knob seed, hits, rot, bmin, bmax, cut, reps, shuf, reach, rev;
        Toggle cutOn;
        Knob fillP;
        Choice fillL;
        Toggle hold;
        Choice holdR;
        Knob mix, fade;
    };

    // ------------------------------------------------------------------------------
    class LfoScope : public Component, private Timer
    {
    public:
        LfoScope (PsyCutProcessor& p, int index) : proc (p), idx (index) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            auto r = getLocalBounds();
            pixelBox (g, r, theme::panel2, theme::line);
            const auto rf = r.toFloat().reduced (4.0f);

            const auto L = readLfo();
            const int seed = (int) proc.apvts.getRawParameterValue ("seed")->load();
            const double bar16 = proc.uiBar16.load(), bpm = proc.uiBpm.load(), cur = proc.uiPos16.load();
            const double len = psycut::cycleLen16 (L, bar16, bpm);
            const double startPos = (std::floor (cur / len + L.phase) - L.phase) * len;
            const bool active = L.dest != psycut::DestOff && L.depth != 0.0f;

            const float cy = rf.getCentreY(), amp = rf.getHeight() * 0.40f;
            g.setColour (theme::line);
            for (float x = rf.getX(); x < rf.getRight(); x += 6.0f)
                g.fillRect (x, cy, 3.0f, 1.0f);

            const int N = jmax (2, (int) (rf.getWidth() / 3.0f));      // pixel-stepped curve
            for (int x = 0; x < N; ++x)
            {
                const double pos = startPos + (double) x / N * 2.0 * len;
                const float v = (float) psycut::lfoValue (L, idx, seed, pos, bar16, bpm);
                g.setColour (active ? theme::rainbow ((float) x / (float) N) : theme::dim);
                g.fillRect (rf.getX() + (float) x * 3.0f, cy - v * amp - 1.5f, 3.0f, 3.0f);
            }

            if (proc.uiPlaying.load())
            {
                const float v = (float) psycut::lfoValue (L, idx, seed, cur, bar16, bpm);
                const float xn = (float) ((cur - startPos) / (2.0 * len));
                const float px = rf.getX() + rf.getWidth() * jlimit (0.0f, 1.0f, xn);
                g.setColour (theme::text);
                g.fillRect (px - 4.0f, cy - v * amp - 4.0f, 8.0f, 8.0f);
                g.setColour (theme::pink);
                g.fillRect (px - 2.0f, cy - v * amp - 2.0f, 4.0f, 4.0f);
            }
        }

    private:
        psycut::LfoParams readLfo() const
        {
            const String pre = "lfo" + String (idx + 1);
            auto get = [this] (const String& id) { return proc.apvts.getRawParameterValue (id)->load(); };
            psycut::LfoParams L;
            L.dest = (int) get (pre + "dest");   L.shape = (int) get (pre + "shape");
            L.sync = get (pre + "sync") > 0.5f;  L.rateIdx = (int) get (pre + "rate");
            L.freqHz = get (pre + "hz");         L.phase = get (pre + "phase") * 0.01f;
            L.depth = get (pre + "depth") * 0.01f;
            return L;
        }
        void timerCallback() override { repaint(); }

        PsyCutProcessor& proc;
        int idx;
    };

    class ModPage : public Component, private Timer
    {
    public:
        explicit ModPage (PsyCutProcessor& p) : proc (p)
        {
            static const Colour cols[4] = { theme::pink, theme::orange, theme::green, theme::cyan };
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                const String pre = "lfo" + String (i + 1);
                auto& r = rows[(size_t) i];
                styleLabel (r.title, "LFO " + String (i + 1), 15.0f, cols[i], Justification::centredLeft);
                r.dest  = std::make_unique<Choice> (p.apvts, pre + "dest", "TARGET");
                r.shape = std::make_unique<Choice> (p.apvts, pre + "shape", "SHAPE");
                r.sync  = std::make_unique<Toggle> (p.apvts, pre + "sync", "TEMPO", "SYNC", cols[i]);
                r.rate  = std::make_unique<Choice> (p.apvts, pre + "rate", "RATE");
                r.hz    = std::make_unique<Knob> (p.apvts, pre + "hz", "FREE HZ");
                r.phase = std::make_unique<Knob> (p.apvts, pre + "phase", "PHASE");
                r.depth = std::make_unique<Knob> (p.apvts, pre + "depth", "DEPTH");
                r.scope = std::make_unique<LfoScope> (p, i);
                addAndMakeVisible (r.title);
                for (auto* c : std::initializer_list<Component*> { r.dest.get(), r.shape.get(), r.sync.get(), r.rate.get(),
                                                                  r.hz.get(), r.phase.get(), r.depth.get(), r.scope.get() })
                    addAndMakeVisible (c);
                accents[(size_t) i] = cols[i];
            }
            startTimerHz (8);
            timerCallback();
        }

        void paint (Graphics& g) override
        {
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                drawGroup (g, rects[(size_t) i], "", accents[(size_t) i]);
            }
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (2);
            const int h = (a.getHeight() - 3 * 8) / psycut::kNumLfos;
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                auto row = a.removeFromTop (h); a.removeFromTop (8);
                rects[(size_t) i] = row;
                auto r = row.reduced (12, 8).withTrimmedTop (4);
                auto& w = rows[(size_t) i];
                w.title.setBounds (r.removeFromLeft (62));
                w.dest->setBounds (r.removeFromLeft (150));
                w.shape->setBounds (r.removeFromLeft (150));
                w.sync->setBounds (r.removeFromLeft (92));
                w.rate->setBounds (r.removeFromLeft (100));
                w.hz->setBounds (r.removeFromLeft (84));
                w.phase->setBounds (r.removeFromLeft (84));
                w.depth->setBounds (r.removeFromLeft (84));
                w.scope->setBounds (r.reduced (8, 2));
            }
        }

    private:
        void timerCallback() override
        {
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                const bool sync = proc.apvts.getRawParameterValue ("lfo" + String (i + 1) + "sync")->load() > 0.5f;
                auto& r = rows[(size_t) i];
                r.rate->setAlpha (sync ? 1.0f : 0.35f);
                r.hz->setAlpha (sync ? 0.35f : 1.0f);
            }
        }

        struct Row
        {
            Label title;
            std::unique_ptr<Choice> dest, shape, rate;
            std::unique_ptr<Toggle> sync;
            std::unique_ptr<Knob> hz, phase, depth;
            std::unique_ptr<LfoScope> scope;
        };
        PsyCutProcessor& proc;
        std::array<Row, psycut::kNumLfos> rows;
        std::array<Rectangle<int>, psycut::kNumLfos> rects;
        std::array<Colour, psycut::kNumLfos> accents;
    };

    // ------------------------------------------------------------------------------
    class StepGrid : public Component, private Timer
    {
    public:
        explicit StepGrid (PsyCutProcessor& p) : proc (p) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            const int n = steps();
            const float cw = cellW (n);
            const float sl = stepLen();
            const bool playing = proc.uiPlaying.load();
            const int cur = playing ? (int) (((int64_t) std::floor (proc.uiPhrasePos16.load() / sl) % n + n) % n) : -1;
            const int beatSteps = jmax (1, (int) std::lround (4.0f / sl));

            static const char* names[kLanes] = { "TYPE", "REPEATS", "BACK", "REVERSE", "PROB %", "LEVEL %", "" };
            static const Colour laneCol[kLanes] = { theme::pink, theme::orange, theme::yellow, theme::purple, theme::green, theme::cyan, theme::text };
            static const Colour fxCol[7] = { theme::pink, theme::orange, theme::yellow, theme::green, theme::cyan, theme::blue, theme::purple };
            static const char* fxName[7] = { "LOOP", "REPEAT", "REVERSE", "GATER", "FILTER", "CRUSH", "ECHO" };
            g.setFont (fnt (11.0f, true));
            for (int l = 0; l < kLanes - 1; ++l)
            {
                g.setColour (laneCol[l]);
                g.drawText (names[l], 4, laneTop (l), kLabelW - 8, kLaneH[l], Justification::centredLeft);
            }
            g.setFont (fnt (9.0f, true));
            for (int k = 0; k < 7; ++k)
            {
                g.setColour (fxCol[k]);
                g.drawText (fxName[k], 4, laneTop (6) + k * kFxRow, kLabelW - 8, kFxRow, Justification::centredLeft);
            }

            for (int i = 0; i < n; ++i)
            {
                const auto s = proc.getStep (i);
                const float x = kLabelW + cw * (float) i;

                g.setColour ((i % beatSteps) == 0 ? theme::yellow : theme::dim);
                g.setFont (fnt (10.0f, (i % beatSteps) == 0));
                g.drawText (String (i + 1), Rectangle<float> (x, 0.0f, cw, (float) kTopPad).toNearestInt(), Justification::centred);

                const bool on = s.type == 1;

                for (int k = 0; k < 7; ++k)       // FX lanes: one pixel cell per effect and step
                {
                    const auto fc = Rectangle<float> (x, (float) (laneTop (6) + k * kFxRow), cw, (float) kFxRow).reduced (1.5f, 1.0f).toNearestInt();
                    const bool set = ((s.fx >> k) & 1u) != 0;
                    g.setColour (set ? fxCol[k] : (((i / beatSteps) % 2 == 0) ? theme::panel2 : theme::panel2.brighter (0.10f)));
                    g.fillRect (fc);
                }

                for (int l = 0; l < kLanes - 1; ++l)
                {
                    const auto cell = cellRect (l, i, n).reduced (1.5f).toNearestInt();
                    const Colour barCol = on ? laneCol[l] : (s.type == 2 ? theme::cyan.withAlpha (0.55f) : theme::dim.withAlpha (0.22f));
                    g.setColour (((i / beatSteps) % 2 == 0) ? theme::panel2 : theme::panel2.brighter (0.10f));
                    g.fillRect (cell);

                    if (l == 0)
                    {
                        if (s.type == 1)      g.setColour (theme::pink);
                        else if (s.type == 2) g.setColour (theme::cyan);
                        else                  g.setColour (Colours::transparentBlack);
                        g.fillRect (cell);
                        g.setColour (s.type == 0 ? theme::dim : theme::bg);
                        g.setFont (fnt (cw >= 30.0f ? 11.0f : 10.0f, true));
                        const String t = s.type == 0 ? String ("-") : (cw >= 30.0f ? (s.type == 1 ? "CUT" : "DRY") : (s.type == 1 ? "C" : "D"));
                        g.drawText (t, cell, Justification::centred);
                    }
                    else if (l == 3)
                    {
                        if (s.reverse)
                        {
                            g.setColour (theme::purple); g.fillRect (cell);
                            g.setColour (theme::bg); g.setFont (fnt (10.0f, true));
                            g.drawText ("R", cell, Justification::centred);
                        }
                    }
                    else
                    {
                        int v = 0, lo = 0, hi = 1;
                        if (l == 1) { v = s.repeats; lo = 1; hi = 16; }
                        if (l == 2) { v = s.back;    lo = 0; hi = 16; }
                        if (l == 4) { v = s.prob;    lo = 0; hi = 100; }
                        if (l == 5) { v = s.level;   lo = 0; hi = 100; }
                        const float frac = (float) (v - lo) / (float) (hi - lo);
                        // stacked pixel blocks instead of a smooth bar
                        const int blocks = jmax (1, cell.getHeight() / 6);
                        const int lit = (int) std::lround (frac * (float) blocks);
                        for (int b = 0; b < lit; ++b)
                        {
                            g.setColour (barCol);
                            g.fillRect (cell.getX(), cell.getBottom() - (b + 1) * 6 + 1, cell.getWidth(), 5);
                        }
                        if (cw >= 21.0f)
                        {
                            g.setColour (theme::text.withAlpha (on ? 0.95f : 0.55f));
                            g.setFont (fnt (10.0f));
                            g.drawText (String (v), cell.withHeight (14), Justification::centred);
                        }
                    }
                }

                if (i == cur)
                {
                    g.setColour (Colours::white);
                    const auto box = Rectangle<float> (x, (float) kTopPad - 1, cw, (float) (laneTop (kLanes - 1) + kLaneH[kLanes - 1] - kTopPad + 2)).toNearestInt();
                    g.drawRect (box, 2);
                }
            }
        }

        void mouseDown (const MouseEvent& e) override { dragLane = -1; apply (e, true); }
        void mouseDrag (const MouseEvent& e) override { apply (e, false); }

    private:
        static constexpr int kLanes = 7, kFxRow = 14;
        static constexpr int kLaneH[kLanes] = { 44, 72, 60, 34, 56, 56, 7 * kFxRow };
        static constexpr int kGap = 6, kLabelW = 78, kTopPad = 18;

        int steps() const { return jlimit (1, psycut::kMaxSteps, (int) proc.apvts.getRawParameterValue ("stepCount")->load()); }
        float stepLen() const
        {
            static const float v[] = { 0.5f, 1.0f, 2.0f, 4.0f };
            return v[jlimit (0, 3, (int) proc.apvts.getRawParameterValue ("stepRes")->load())];
        }
        int laneTop (int lane) const { int y = kTopPad; for (int i = 0; i < lane; ++i) y += kLaneH[i] + kGap; return y; }
        float cellW (int n) const { return ((float) getWidth() - kLabelW - 4.0f) / (float) n; }
        Rectangle<float> cellRect (int lane, int step, int n) const
        {
            const float cw = cellW (n);
            return { kLabelW + cw * (float) step, (float) laneTop (lane), cw, (float) kLaneH[lane] };
        }
        int laneAt (float y) const
        {
            for (int l = 0; l < kLanes; ++l)
                if (y >= laneTop (l) && y < laneTop (l) + kLaneH[l]) return l;
            return -1;
        }
        int valueFromY (int lane, float y, int lo, int hi, bool snap5) const
        {
            const float t = 1.0f - jlimit (0.0f, 1.0f, (y - (float) laneTop (lane)) / (float) kLaneH[lane]);
            int v = lo + (int) std::lround (t * (float) (hi - lo));
            if (snap5) v = jlimit (lo, hi, ((v + 2) / 5) * 5);
            return v;
        }

        void apply (const MouseEvent& e, bool first)
        {
            const int n = steps();
            const auto pt = e.position;
            int lane = first ? laneAt (pt.y) : dragLane;
            if (lane < 0) return;
            const int i = (int) std::floor ((pt.x - kLabelW) / cellW (n));
            if (first && (i < 0 || i >= n)) return;
            if (first) dragLane = lane;
            const int idx = jlimit (0, n - 1, i);

            auto s = proc.getStep (idx);
            const bool secondary = e.mods.isPopupMenu();
            switch (lane)
            {
                case 0:
                    if (first) paintType = (s.type + (secondary ? 2 : 1)) % 3;
                    s.type = (uint8_t) paintType;
                    break;
                case 1: s.repeats = (uint8_t) (secondary ? 2 : valueFromY (lane, pt.y, 1, 16, false)); if (s.type == 0) s.type = 1; break;
                case 2: s.back = (uint8_t) (secondary ? 0 : valueFromY (lane, pt.y, 0, 16, false)); if (s.type == 0) s.type = 1; break;
                case 3:
                    if (first) paintRev = secondary ? false : ! s.reverse;
                    s.reverse = paintRev;
                    if (s.reverse && s.type == 0) s.type = 1;
                    break;
                case 4: s.prob = (uint8_t) (secondary ? 100 : valueFromY (lane, pt.y, 0, 100, ! e.mods.isShiftDown())); break;
                case 5: s.level = (uint8_t) (secondary ? 100 : valueFromY (lane, pt.y, 0, 100, ! e.mods.isShiftDown())); break;
                case 6:
                {
                    if (first) dragRow = jlimit (0, 6, (int) ((pt.y - (float) laneTop (6)) / (float) kFxRow));
                    const uint8_t bitv = (uint8_t) (1u << dragRow);
                    if (first) paintFx = secondary ? false : ((s.fx & bitv) == 0);
                    s.fx = (uint8_t) (paintFx ? (s.fx | bitv) : (s.fx & ~bitv));
                    break;
                }
                default: break;
            }
            proc.setStep (idx, s);
            repaint();
        }

        void timerCallback() override { repaint(); }

        PsyCutProcessor& proc;
        int dragLane = -1, paintType = 1, dragRow = 0;
        bool paintRev = true, paintFx = true;
    };

    class StepsPage : public Component
    {
    public:
        explicit StepsPage (PsyCutProcessor& p)
            : proc (p), source (p.apvts, "seqMode", "SOURCE"), count (p.apvts, "stepCount", "STEPS"),
              res (p.apvts, "stepRes", "STEP SIZE"), grid (p)
        {
            for (auto* b : { &bRandom, &bClear, &bDefault, &bLeft, &bRight })
                addAndMakeVisible (b);
            for (auto* c : std::initializer_list<Component*> { &source, &count, &res, &grid, &hint })
                addAndMakeVisible (c);
            bRandom.onClick  = [this] { proc.randomizeSteps(); grid.repaint(); };
            bClear.onClick   = [this] { proc.clearSteps(); grid.repaint(); };
            bDefault.onClick = [this] { proc.resetStepsToDefault(); grid.repaint(); };
            bLeft.onClick    = [this] { proc.rotateSteps (-1); grid.repaint(); };
            bRight.onClick   = [this] { proc.rotateSteps (+1); grid.repaint(); };
            styleLabel (hint, "Click = change type (CUT / DRY / off)  |  drag on the bars to set values  |  right-click = reset  |  Shift = fine values.   "
                              "Off lets the random engine play (in 'Steps + Random'), DRY forces clean audio.   "
                              "FX LANES (bottom): click or drag to switch an effect on for that step - it follows the lane only when its STEP button is on in the FX RACK.",
                        11.0f, theme::dim, Justification::centredLeft);
        }

        void paint (Graphics& g) override
        {
            drawGroup (g, getLocalBounds().reduced (2), "STEP SEQUENCER", theme::green);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (14, 12).withTrimmedTop (10);
            auto top = a.removeFromTop (58);
            source.setBounds (top.removeFromLeft (150));
            count.setBounds (top.removeFromLeft (240));
            res.setBounds (top.removeFromLeft (120));
            top.removeFromLeft (10);
            auto btns = top.withSizeKeepingCentre (top.getWidth(), 30).translated (0, 8);
            for (auto* b : { &bRandom, &bClear, &bDefault })
                b->setBounds (btns.removeFromLeft (100).reduced (3, 0));
            for (auto* b : { &bLeft, &bRight })
                b->setBounds (btns.removeFromLeft (44).reduced (3, 0));
            hint.setBounds (a.removeFromBottom (34));
            grid.setBounds (a);
        }

    private:
        PsyCutProcessor& proc;
        Choice source;
        HSlider count;
        Choice res;
        StepGrid grid;
        TextButton bRandom { "RANDOMIZE" }, bClear { "CLEAR" }, bDefault { "DEFAULT" }, bLeft { "<" }, bRight { ">" };
        Label hint;
    };

    // ------------------------------------------------------------------------------
    //  FX rack page: 7 bypassable modules + a master card
    // ------------------------------------------------------------------------------
    class FxCard : public Component
    {
    public:
        enum RowKind { ChoiceRow, KnobRow, MiniRow };

        FxCard (const String& title, Colour accent) : name (title), col (accent) {}

        void setOnButton (APVTS& s, const String& id)
        {
            onParam = id;
            apvts = &s;
            onButton.setButtonText ("ON");
            onButton.setClickingTogglesState (true);
            onButton.getProperties().set ("accent", (int) col.getARGB());
            onButton.getProperties().set ("onoff", true);
            addAndMakeVisible (onButton);
            onAtt = std::make_unique<APVTS::ButtonAttachment> (s, id, onButton);
        }
        void addRow (RowKind kind, std::vector<Component*> items)
        {
            for (auto* c : items) addAndMakeVisible (c);
            rows.push_back ({ kind, std::move (items) });
        }

        bool isActive() const { return apvts == nullptr || apvts->getRawParameterValue (onParam)->load() > 0.5f; }
        void setActivity (const std::atomic<uint32_t>* mask, int bitIndex) { activity = mask; bit = bitIndex; }
        bool isFiring() const { return activity != nullptr && ((activity->load() >> bit) & 1u) != 0; }

        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds();
            const bool active = isActive();
            pixelBox (g, r, theme::panel, active ? col : theme::line);
            g.setColour (col.withAlpha (active ? 1.0f : 0.45f));
            g.fillRect (r.getX() + 4, r.getY() + 4, r.getWidth() - 8, 4);      // accent stripe
            g.setColour (active ? theme::text : theme::dim);
            g.setFont (fnt (13.0f, true));
            g.drawText (name, r.getX() + 12, r.getY() + 10, r.getWidth() - 90, 22, Justification::centredLeft);

            if (activity != nullptr)      // LED: lit = engaged now, dim = armed but waiting for its random trigger
            {
                const auto led = Rectangle<int> (r.getRight() - 8 - 54 - 20, r.getY() + 15, 11, 11);
                const bool firing = active && isFiring();
                pixelBox (g, led, firing ? col : (active ? col.withAlpha (0.22f) : theme::panel2), theme::bg, 2);
            }
        }

        void paintOverChildren (Graphics& g) override
        {
            if (! isActive())
            {
                g.setColour (theme::bg.withAlpha (0.28f));
                g.fillRect (getLocalBounds().reduced (4).withTrimmedTop (34));
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 6);
            auto head = r.removeFromTop (30);
            if (onParam.isNotEmpty())
                onButton.setBounds (head.removeFromRight (54).withSizeKeepingCentre (54, 22).translated (0, 4));
            int knobRows = 0, choiceRows = 0, miniRows = 0;
            for (auto& row : rows) (row.kind == KnobRow ? knobRows : row.kind == MiniRow ? miniRows : choiceRows)++;
            const int choiceH = 52, miniH = 38;
            const int knobH = knobRows > 0 ? jmin (132, (r.getHeight() - choiceRows * choiceH - miniRows * miniH) / knobRows) : 0;
            for (auto& row : rows)
                layoutRow (r.removeFromTop (row.kind == KnobRow ? knobH : row.kind == MiniRow ? miniH : choiceH), row.items);
        }

        void deactivateButtons() {}

    private:
        struct Row { RowKind kind; std::vector<Component*> items; };
        String name, onParam;
        Colour col;
        APVTS* apvts = nullptr;
        const std::atomic<uint32_t>* activity = nullptr;
        int bit = 0;
        TextButton onButton;
        std::unique_ptr<APVTS::ButtonAttachment> onAtt;
        std::vector<Row> rows;
    };

    class FxPage : public Component, private Timer
    {
    public:
        explicit FxPage (PsyCutProcessor& p) : proc (p)
        {
            auto& s = p.apvts;
            auto knob = [&] (const char* id, const char* t) { auto* k = new Knob (s, id, t); owned.add (k); return static_cast<Component*> (k); };
            auto choice = [&] (const char* id, const char* t) { auto* c = new Choice (s, id, t); owned.add (c); return static_cast<Component*> (c); };
            auto toggle = [&] (const char* id, const char* t, const char* b, Colour col) { auto* c = new Toggle (s, id, t, b, col); owned.add (c); return static_cast<Component*> (c); };

            auto mk = [&] (const char* title, Colour col, const char* onId)
            {
                auto* c = new FxCard (title, col);
                cards.add (c);
                c->setOnButton (s, onId);
                addAndMakeVisible (c);
                return c;
            };

            int bitIdx = 0;
            auto finish = [&] (FxCard* c, const char* id, Colour col)
            {
                c->setActivity (&proc.uiFxActive, bitIdx++);
                const String pre (id);
                auto* rt = new Toggle (s, pre + "Rnd", "TRIGGER", "RANDOM", col);
                auto* rg = new Choice (s, pre + "Grid", "EVERY");
                auto* rh = new Choice (s, pre + "Hold", "HOLD");
                owned.add (rt); owned.add (rg); owned.add (rh);
                c->addRow (FxCard::ChoiceRow, { rt, rg, rh });
                auto* st = new MiniToggle (s, pre + "Seq", "STEP LANE", col);
                auto* fl = new MiniMomentary (s, pre + "Flash", "FLASH (HOLD)", col);
                owned.add (st); owned.add (fl);
                c->addRow (FxCard::MiniRow, { st, fl });
            };

            auto* loop = mk ("LOOP", theme::pink, "loopOn");
            loop->addRow (FxCard::ChoiceRow, { choice ("loopLen", "LENGTH"), toggle ("loopRev", "DIRECTION", "REVERSE", theme::pink) });
            loop->addRow (FxCard::KnobRow,   { knob ("loopBack", "GRAB BACK"), knob ("loopMix", "MIX"), knob ("loopProb", "TRIG PROB") });
            finish (loop, "loop", theme::pink);

            auto* rep = mk ("REPEATER", theme::orange, "repOn");
            rep->addRow (FxCard::ChoiceRow, { choice ("repInt", "INTERVAL"), choice ("repSlice", "SLICE") });
            rep->addRow (FxCard::KnobRow,   { knob ("repDecay", "DECAY"), knob ("repGate", "GATE"), knob ("repChance", "CHANCE") });
            rep->addRow (FxCard::KnobRow,   { knob ("repMix", "MIX"), knob ("repProb", "TRIG PROB") });
            finish (rep, "rep", theme::orange);

            auto* rvs = mk ("REVERSER", theme::yellow, "rvsOn");
            rvs->addRow (FxCard::ChoiceRow, { choice ("rvsLen", "WINDOW") });
            rvs->addRow (FxCard::KnobRow,   { knob ("rvsChance", "CHANCE"), knob ("rvsMix", "MIX"), knob ("rvsProb", "TRIG PROB") });
            finish (rvs, "rvs", theme::yellow);

            auto* gate = mk ("GATER", theme::green, "gateOn");
            gate->addRow (FxCard::ChoiceRow, { choice ("gateRate", "RATE"), choice ("gatePat", "PATTERN") });
            gate->addRow (FxCard::KnobRow,   { knob ("gateHits", "HITS"), knob ("gateRot", "ROTATE"), knob ("gateDens", "DENSITY"), knob ("gateDuty", "LENGTH") });
            gate->addRow (FxCard::KnobRow,   { knob ("gateSmooth", "SMOOTH"), knob ("gateDepth", "DEPTH"), knob ("gateProb", "TRIG PROB") });
            finish (gate, "gate", theme::green);

            auto* flt = mk ("FILTER", theme::cyan, "fltOn");
            flt->addRow (FxCard::ChoiceRow, { choice ("fltType", "TYPE") });
            flt->addRow (FxCard::KnobRow,   { knob ("fltCut", "CUTOFF"), knob ("fltRes", "RESO"), knob ("fltMix", "MIX"), knob ("fltProb", "TRIG PROB") });
            finish (flt, "flt", theme::cyan);

            auto* crh = mk ("CRUSHER", theme::blue, "crhOn");
            crh->addRow (FxCard::KnobRow, { knob ("crhBits", "BITS"), knob ("crhRate", "RATE DIV"), knob ("crhMix", "MIX"), knob ("crhProb", "TRIG PROB") });
            finish (crh, "crh", theme::blue);

            auto* echo = mk ("ECHO", theme::purple, "echoOn");
            echo->addRow (FxCard::ChoiceRow, { choice ("echoTime", "TIME"), toggle ("echoPP", "STEREO", "PING-PONG", theme::purple) });
            echo->addRow (FxCard::KnobRow,   { knob ("echoFb", "FEEDBACK"), knob ("echoTone", "TONE"), knob ("echoMix", "MIX"), knob ("echoProb", "TRIG PROB") });
            finish (echo, "echo", theme::purple);

            master = new FxCard ("RACK", theme::red);
            cards.add (master);
            addAndMakeVisible (master);
            auto* mt = toggle ("fxOn", "ALL EFFECTS", "ENABLE", theme::red);
            auto* cutT = toggle ("cutOn", "CUT ENGINE", "ON", theme::pink);
            master->addRow (FxCard::ChoiceRow, { mt, cutT });
            addAndMakeVisible (allOff);
            addAndMakeVisible (allRandom);
            addAndMakeVisible (allSteady);
            allOff.onClick = [this] { proc.allFxOff(); };
            allRandom.onClick = [this] { proc.allFxRandom (true); };
            allSteady.onClick = [this] { proc.allFxRandom (false); };
            allOff.getProperties().set ("accent", (int) theme::red.getARGB());
            styleLabel (hint, "ON arms an effect. With RANDOM and STEP LANE off it stays engaged; RANDOM fires it by chance at every grid step "
                              "(TRIG PROB, HOLD, Seed); STEP LANE fires it on the steps you draw in the FX lanes of the STEP SEQUENCER page (both can be combined). "
                              "FLASH engages it only while held, even if it is armed off - map it to a pad. The square LED shows when it is engaged.",
                        11.0f, theme::dim, Justification::topLeft);
            hint.setMinimumHorizontalScale (1.0f);
            addAndMakeVisible (hint);
            startTimerHz (10);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (2);
            const int gap = 8;
            const int cw = (a.getWidth() - 3 * gap) / 4, ch = (a.getHeight() - gap) / 2;
            for (int i = 0; i < cards.size(); ++i)
            {
                const int col = i % 4, row = i / 4;
                cards[i]->setBounds (a.getX() + col * (cw + gap), a.getY() + row * (ch + gap), cw, ch);
            }
            auto mb = master->getBounds().reduced (12, 8).withTrimmedTop (30 + 52 + 4);
            auto rowA = mb.removeFromTop (30);
            allRandom.setBounds (rowA.removeFromLeft (rowA.getWidth() / 2).reduced (3, 0));
            allSteady.setBounds (rowA.reduced (3, 0));
            mb.removeFromTop (6);
            allOff.setBounds (mb.removeFromTop (30).reduced (30, 0));
            mb.removeFromTop (8);
            hint.setBounds (mb);
        }

    private:
        void timerCallback() override { for (auto* c : cards) c->repaint(); }

        PsyCutProcessor& proc;
        OwnedArray<Component> owned;
        OwnedArray<FxCard> cards;
        FxCard* master = nullptr;
        TextButton allOff { "ALL OFF" }, allRandom { "ALL RANDOM" }, allSteady { "ALL STEADY" };
        Label hint;
    };
}

// =====================================================================================
//  look and feel
// =====================================================================================
PsyLookAndFeel::PsyLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, theme::bg);
    setColour (Slider::thumbColourId, theme::text);
    setColour (Slider::textBoxTextColourId, theme::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, theme::pink.withAlpha (0.4f));
    setColour (Label::textColourId, theme::text);
    setColour (ComboBox::backgroundColourId, theme::panel2);
    setColour (ComboBox::textColourId, theme::text);
    setColour (ComboBox::outlineColourId, theme::line);
    setColour (ComboBox::arrowColourId, theme::text);
    setColour (PopupMenu::backgroundColourId, theme::panel2);
    setColour (PopupMenu::textColourId, theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, theme::pink);
    setColour (PopupMenu::highlightedTextColourId, theme::bg);
    setColour (TextButton::buttonColourId, theme::panel2);
    setColour (TextButton::buttonOnColourId, theme::pink);
    setColour (TextButton::textColourOffId, theme::text);
    setColour (TextButton::textColourOnId, theme::bg);
}

Font PsyLookAndFeel::getComboBoxFont (ComboBox&) { return fnt (12.5f, true); }
Font PsyLookAndFeel::getTextButtonFont (TextButton& b, int h)
{
    return fnt (b.getProperties()["tab"].isVoid() ? 12.5f : jmin (14.0f, (float) h * 0.5f), true);
}

void PsyLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float d = jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float r = d * 0.5f;
    const float bs = jmax (3.0f, std::floor (r * 0.17f));
    const int N = 15;

    const float range = (float) (s.getMaximum() - s.getMinimum());
    const float zero = range > 0.0f ? (float) ((0.0 - s.getMinimum()) / range) : 0.0f;
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float lo = bipolar ? jmin (pos, zero) : 0.0f, hi = bipolar ? jmax (pos, zero) : pos;
    const float tol = 0.5f / (float) (N - 1);

    for (int i = 0; i < N; ++i)
    {
        const float t = (float) i / (float) (N - 1);
        const float ang = a0 + t * (a1 - a0);
        const float px = c.x + std::sin (ang) * (r - bs * 0.5f), py = c.y - std::cos (ang) * (r - bs * 0.5f);
        const bool lit = (hi - lo) > 0.01f && (t + tol > lo) && (t - tol < hi);
        g.setColour (lit ? theme::rainbow (t) : Colour (0xff2b3070));
        g.fillRect (Rectangle<float> (px - bs * 0.5f, py - bs * 0.5f, bs, bs).toNearestInt());
    }

    const float capR = r - bs * 1.7f;
    g.setColour (Colour (0xff15152e));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (theme::line);
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 2.0f);

    const float ang = a0 + pos * (a1 - a0);
    for (int k = 1; k <= 3; ++k)
    {
        const float dist = capR * (0.18f + 0.26f * (float) k);
        const float ps = jmax (2.0f, bs * 0.7f);
        g.setColour (k == 3 ? theme::pink : theme::text);
        g.fillRect (Rectangle<float> (c.x + std::sin (ang) * dist - ps * 0.5f, c.y - std::cos (ang) * dist - ps * 0.5f, ps, ps).toNearestInt());
    }
}

void PsyLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                                       Slider::SliderStyle, Slider&)
{
    const int cy = y + h / 2;
    const auto track = Rectangle<int> (x, cy - 4, w, 8);
    pixelBox (g, track, Colour (0xff2b3070), theme::line, 1);
    const auto filled = Rectangle<int> (x + 2, cy - 2, jmax (0, (int) sliderPos - x - 2), 4);
    for (int px = filled.getX(); px < filled.getRight(); px += 6)
    {
        g.setColour (theme::rainbow ((float) (px - x) / (float) jmax (1, w)));
        g.fillRect (px, filled.getY(), jmin (5, filled.getRight() - px), filled.getHeight());
    }
    const auto thumb = Rectangle<int> ((int) sliderPos - 6, cy - 9, 12, 18);
    pixelBox (g, thumb, theme::text, theme::bg, 2);
}

void PsyLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds();
    const bool on = b.getToggleState();
    const bool tab = ! b.getProperties()["tab"].isVoid();
    const Colour acc = accentOf (b, theme::pink);
    Colour fill = on ? acc : theme::panel2;
    if (! on && highlighted) fill = fill.brighter (0.15f);
    if (down) fill = fill.darker (0.2f);
    pixelBox (g, r, fill, on ? theme::bg : (highlighted ? theme::dim : theme::line), 2);
    if (tab && on)
        rainbowStripe (g, Rectangle<int> (r.getX() + 4, r.getBottom() - 6, r.getWidth() - 8, 3));
}

void PsyLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool down)
{
    if (b.getProperties()["onoff"].isVoid())
    {
        LookAndFeel_V4::drawButtonText (g, b, highlighted, down);
        return;
    }
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? theme::bg : theme::dim);
    g.drawText (b.getToggleState() ? "ON" : "OFF", b.getLocalBounds(), Justification::centred);
}

void PsyLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    pixelBox (g, { 0, 0, w, h }, theme::panel2, theme::line, 2);
    g.setColour (theme::pink);
    const int ax = w - 16, ay = h / 2 - 2;
    g.fillRect (ax, ay, 9, 2);
    g.fillRect (ax + 2, ay + 2, 5, 2);
    g.fillRect (ax + 4, ay + 4, 1, 2);
}

// =====================================================================================
//  editor
// =====================================================================================
PsyCutEditor::PsyCutEditor (PsyCutProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    pageMain  = std::make_unique<MainPage> (p);
    pageMod   = std::make_unique<ModPage> (p);
    pageSteps = std::make_unique<StepsPage> (p);
    pageFx    = std::make_unique<FxPage> (p);
    for (auto* c : { pageMain.get(), pageMod.get(), pageSteps.get(), pageFx.get() })
        addAndMakeVisible (*c);

    int i = 0;
    for (auto* b : { &tabMain, &tabMod, &tabSteps, &tabFx })
    {
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        b->getProperties().set ("tab", true);
        b->getProperties().set ("accent", (int) theme::pink.getARGB());
        const int idx = i++;
        b->onClick = [this, idx] { showPage (idx); };
        addAndMakeVisible (*b);
    }
    tabMain.setToggleState (true, dontSendNotification);
    showPage (0);

    setSize (1100, 890);
    startTimerHz (4);
}

PsyCutEditor::~PsyCutEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PsyCutEditor::timerCallback()
{
    const bool playing = proc.uiPlaying.load();
    if (playing != lastPlaying) { lastPlaying = playing; repaint (getWidth() - 340, 0, 340, 60); }
}

void PsyCutEditor::showPage (int index)
{
    pageMain->setVisible (index == 0);
    pageMod->setVisible (index == 1);
    pageSteps->setVisible (index == 2);
    pageFx->setVisible (index == 3);
}

void PsyCutEditor::paint (Graphics& g)
{
    if (background.isNull() || background.getWidth() != getWidth() || background.getHeight() != getHeight())
        background = makeSunburst (getWidth(), getHeight());
    g.drawImageAt (background, 0, 0);

    // header ornaments (pixel art)
    drawPixelLogo (g, 24, 16, 5);
    g.setColour (Colour (0xff15152e));
    g.setFont (fnt (11.5f, true));
    g.drawText ("TEMPO-SYNCED CUTTER / STUTTER / GLITCH FX   v0.5", 25, 63, 520, 18, Justification::centredLeft);
    g.setColour (Colours::white);
    g.drawText ("TEMPO-SYNCED CUTTER / STUTTER / GLITCH FX   v0.5", 24, 62, 520, 18, Justification::centredLeft);

    drawPixelPlanet (g, getWidth() - 150, 36, 7, 4, theme::pinkLight, theme::cyan);
    drawPixelPlanet (g, getWidth() - 232, 22, 3, 4, theme::purple.brighter (0.4f), theme::yellow);
    drawBitmap (g, 640, 14, 5, { ".....KKKKKK.....", "....KbbbbbbK....", "..KKKKKKKKKKKK..", ".KRKYKGKCKPKRKYK", "KKKKKKKKKKKKKKKK" });
    g.setColour (theme::green.withAlpha (0.8f));
    g.fillRect (640 + 40, 14 + 25, 6, 18);
    drawBitmap (g, 392, 10, 4, { "....LLLL........", "..LLWWWWLL.LLL..", ".LWWWWWWWLLWWWL.", "LWWWWWWWWWWWWWWL", "LWWWWWWWWWWWWWWL", ".LLLLLLLLLLLLLL." });

    // transport status
    const bool playing = proc.uiPlaying.load();
    const auto pill = Rectangle<int> (getWidth() - 160, 78, 140, 22);
    pixelBox (g, pill, playing ? theme::pink : theme::panel, theme::bg, 2);
    g.setColour (playing ? theme::bg : theme::dim);
    g.setFont (fnt (11.5f, true));
    g.drawText (playing ? "PLAYING" : "STOPPED", pill, Justification::centred);

    // footer corner icons
    drawBitmap (g, 14, getHeight() - 20, 2, { ".KK..KK.", "KMMKKMMK", "KMMMMMMK", "KMMMMMMK", ".KMMMMK.", "..KMMK..", "...KK..." });
    drawBitmap (g, getWidth() - 30, getHeight() - 22, 2, { ".KKKKKK.", "KWWWWWWK", "KWKWWKWK", "KWKWWKWK", "KWWWWWWK", ".KWKKWK.", ".KWWWWK.", "..KKKK.." });
}

void PsyCutEditor::resized()
{
    background = Image();
    auto a = getLocalBounds().reduced (14, 0);
    a.removeFromTop (106);
    auto tabs = a.removeFromTop (36);
    tabMain.setBounds (tabs.removeFromLeft (120).reduced (2));
    tabMod.setBounds (tabs.removeFromLeft (150).reduced (2));
    tabSteps.setBounds (tabs.removeFromLeft (180).reduced (2));
    tabFx.setBounds (tabs.removeFromLeft (130).reduced (2));
    a.removeFromTop (6);
    a.removeFromBottom (24);
    for (auto* c : { pageMain.get(), pageMod.get(), pageSteps.get(), pageFx.get() })
        c->setBounds (a);
}
