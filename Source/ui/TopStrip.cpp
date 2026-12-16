#include "TopStrip.h"
#include "../PluginProcessor.h"

namespace gfui
{
using namespace juce;

static const Colour cream   { 0xffd8d2c2 };
static const Colour amber   { 0xffffb12e };
static const Colour amberTx { 0xffffcf6e };

// ═══════════════════════════ LookAndFeel ═══════════════════════════
StripLookAndFeel::StripLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xf51b1a18));
    setColour (PopupMenu::textColourId, cream);
    setColour (PopupMenu::headerTextColourId, Colour (0xff8d8a80));
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff5a4320));
    setColour (PopupMenu::highlightedTextColourId, amberTx);
    setColour (TextEditor::backgroundColourId, Colour (0xff0e0e0d));
    setColour (TextEditor::textColourId, Colour (0xffe6dcc3));
    setColour (TextEditor::highlightColourId, Colour (0xff5a4320));
    setColour (TextEditor::outlineColourId, Colour (0xff4a4844));
    setColour (TextEditor::focusedOutlineColourId, Colour (0xff8a6a30));
    setColour (CaretComponent::caretColourId, amberTx);
}

Font StripLookAndFeel::getPopupMenuFont() { return Fonts::label (14, 0.04f); }

void StripLookAndFeel::drawPopupMenuSectionHeader (Graphics& g, const Rectangle<int>& area, const String& name)
{
    g.setFont (Fonts::label (11, 0.25f));
    g.setColour (findColour (PopupMenu::headerTextColourId));
    g.drawText (name.toUpperCase(), area.reduced (12, 0), Justification::bottomLeft, false);
}

// ═══════════════════════════ buton ═══════════════════════════
StripButton::StripButton (const String& label, bool hasLed) : Button (label), led (hasLed)
{
    setTitle (label);
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void StripButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    const float alpha = isEnabled() ? 1.0f : 0.35f;

    Path p; p.addRoundedRectangle (r, 3.0f);
    ColourGradient bg (down ? Colour (0xff161615) : Colour (highlighted ? 0xff45443f : 0xff3a3936), 0, r.getY(),
                       down ? Colour (0xff262523) : Colour (0xff1d1c1a), 0, r.getBottom(), false);
    g.setGradientFill (bg); g.fillPath (p);
    g.setColour (Colours::black.withAlpha (0.9f)); g.strokePath (p, PathStrokeType (1.0f));
    if (! down) { g.setColour (Colours::white.withAlpha (0.12f)); g.drawLine (r.getX() + 3, r.getY() + 1.2f, r.getRight() - 3, r.getY() + 1.2f, 1.0f); }

    auto content = r.reduced (6.0f, 2.0f);
    if (led)
    {
        const auto c = Point<float> (content.getX() + 4.0f, r.getCentreY());
        if (on)
        {
            for (int k = 4; k > 0; --k) { g.setColour (amber.withAlpha (0.10f)); g.fillEllipse (c.x - 3 - k, c.y - 3 - k, 6.0f + 2 * k, 6.0f + 2 * k); }
            ColourGradient lg (Colour (0xfffff2c4), c.x - 1, c.y - 1, Colour (0xffb86800), c.x + 3, c.y + 3, true);
            g.setGradientFill (lg);
        }
        else g.setColour (Colour (0xff4a3a20));
        g.fillEllipse (c.x - 3, c.y - 3, 6, 6);
        g.setColour (Colours::black.withAlpha (0.6f)); g.drawEllipse (c.x - 3, c.y - 3, 6, 6, 0.6f);
        content.removeFromLeft (14.0f);
    }

    const auto tx = (on ? amberTx : cream).withMultipliedAlpha (alpha);
    const auto label = getButtonText();
    if (label == "<" || label == ">")
    {
        const auto c = r.getCentre();
        Path t;
        if (label == "<") t.addTriangle (c.x + 3, c.y - 5, c.x + 3, c.y + 5, c.x - 4, c.y);
        else             t.addTriangle (c.x - 3, c.y - 5, c.x - 3, c.y + 5, c.x + 4, c.y);
        g.setColour (tx); g.fillPath (t);
        return;
    }
    if (subText.isNotEmpty())
    {
        g.setColour (tx);
        g.setFont (Fonts::label (11, 0.12f));
        g.drawText (label, content.removeFromTop (content.getHeight() * 0.55f), Justification::centredLeft, false);
        g.setColour (tx.withMultipliedAlpha (0.7f));
        g.setFont (Fonts::label (9, 0.1f));
        g.drawText (subText, content, Justification::centredLeft, false);
    }
    else
    {
        g.setColour (tx);
        g.setFont (Fonts::label (11, 0.12f));
        g.drawText (label, content, led ? Justification::centredLeft : Justification::centred, false);
    }
}

