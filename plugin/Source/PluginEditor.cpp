#include "PluginEditor.h"
#include "BinaryData.h"
#include "StreamSettings.h"

namespace Colours_
{
    const juce::Colour bg      { 0xff0e1014 };
    const juce::Colour panel   { 0xff161a21 };
    const juce::Colour panel2  { 0xff1d222b };
    const juce::Colour line    { 0xff262c37 };
    const juce::Colour text    { 0xffe7eaf0 };
    const juce::Colour dim     { 0xff8a93a3 };
    const juce::Colour accent  { 0xff33d17a };   // status only
    const juce::Colour brand   { 0xffeef0f4 };   // buttons (logo is black/white)
    const juce::Colour ink     { 0xff111317 };
    const juce::Colour warn    { 0xfff5c044 };
    const juce::Colour err     { 0xffff5d5d };
}
using namespace Colours_;

static constexpr int headerH = 44;

//============================================================================== LookAndFeel
DarkLookAndFeel::DarkLookAndFeel()
{
    setColour (juce::TextButton::buttonColourId, panel2);
    setColour (juce::TextButton::buttonOnColourId, brand);
    setColour (juce::TextButton::textColourOffId, dim);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::Label::textColourId, text);
}

void DarkLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base,
                                            bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto c = b.isEnabled() ? base : panel2;
    if (! b.isEnabled()) {}
    else if (down)      c = c.brighter (0.15f);
    else if (over) c = c.brighter (0.07f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 8.0f);
    if (! b.getToggleState())
    {
        g.setColour (line);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
    }
}

juce::Font DarkLookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return juce::Font (juce::FontOptions (juce::jmin (15.0f, h * 0.45f), juce::Font::bold));
}

//============================================================================== Editor
MixStreamerEditor::MixStreamerEditor (MixStreamerProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    logo = juce::Drawable::createFromImageData (BinaryData::logo_svg, BinaryData::logo_svgSize);

    for (auto* b : { &btn16, &btn24 })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    btn16.setConnectedEdges (juce::Button::ConnectedOnRight);
    btn24.setConnectedEdges (juce::Button::ConnectedOnLeft);
    btn16.onClick = [this] { setQuality (0); };
    btn24.onClick = [this] { setQuality (1); };

    copyBtn.setColour (juce::TextButton::buttonColourId, brand);
    copyBtn.setColour (juce::TextButton::textColourOffId, ink);
    copyBtn.onClick = [this] { copyLink(); };
    addAndMakeVisible (copyBtn);

    setupBtn.setColour (juce::TextButton::buttonColourId, panel2);
    setupBtn.setColour (juce::TextButton::textColourOffId, dim);
    setupBtn.setTooltip ("Stable link via your own domain (Cloudflare Tunnel)");
    setupBtn.onClick = [this] { openLinkSetup(); };
    addAndMakeVisible (setupBtn);

    linkLabel.setFont (juce::FontOptions (12.0f));
    linkLabel.setColour (juce::Label::textColourId, dim);
    linkLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (linkLabel);

    feedbackLabel.setFont (juce::FontOptions (12.0f));
    feedbackLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (feedbackLabel);

    setSize (380, 280);
    timerCallback();
    startTimerHz (10);
}

MixStreamerEditor::~MixStreamerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MixStreamerEditor::setQuality (int index)
{
    if (auto* param = proc.apvts.getParameter (MixStreamerProcessor::qualityParamId))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
    timerCallback();
}

void MixStreamerEditor::copyLink()
{
    const auto url = proc.getHub().getPublicUrl();
    if (url.isNotEmpty())
    {
        juce::SystemClipboard::copyTextToClipboard (url);
        feedbackLabel.setColour (juce::Label::textColourId, accent);
        feedbackLabel.setText ("Link copied to clipboard", juce::dontSendNotification);
    }
    else
    {
        feedbackLabel.setColour (juce::Label::textColourId, err);
        feedbackLabel.setText ("No public link yet - see status above", juce::dontSendNotification);
    }
    feedbackUntil = juce::Time::getMillisecondCounter() + 3000;
}

void MixStreamerEditor::timerCallback()
{
    auto& hub = proc.getHub();
    juce::String text, hint;
    juce::Colour col = warn;

    const auto serverError = hub.getServerError();
    if (! hub.isActive() && serverError.isNotEmpty()) { text = "Cannot start";   col = err; hint = serverError; }
    else if (! hub.isActive())                    { text = "Waiting for audio";  col = dim; hint = "Starts automatically when audio plays"; }
    else if (! proc.getSender().isStreaming())    { text = "Another instance is streaming"; }
    else switch (hub.getTunnelState())
    {
        case TunnelState::online:        text = "Online";                col = accent; break;
        case TunnelState::starting:      text = "Starting tunnel...";    hint = "Usually takes 3-10 s"; break;
        case TunnelState::authError:     text = "Tunnel token rejected"; col = err; hint = "Check Link setup"; break;
        case TunnelState::verifying:     text = "Link warming up...";    break;
        case TunnelState::unconfirmed:   text = "Online (link not confirmed)"; break;
        case TunnelState::missingBinary: text = "cloudflared not found"; col = err; hint = "Install cloudflared or use the release build"; break;
        case TunnelState::error:         text = "Tunnel offline - retrying"; col = err; hint = "Check internet connection"; break;
        case TunnelState::disabled:      text = "Local only";            col = accent;
                                         hint = "http://127.0.0.1:" + juce::String (hub.getPort()); break;
        case TunnelState::idle:          text = "Idle";                  col = dim; break;
    }

    const int l = hub.getListenerCount();
    if (text != statusText || col != statusColour || l != listeners)
    {
        statusText = text;
        statusColour = col;
        listeners = l;
        repaint();
    }

    const bool is16 = proc.apvts.getRawParameterValue (MixStreamerProcessor::qualityParamId)->load() < 0.5f;
    btn16.setToggleState (is16, juce::dontSendNotification);
    btn24.setToggleState (! is16, juce::dontSendNotification);

    const auto url = hub.getPublicUrl();
    linkLabel.setText (url.isNotEmpty() ? url : hint, juce::dontSendNotification);
    copyBtn.setEnabled (url.isNotEmpty());
    copyBtn.setColour (juce::TextButton::textColourOffId, url.isNotEmpty() ? ink : dim);

    if (feedbackUntil != 0 && juce::Time::getMillisecondCounter() > feedbackUntil)
    {
        feedbackUntil = 0;
        feedbackLabel.setText ({}, juce::dontSendNotification);
    }
}

void MixStreamerEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto area = getLocalBounds().reduced (16);

    // Header: logo + name
    auto top = area.removeFromTop (headerH);
    if (logo != nullptr)
        logo->drawWithin (g, top.removeFromLeft (headerH).toFloat(), juce::RectanglePlacement::centred, 1.0f);
    top.removeFromLeft (10);
    g.setColour (text);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("SAMOV STREAMER", top.removeFromTop (headerH / 2 + 2), juce::Justification::bottomLeft);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText (juce::String::fromUTF8 ("Samo Posp\xc3\xad\xc5\xa1il  \xc2\xb7  sound / mix / master"),
                top.withTrimmedTop (2), juce::Justification::topLeft);

    // Status card
    area.removeFromTop (10);
    auto card = area.removeFromTop (58).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (card, 12.0f);
    g.setColour (line);
    g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);

    auto inner = card.reduced (16.0f, 0.0f);
    const bool online = statusColour == accent;
    const auto dotCol = statusColour;
    auto dot = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ inner.getX() + 5.0f, inner.getCentreY() });
    if (online)
    {
        g.setColour (dotCol.withAlpha (0.25f));
        g.fillEllipse (dot.expanded (4.0f));
    }
    g.setColour (dotCol);
    g.fillEllipse (dot);

    auto countArea = inner.removeFromRight (90.0f);
    g.setColour (text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawFittedText (statusText,
                inner.withTrimmedLeft (22.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    g.setColour (online ? text : dim);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText (online ? juce::String (listeners) : "-", countArea.removeFromTop (card.getHeight() * 0.62f).toNearestInt(),
                juce::Justification::bottomRight);
    g.setColour (dim);
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (listeners == 1 ? "LISTENER" : "LISTENERS", countArea.toNearestInt(), juce::Justification::topRight);

    // Section label
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("STREAM QUALITY", getLocalBounds().reduced (16).withTop (16 + headerH + 10 + 58 + 12).withHeight (14),
                juce::Justification::centredLeft);
}

void MixStreamerEditor::resized()
{
    setupBtn.setBounds (getLocalBounds().reduced (16).removeFromTop (24).removeFromRight (92));
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (headerH + 10 + 58 + 12 + 14 + 6);

    auto row = area.removeFromTop (36);
    btn16.setBounds (row.removeFromLeft (row.getWidth() / 2));
    btn24.setBounds (row);

    area.removeFromTop (12);
    auto linkRow = area.removeFromTop (36);
    copyBtn.setBounds (linkRow.removeFromRight (120));
    linkRow.removeFromRight (8);
    linkLabel.setBounds (linkRow);

    feedbackLabel.setBounds (area.removeFromTop (22));
}

void MixStreamerEditor::openLinkSetup()
{
    const auto current = StreamSettings::load();
    auto* w = new juce::AlertWindow ("Link setup",
        "Stable link via your own domain (Cloudflare named tunnel).\n"
        "In Cloudflare the public hostname must point to HTTP 127.0.0.1:"
            + juce::String (StreamSettings::namedTunnelPort) + ".\n"
        "Leave both fields empty to use a temporary trycloudflare.com link.",
        juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("host", current.host, "Public hostname (e.g. listen.example.sk)");
    w->addTextEditor ("token", current.token, "Tunnel token", true);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MixStreamerEditor> safeThis (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, w] (int result)
    {
        if (result != 1) return;
        const auto rawHost = w->getTextEditorContents ("host").trim();
        const auto token   = w->getTextEditorContents ("token").trim();
        StreamSettings::Tunnel t;

        if (rawHost.isNotEmpty() || token.isNotEmpty())
        {
            t.host = StreamSettings::normaliseHost (rawHost);
            t.token = token;
            juce::String problem;
            if (t.host.isEmpty())                                problem = "The hostname doesn't look right (e.g. listen.example.sk).";
            else if (! StreamSettings::looksLikeTunnelToken (token)) problem = "The tunnel token doesn't look right. Copy the whole long string after --token.";
            if (problem.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Link setup", problem);
                return;
            }
        }

        if (! StreamSettings::save (t))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Link setup", "Could not save the settings.");
            return;
        }
        if (safeThis != nullptr)
        {
            // restart server + tunnel with the new settings (starts again when audio flows)
            safeThis->proc.getHub().deactivate();
            safeThis->feedbackLabel.setColour (juce::Label::textColourId, accent);
            safeThis->feedbackLabel.setText (t.isSet() ? "Saved - stable link active" : "Saved - temporary links",
                                             juce::dontSendNotification);
            safeThis->feedbackUntil = juce::Time::getMillisecondCounter() + 4000;
        }
    }), true);
}
