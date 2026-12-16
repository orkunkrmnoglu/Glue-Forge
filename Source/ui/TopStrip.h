/*
  GlueForge – Faz 3: panelin üstündeki kontrol şeridi
  PRESET ◀ [ad] ▶ SAVE DELETE | A B COPY | UNDO REDO | MATCHED BYPASS · DELTA | OS
*/
#pragma once

#include "GlueUI.h"

class GlueForgeAudioProcessor;

namespace gfui
{
constexpr int kStripH = 44;

class StripLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StripLookAndFeel();
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
};

// küçük siyah basmalı buton; toggle ise amber LED
class StripButton : public juce::Button
{
public:
    StripButton (const juce::String& text, bool hasLed);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    juce::String subText;   // LED'li butonlarda küçük ikinci satır (ör. eşleştirme kazancı)
private:
    bool led;
};

// İçeride beliren basit diyalog (DAW penceresinin arkasında kalmaz)
class Overlay : public juce::Component
{
public:
    Overlay (const juce::String& title, const juce::String& message, bool withTextField, const juce::String& initialText,
             const juce::String& okText, std::function<void (bool ok, juce::String text)> onDone);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void parentHierarchyChanged() override;
    std::function<void()> onClosed;   // editör: diyaloğu güvenle yok et
private:
    void finish (bool ok);
    juce::String title, message;
    std::unique_ptr<juce::TextEditor> field;
    StripButton okBtn, cancelBtn;
    std::function<void (bool, juce::String)> done;
    juce::Rectangle<int> box;
};

class TopStrip : public juce::Component, private juce::Timer
{
public:
    explicit TopStrip (GlueForgeAudioProcessor&);
    ~TopStrip() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void (std::unique_ptr<Overlay>)> showOverlay;   // editör bağlar
    std::function<void (bool)> onSetup;                            // servis sayfası aç/kapa
    void setSetupShown (bool b) { setup.setToggleState (b, juce::dontSendNotification); }

private:
    void timerCallback() override;
    void refresh();
    void openPresetMenu();
    void askSave();
    void askDelete();

    GlueForgeAudioProcessor& proc;
    StripLookAndFeel lnf;
    StripButton prev { "<", false }, next { ">", false }, save { "SAVE", false }, del { "DELETE", false },
                slotA { "A", true }, slotB { "B", true }, copy { "COPY A>B", false },
                undo { "UNDO", false }, redo { "REDO", false },
                bypass { "MATCHED BYPASS", true }, delta { "DELTA", true }, setup { "SETUP", true };
    juce::Rectangle<int> displayArea;
    juce::String shownName, osText;
};

} // namespace gfui