// ═══════════════════════════ diyalog ═══════════════════════════
Overlay::Overlay (const String& t, const String& m, bool withField, const String& initial, const String& okText,
                  std::function<void (bool, String)> onDone)
    : title (t), message (m), okBtn (okText, false), cancelBtn (String::fromUTF8 ("VAZGE\xc3\x87"), false), done (std::move (onDone))
{
    setWantsKeyboardFocus (true);
    if (withField)
    {
        field = std::make_unique<TextEditor>();
        field->setFont (Fonts::label (15, 0.03f));
        field->setText (initial, false);
        field->setIndents (8, 6);
        field->setColour (TextEditor::backgroundColourId, Colour (0xff0e0e0d));
        field->setColour (TextEditor::textColourId, Colour (0xffe6dcc3));
        field->setColour (TextEditor::highlightColourId, Colour (0xff5a4320));
        field->setColour (TextEditor::highlightedTextColourId, Colour (0xffffcf6e));
        field->setColour (TextEditor::outlineColourId, Colour (0xff4a4844));
        field->setColour (TextEditor::focusedOutlineColourId, Colour (0xff8a6a30));
        field->setColour (CaretComponent::caretColourId, Colour (0xffffcf6e));
        field->onReturnKey = [this] { finish (true); };
        field->onEscapeKey = [this] { finish (false); };
        addAndMakeVisible (*field);
    }
    okBtn.onClick = [this] { finish (true); };
    cancelBtn.onClick = [this] { finish (false); };
    addAndMakeVisible (okBtn);
    addAndMakeVisible (cancelBtn);
}

void Overlay::parentHierarchyChanged()
{
    if (auto* p = getParentComponent())
    {
        setBounds (p->getLocalBounds());
        MessageManager::callAsync ([sp = SafePointer<Overlay> (this)] {
            if (sp == nullptr || ! sp->isShowing()) return;   // ekranda değilse odak alınamaz
            if (sp->field) { sp->field->grabKeyboardFocus(); sp->field->selectAll(); }
            else sp->grabKeyboardFocus();
        });
    }
}

void Overlay::resized()
{
    const int h = field ? 168 : 136;
    box = Rectangle<int> (0, 0, 400, h).withCentre (getLocalBounds().getCentre());
    auto r = box.reduced (20);
    r.removeFromTop (48);
    if (field) { field->setBounds (r.removeFromTop (32)); r.removeFromTop (10); }
    auto row = r.removeFromBottom (28);
    okBtn.setBounds (row.removeFromRight (96));
    row.removeFromRight (8);
    cancelBtn.setBounds (row.removeFromRight (96));
}

void Overlay::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.55f));
    Path p; p.addRoundedRectangle (box.toFloat(), 6.0f);
    DropShadow (Colours::black.withAlpha (0.8f), 18, { 0, 8 }).drawForPath (g, p);
    ColourGradient bg (Colour (0xff2c2c2a), 0, (float) box.getY(), Colour (0xff161615), 0, (float) box.getBottom(), false);
    g.setGradientFill (bg); g.fillPath (p);
    g.setColour (Colours::black); g.strokePath (p, PathStrokeType (1.0f));
    g.setColour (Colours::white.withAlpha (0.12f)); g.drawLine ((float) box.getX() + 6, (float) box.getY() + 1.5f, (float) box.getRight() - 6, (float) box.getY() + 1.5f);

    auto r = box.reduced (20);
    g.setColour (Colour (0xffe6dcc3)); g.setFont (Fonts::labelBold (15, 0.12f));
    g.drawText (title.toUpperCase(), r.removeFromTop (20), Justification::centredLeft, false);
    g.setColour (Colour (0xffa9a597)); g.setFont (Fonts::label (12, 0.02f));
    g.drawFittedText (message, r.removeFromTop (24), Justification::centredLeft, 2);
}

bool Overlay::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { finish (false); return true; }
    if (k == KeyPress::returnKey) { finish (true); return true; }
    return false;
}

void Overlay::finish (bool ok)
{
    if (done == nullptr) return;
    auto cb = std::move (done);
    done = nullptr;
    setVisible (false);
    cb (ok, field ? field->getText() : String());
    if (onClosed) MessageManager::callAsync (onClosed);
}

// ═══════════════════════════ şerit ═══════════════════════════
TopStrip::TopStrip (GlueForgeAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    for (auto* b : { &prev, &next, &save, &del, &slotA, &slotB, &copy, &undo, &redo, &bypass, &delta, &setup })
        addAndMakeVisible (*b);

    prev.onClick = [this] { proc.presets.step (-1); refresh(); };
    next.onClick = [this] { proc.presets.step (1); refresh(); };
    save.onClick = [this] { askSave(); };
    del.onClick  = [this] { askDelete(); };
    slotA.onClick = [this] { proc.selectSlot (0); refresh(); };
    slotB.onClick = [this] { proc.selectSlot (1); refresh(); };
    copy.onClick  = [this] { proc.copyActiveToOther(); };
    undo.onClick  = [this] { proc.undoManager.undo(); refresh(); };
    redo.onClick  = [this] { proc.undoManager.redo(); refresh(); };
    bypass.onClick = [this] { proc.setMonitorMode (proc.getMonitorMode() == 1 ? 0 : 1); refresh(); };
    delta.onClick  = [this] { proc.setMonitorMode (proc.getMonitorMode() == 2 ? 0 : 2); refresh(); };
    setup.onClick  = [this] { const bool show = ! setup.getToggleState(); setup.setToggleState (show, dontSendNotification); if (onSetup) onSetup (show); };
    setup.setTooltip ("Service page: character, stereo link, sidechain tilt, oversampling, meter calibration");

    prev.setTooltip ("Previous preset");  next.setTooltip ("Next preset");
    bypass.setTooltip ("Bypass at the same loudness as the processed signal");
    delta.setTooltip ("Listen only to what the compressor and transformer change");

    refresh();
    startTimerHz (15);
}

TopStrip::~TopStrip()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TopStrip::resized()
{
    prev.setBounds (70, 10, 26, 24);
    displayArea = { 100, 8, 250, 28 };
    next.setBounds (354, 10, 26, 24);
    save.setBounds (388, 10, 52, 24);
    del.setBounds (444, 10, 60, 24);
    slotA.setBounds (528, 10, 34, 24);
    slotB.setBounds (566, 10, 34, 24);
    copy.setBounds (604, 10, 72, 24);
    undo.setBounds (692, 10, 52, 24);
    redo.setBounds (748, 10, 52, 24);
    bypass.setBounds (820, 6, 140, 32);
    delta.setBounds (966, 6, 80, 32);
    setup.setBounds (1068, 10, 88, 24);
}

void TopStrip::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    ColourGradient bg (Colour (0xff2b2b29), 0, 0, Colour (0xff141413), 0, b.getHeight(), false);
    g.setGradientFill (bg); g.fillRect (b);
    for (int y = 0; y < getHeight(); y += 2)
    { g.setColour (Colours::white.withAlpha ((y / 2) % 3 == 0 ? 0.025f : 0.012f)); g.drawHorizontalLine (y, 0, b.getWidth()); }
    g.setColour (Colours::white.withAlpha (0.14f)); g.drawHorizontalLine (0, 0, b.getWidth());
    g.setColour (Colours::black); g.drawHorizontalLine (getHeight() - 1, 0, b.getWidth());

    auto label = [&g] (const String& s, Rectangle<float> r, Justification j = Justification::centredLeft) {
        g.setFont (Fonts::label (10, 0.25f)); g.setColour (Colour (0xff8d8a80)); g.drawText (s, r, j, false);
    };
    label ("PRESET", { 16, 0, 54, 44 });
    for (float x : { 516.0f, 684.0f, 810.0f, 1056.0f, 1166.0f })
    { g.setColour (Colours::black.withAlpha (0.8f)); g.drawVerticalLine ((int) x, 8, 36); g.setColour (Colours::white.withAlpha (0.08f)); g.drawVerticalLine ((int) x + 1, 8, 36); }

    // preset penceresi (gömülü siyah ekran)
    const auto d = displayArea.toFloat();
    g.setColour (Colour (0xff0b0b0a)); g.fillRoundedRectangle (d, 3.0f);
    ColourGradient in (Colours::black.withAlpha (0.9f), 0, d.getY(), Colours::transparentBlack, 0, d.getY() + 7, false);
    g.setGradientFill (in); g.fillRoundedRectangle (d, 3.0f);
    g.setColour (Colours::white.withAlpha (0.10f)); g.drawLine (d.getX() + 3, d.getBottom() + 0.5f, d.getRight() - 3, d.getBottom() + 0.5f);
    g.setColour (Colour (0xffe6dcc3)); g.setFont (Fonts::label (15, 0.04f));
    g.drawText (shownName, d.reduced (10, 0).withTrimmedRight (14), Justification::centredLeft, true);
    Path tri; const float tx = d.getRight() - 14, ty = d.getCentreY();
    tri.addTriangle (tx - 4, ty - 2, tx + 4, ty - 2, tx, ty + 3);
    g.setColour (Colour (0xff8d8a80)); g.fillPath (tri);

    // oversampling göstergesi
    g.setFont (Fonts::label (9, 0.1f)); g.setColour (Colour (0xff8d8a80));
    g.drawText ("OVERSAMPLING", Rectangle<float> (1180, 9, 160, 12), Justification::centred, false);
    g.setFont (Fonts::label (12, 0.1f)); g.setColour (cream);
    g.drawText (osText, Rectangle<float> (1180, 21, 160, 15), Justification::centred, false);
}

void TopStrip::mouseUp (const MouseEvent& e)
{
    if (displayArea.contains (e.getPosition()))
        openPresetMenu();
}

void TopStrip::timerCallback() { refresh(); }

void TopStrip::refresh()
{
    const int mode = proc.getMonitorMode();
    const int slot = proc.getActiveSlot();
    slotA.setToggleState (slot == 0, dontSendNotification);
    slotB.setToggleState (slot == 1, dontSendNotification);
    copy.setButtonText (slot == 0 ? "COPY A>B" : "COPY B>A");
    undo.setEnabled (proc.undoManager.canUndo());
    redo.setEnabled (proc.undoManager.canRedo());
    del.setEnabled (proc.presets.isCurrentUser());
    bypass.setToggleState (mode == 1, dontSendNotification);
    delta.setToggleState (mode == 2, dontSendNotification);

    const auto sub = mode == 1 ? "MATCH " + String (proc.matchGainDb(), 1) + " dB" : String ("LOUDNESS MATCHED");
    if (sub != bypass.subText) { bypass.subText = sub; bypass.repaint(); }
    const String dsub = "DIFFERENCE";
    if (delta.subText != dsub) { delta.subText = dsub; delta.repaint(); }

    const auto name = proc.presets.getCurrentName();
    const int f = proc.getCurrentOversampling();
    const String os = (f == 1 ? String ("OFF") : String (f) + "x") + String::fromUTF8 (" \xc2\xb7 ") + (proc.isRenderMode() ? "RENDER" : "LIVE");
    if (name != shownName || os != osText) { shownName = name; osText = os; repaint(); }
}

void TopStrip::openPresetMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Factory");
    const auto factory = proc.presets.getFactoryNames();
    const bool user = proc.presets.isCurrentUser();
    const auto cur = proc.presets.getCurrentName();
    for (int i = 0; i < factory.size(); ++i)
        m.addItem (1 + i, factory[i], true, ! user && factory[i] == cur);
    const auto users = proc.presets.getUserNames();
    m.addSectionHeader ("User");
    if (users.isEmpty()) m.addItem (-1, "(none yet)", false);
    for (int i = 0; i < users.size(); ++i)
        m.addItem (1000 + i, users[i], true, user && users[i] == cur);
    m.addSeparator();
    m.addItem (9001, "Save as...");
    m.addItem (9002, "Show preset folder");

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (displayArea))
                                         .withMinimumWidth (displayArea.getWidth()),
        [this, users, sp = SafePointer<TopStrip> (this)] (int r) {
            if (sp == nullptr || r <= 0) return;
            if (r == 9001) { askSave(); return; }
            if (r == 9002)
            {
                auto d = proc.presets.getDirectory(); d.createDirectory();
                d.revealToUser();
                return;
            }
            if (r >= 1000) proc.presets.loadUser (users[r - 1000]);
            else proc.presets.loadFactory (r - 1);
            refresh();
        });
}

void TopStrip::askSave()
{
    if (! showOverlay) return;
    const auto initial = proc.presets.isCurrentUser() ? proc.presets.getCurrentName() : String();
    showOverlay (std::make_unique<Overlay> ("Preset kaydet",
        String::fromUTF8 ("Ayn\xc4\xb1 adda bir kullan\xc4\xb1""c\xc4\xb1 preseti varsa \xc3\xbczerine yaz\xc4\xb1l\xc4\xb1r."),
        true, initial, "KAYDET",
        [this, sp = SafePointer<TopStrip> (this)] (bool ok, String text) {
            if (sp == nullptr || ! ok || text.trim().isEmpty()) return;
            proc.presets.saveUser (text);
            refresh();
        }));
}

void TopStrip::askDelete()
{
    if (! showOverlay || ! proc.presets.isCurrentUser()) return;
    const auto name = proc.presets.getCurrentName();
    showOverlay (std::make_unique<Overlay> ("Preset sil",
        "\"" + name + String::fromUTF8 ("\" \xc3\xa7\xc3\xb6p kutusuna ta\xc5\x9f\xc4\xb1nacak."),
        false, String(), String::fromUTF8 ("S\xc4\xb0L"),
        [this, name, sp = SafePointer<TopStrip> (this)] (bool ok, String) {
            if (sp == nullptr || ! ok) return;
            proc.presets.deleteUser (name);
            refresh();
        }));
}

} // namespace gfui
