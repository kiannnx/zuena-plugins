#include "Editor.h"
#include <BinaryData.h>
#include <cmath>
#include <numbers>

namespace sirena
{
namespace
{
juce::Font font(float size, bool bold = false)
{
    static auto regular =
        juce::Typeface::createSystemTypefaceFor(BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
    static auto strong = juce::Typeface::createSystemTypefaceFor(BinaryData::InterSemiBold_ttf,
                                                                 BinaryData::InterSemiBold_ttfSize);
    return juce::Font(juce::FontOptions(bold ? strong : regular).withHeight(size));
}
juce::Point<float> polar(juce::Point<float> origin, float radius, float angle)
{
    return {origin.x + radius * std::sin(angle), origin.y - radius * std::cos(angle)};
}
/** Logo ZUENA: punto con Z (invertido sobre fondo oscuro). Geometría intacta, sin efectos. */
void stamp(juce::Graphics &g, juce::Rectangle<float> box, bool dark)
{
    g.setColour(dark ? juce::Colours::white : juce::Colours::black);
    g.fillEllipse(box);
    const auto s = box.getWidth() / 64.0f;
    juce::Path z;
    z.startNewSubPath(19, 20);
    z.lineTo(45, 20);
    z.lineTo(19, 44);
    z.lineTo(45, 44);
    g.setColour(dark ? juce::Colours::black : juce::Colours::white);
    g.strokePath(z, juce::PathStrokeType(6.5f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 juce::AffineTransform::scale(s).translated(box.getX(), box.getY()));
}
const juce::Colour screen{0xff151a19};
const juce::Colour screenInk{0xffefeee8};
const juce::Colour screenMuted{0xff8f9893};
const juce::Colour cyan{0xff5ff0ff};   // iridiscente: solo como luz (la curva corregida)
const juce::Colour violet{0xffb9a8ff}; // iridiscente: la nota objetivo
} // namespace

juce::String noteName(int midi)
{
    if (midi < 0 || midi > 127)
        return utf("—");
    return utf(noteNames[static_cast<std::size_t>(midi % 12)]) + juce::String(midi / 12 - 1);
}

juce::Colour PanelStyle::paper() const
{
    return juce::Colour(dark ? 0xff141617 : 0xfff5f5f3);
}
juce::Colour PanelStyle::ink() const
{
    return juce::Colour(dark ? 0xfff2f1ed : 0xff181a1c);
}
juce::Colour PanelStyle::muted() const
{
    return juce::Colour(dark ? 0xffb1b4b5 : 0xff555b5e);
}
juce::Colour PanelStyle::rim() const
{
    return ink().withAlpha(0.18f);
}
void PanelStyle::apply(bool night)
{
    dark = night;
    const auto surface = dark ? juce::Colour(0xff27292b) : juce::Colour(0xfffdfdfb);
    setColour(juce::TextButton::buttonColourId, surface);
    setColour(juce::TextButton::buttonOnColourId, ink());
    setColour(juce::TextButton::textColourOffId, ink());
    setColour(juce::TextButton::textColourOnId, paper());
    setColour(juce::ComboBox::backgroundColourId, surface);
    setColour(juce::ComboBox::outlineColourId, rim());
    setColour(juce::ComboBox::arrowColourId, muted());
    setColour(juce::ComboBox::textColourId, ink());
    setColour(juce::Slider::textBoxTextColourId, ink());
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, ink());
    setColour(juce::TextEditor::textColourId, ink());
    setColour(juce::TextEditor::backgroundColourId, surface);
    setColour(juce::TextEditor::highlightColourId, ink().withAlpha(0.2f));
    setColour(juce::CaretComponent::caretColourId, ink());
    setColour(juce::PopupMenu::backgroundColourId, paper());
    setColour(juce::PopupMenu::textColourId, ink());
    setColour(juce::PopupMenu::highlightedBackgroundColourId, ink());
    setColour(juce::PopupMenu::highlightedTextColourId, paper());
    setColour(juce::TooltipWindow::backgroundColourId, ink());
    setColour(juce::TooltipWindow::textColourId, paper());
    setColour(juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
}
void PanelStyle::drawButtonBackground(juce::Graphics &g, juce::Button &button, const juce::Colour &fill, bool hover,
                                      bool down)
{
    const auto area = button.getLocalBounds().toFloat().reduced(0.75f);
    const auto face = button.getToggleState() ? ink() : fill;
    g.setColour(face.interpolatedWith(button.getToggleState() ? paper() : ink(), down ? 0.17f : (hover ? 0.09f : 0.0f)));
    g.fillRoundedRectangle(area, 7.0f);
    g.setColour(button.hasKeyboardFocus(false) ? muted() : rim());
    g.drawRoundedRectangle(area, 7.0f, 1.0f);
}
juce::Font PanelStyle::getTextButtonFont(juce::TextButton &, int h)
{
    return font(std::min(15.0f, h * 0.47f), true);
}
juce::Font PanelStyle::getComboBoxFont(juce::ComboBox &b)
{
    return font(std::min(15.0f, b.getHeight() * 0.5f));
}
juce::Font PanelStyle::getPopupMenuFont()
{
    return font(15.0f);
}
juce::Label *PanelStyle::createSliderTextBox(juce::Slider &slider)
{
    auto *label = LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(font(14.0f));
    label->setJustificationType(juce::Justification::centred);
    return label;
}
void PanelStyle::drawRotarySlider(juce::Graphics &g, int x, int y, int w, int h, float pos, float start, float end,
                                  juce::Slider &slider)
{
    const juce::Point<float> c{static_cast<float>(x) + w * 0.5f, static_cast<float>(y) + h * 0.5f};
    const float r = std::min(std::min(w, h) * 0.43f, 52.0f);
    const float a = start + pos * (end - start);
    const float alpha = slider.isEnabled() ? 1.0f : 0.35f;
    juce::Path track, active;
    track.addCentredArc(c.x, c.y, r, r, 0, start, end, true);
    const float zero = slider.getMinimum() < 0 ? static_cast<float>(slider.valueToProportionOfLength(0)) : 0;
    const float origin = start + zero * (end - start);
    active.addCentredArc(c.x, c.y, r, r, 0, std::min(origin, a), std::max(origin, a), true);
    g.setColour(rim().withMultipliedAlpha(alpha));
    g.strokePath(track, juce::PathStrokeType(2.4f));
    g.setColour(ink().withMultipliedAlpha(alpha));
    if (std::abs(origin - a) > 0.001f)
        g.strokePath(active, juce::PathStrokeType(2.8f));
    const auto bounds = juce::Rectangle<float>(r * 1.62f, r * 1.62f).withCentre(c);
    g.setColour((dark ? juce::Colour(0xff2c2e30) : juce::Colour(0xffffffff)).withMultipliedAlpha(alpha));
    g.fillEllipse(bounds);
    g.setColour(rim().withMultipliedAlpha(alpha));
    g.drawEllipse(bounds, 1.0f);
    g.setColour(ink().withMultipliedAlpha(alpha));
    g.drawLine({polar(c, r * 0.38f, a), polar(c, r * 0.68f, a)}, 2.5f);
}

Editor::Editor(Processor &p) : AudioProcessorEditor(p), processor(p)
{
    refreshTheme(processor.isDark());
    setLookAndFeel(&style);
    auto &tree = processor.tree();
    for (std::size_t i = 0; i < dials.size(); ++i)
    {
        auto &k = knobs[i];
        k.setName(utf(dials[i].name));
        k.setTitle(utf(dials[i].name));
        k.setTooltip(utf(dials[i].hint));
        k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 92, 22);
        // El texto («+1,5 st», «25 ms») lo da el parámetro: el mismo en la perilla y en la automatización del DAW.
        k.setDoubleClickReturnValue(true, dials[i].initial);
        addAndMakeVisible(k);
        knobLinks[i] = std::make_unique<SliderAttachment>(tree, dials[i].id, k);
    }
    const auto fill = [](juce::ComboBox &box, std::span<const char *const> items)
    {
        for (std::size_t i = 0; i < items.size(); ++i)
            box.addItem(utf(items[i]), static_cast<int>(i) + 1);
    };
    fill(key, noteNames);
    fill(scale, scaleNames);
    fill(voice, voiceNames);
    fill(mode, modeNames);
    const std::array<std::pair<juce::ComboBox *, Param>, 4> combos{
        {{&key, Param::key}, {&scale, Param::scale}, {&voice, Param::voice}, {&mode, Param::mode}}};
    const std::array<const char *, 4> comboTitles{{"Tonalidad", "Escala", "Registro", "Modo"}};
    const std::array<const char *, 4> comboHints{
        {"Tónica de la escala.", "Notas permitidas. En Cromática se corrige a la nota más cercana.",
         "Rango de la voz. Limita las octavas posibles y define la latencia del modo Estudio.",
         "Estudio preserva los formantes (latencia de 15 a 36 ms). Directo es para monitorear al grabar (~5 ms)."}};
    for (std::size_t i = 0; i < combos.size(); ++i)
    {
        auto *box = combos[i].first;
        box->setTitle(utf(comboTitles[i]));
        box->setTooltip(utf(comboHints[i]));
        addAndMakeVisible(*box);
        comboLinks[i] = std::make_unique<ComboAttachment>(tree, paramID(combos[i].second), *box);
    }
    for (std::size_t i = 0; i < presets.size(); ++i)
        preset.addItem(utf(presets[i].name), static_cast<int>(i) + 1);
    preset.setTitle("Preset");
    preset.setTextWhenNothingSelected("Preset");
    preset.setTooltip(utf("Puntos de partida: Natural, Pop, Robot y En vivo."));
    preset.onChange = [this]
    {
        if (const int id = preset.getSelectedId(); id > 0)
            processor.applyPreset(static_cast<std::size_t>(id - 1));
    };
    addAndMakeVisible(preset);
    midi.setButtonText("Notas MIDI");
    midi.setTitle("Notas MIDI");
    midi.setTooltip(utf("Corrige hacia las notas que tocás por MIDI. Sin notas tocadas, usa la escala."));
    midi.setClickingTogglesState(true);
    bypass.setButtonText("Bypass");
    bypass.setTitle("Bypass");
    bypass.setTooltip(utf("Deja pasar la voz sin corregir, alineada con la latencia."));
    bypass.setClickingTogglesState(true);
    buttonLinks[0] = std::make_unique<ButtonAttachment>(tree, paramID(Param::midi), midi);
    buttonLinks[1] = std::make_unique<ButtonAttachment>(tree, paramID(Param::bypass), bypass);
    theme.setTitle("Tema");
    theme.setTooltip(utf("Alterna entre tema claro y oscuro."));
    theme.onClick = [this]
    {
        processor.setDark(!processor.isDark());
        refreshTheme(processor.isDark());
    };
    for (auto *b : {&midi, &bypass, &theme})
        addAndMakeVisible(*b);
    refreshTheme(processor.isDark());
    refreshMode();
    setResizable(true, true);
    setResizeLimits(800, 520, 1360, 880);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(baseWidth) / baseHeight);
    setSize(baseWidth, baseHeight);
    startTimerHz(30);
}

Editor::~Editor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void Editor::refreshTheme(bool night)
{
    style.apply(night);
    theme.setButtonText(night ? "Claro" : "Oscuro");
    sendLookAndFeelChange();
    repaint();
}

void Editor::refreshMode()
{
    const bool live = processor.value(Param::mode) >= 0.5f;
    liveShown = live;
    auto &formant = knobs[5];
    formant.setEnabled(!live);
    formant.setTooltip(utf(live ? "Formantes: disponible en modo Estudio. En Directo no se aplica."
                                : dials[5].hint));
}

void Editor::resized()
{
    const float s = static_cast<float>(getWidth()) / baseWidth;
    const auto px = [s](float v) { return juce::roundToInt(v * s); };
    auto area = getLocalBounds().reduced(px(22), px(16));
    header = area.removeFromTop(px(52));
    {
        auto h = header;
        theme.setBounds(h.removeFromRight(px(92)).withSizeKeepingCentre(px(92), px(34)));
        h.removeFromRight(px(10));
        bypass.setBounds(h.removeFromRight(px(92)).withSizeKeepingCentre(px(92), px(34)));
        h.removeFromRight(px(10));
        preset.setBounds(h.removeFromRight(px(160)).withSizeKeepingCentre(px(160), px(34)));
    }
    area.removeFromTop(px(8));
    selectors = area.removeFromTop(px(58));
    {
        auto row = selectors;
        const std::array<juce::Component *, 4> boxes{{&key, &scale, &voice, &mode}};
        const std::array<int, 4> widths{{110, 200, 130, 130}};
        for (std::size_t i = 0; i < boxes.size(); ++i)
        {
            auto cell = row.removeFromLeft(px(static_cast<float>(widths[i])));
            selectorLabels[i] = cell.removeFromTop(px(20));
            boxes[i]->setBounds(cell.withHeight(px(34)));
            row.removeFromLeft(px(12));
        }
        midi.setBounds(row.removeFromRight(px(130)).withTrimmedTop(px(20)).withHeight(px(34)));
    }
    area.removeFromTop(px(12));
    controlsArea = area.removeFromBottom(px(150));
    area.removeFromBottom(px(12));
    readoutArea = area.removeFromRight(px(230));
    area.removeFromRight(px(12));
    graph = area;
    auto row = controlsArea;
    const int cell = row.getWidth() / static_cast<int>(knobs.size());
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        auto c = row.removeFromLeft(cell);
        labels[i] = c.removeFromTop(px(22));
        knobs[i].setBounds(c.reduced(px(6), 0));
        knobs[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, px(92), px(22));
    }
}

void Editor::timerCallback()
{
    const std::size_t n = processor.popFrames(incoming);
    for (std::size_t i = 0; i < n; ++i)
    {
        history[historyHead] = incoming[i];
        historyHead = (historyHead + 1) % historyLength;
    }
    shown = processor.readout();
    if (shown.voiced)
        centre += (shown.outputMidi - centre) * 0.08;
    if ((processor.value(Param::mode) >= 0.5f) != liveShown)
        refreshMode();
    if (processor.isDark() != style.dark)
        refreshTheme(processor.isDark());
    if (const int id = preset.getSelectedId(); id > 0)
    {
        const auto &p = presets[static_cast<std::size_t>(id - 1)];
        const bool same = processor.value(Param::speed) == p.speed && processor.value(Param::humanize) == p.humanize &&
                          processor.value(Param::margin) == p.margin && processor.value(Param::vibrato) == p.vibrato &&
                          (processor.value(Param::mode) >= 0.5f) == (p.mode == Mode::live);
        if (!same)
            preset.setSelectedId(0, juce::dontSendNotification);
    }
    repaint(graph.getUnion(readoutArea));
}

void Editor::drawGraph(juce::Graphics &g) const
{
    const auto box = graph.toFloat();
    g.setColour(screen);
    g.fillRoundedRectangle(box, 10.0f);
    g.setColour(style.rim());
    g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
    const auto inner = box.reduced(14.0f, 12.0f);
    const auto c = processor.controls();
    const auto mask = pitchClassMask(c.key, c.scale);
    const double span = 7.5; // semitonos por encima y por debajo del centro
    const auto yOf = [&](double midi)
    { return static_cast<float>(inner.getCentreY() - (midi - centre) / span * inner.getHeight() * 0.5); };
    g.setFont(font(12.0f));
    for (int m = static_cast<int>(std::floor(centre - span)); m <= static_cast<int>(std::ceil(centre + span)); ++m)
    {
        const float y = yOf(m);
        if (y < inner.getY() || y > inner.getBottom())
            continue;
        const bool allowed = isAllowed(m, mask);
        g.setColour(screenInk.withAlpha(allowed ? 0.16f : 0.05f));
        g.drawHorizontalLine(juce::roundToInt(y), inner.getX() + 46.0f, inner.getRight());
        if (allowed)
        {
            g.setColour(screenMuted);
            g.drawText(noteName(m), juce::Rectangle<float>(inner.getX(), y - 8.0f, 42.0f, 16.0f),
                       juce::Justification::centredLeft);
        }
    }
    const auto plot = inner.withTrimmedLeft(46.0f);
    const auto xOf = [&](std::size_t age)
    { return plot.getRight() - static_cast<float>(age) / (historyLength - 1) * plot.getWidth(); };
    juce::Path detected, corrected;
    bool open = false;
    for (std::size_t age = 0; age < historyLength; ++age)
    {
        const auto &f = history[(historyHead + historyLength - 1 - age) % historyLength];
        if (!f.voiced)
        {
            open = false;
            continue;
        }
        const float x = xOf(age);
        const float yi = juce::jlimit(plot.getY(), plot.getBottom(), yOf(f.inputMidi));
        const float yo = juce::jlimit(plot.getY(), plot.getBottom(), yOf(f.outputMidi));
        if (!open)
        {
            detected.startNewSubPath(x, yi);
            corrected.startNewSubPath(x, yo);
            open = true;
        }
        else
        {
            detected.lineTo(x, yi);
            corrected.lineTo(x, yo);
        }
    }
    g.setColour(screenMuted.withAlpha(0.85f));
    g.strokePath(detected, juce::PathStrokeType(1.4f));
    g.setColour(cyan.withAlpha(0.95f));
    g.strokePath(corrected, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont(font(12.5f));
    g.setColour(screenMuted);
    g.drawText(utf("Detectada"), juce::Rectangle<float>(plot.getX(), box.getY() + 8.0f, 90.0f, 16.0f),
               juce::Justification::centredLeft);
    g.setColour(cyan);
    g.drawText(utf("Corregida"), juce::Rectangle<float>(plot.getX() + 86.0f, box.getY() + 8.0f, 90.0f, 16.0f),
               juce::Justification::centredLeft);
    g.setColour(screenMuted);
    g.drawText(utf("Últimos 4 s"), juce::Rectangle<float>(plot.getRight() - 120.0f, box.getY() + 8.0f, 120.0f, 16.0f),
               juce::Justification::centredRight);
}

void Editor::drawReadout(juce::Graphics &g) const
{
    const auto box = readoutArea.toFloat();
    g.setColour(style.ink().withAlpha(style.dark ? 0.06f : 0.04f));
    g.fillRoundedRectangle(box, 10.0f);
    g.setColour(style.rim());
    g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
    auto a = box.reduced(18.0f, 16.0f);
    g.setColour(style.muted());
    g.setFont(font(13.0f));
    g.drawText(utf("Nota"), a.removeFromTop(18.0f), juce::Justification::centredLeft);
    g.setColour(style.ink());
    g.setFont(font(46.0f, true));
    g.drawText(shown.voiced ? noteName(shown.note) : utf("—"), a.removeFromTop(58.0f), juce::Justification::centredLeft);
    const double offset = shown.voiced && shown.note >= 0 ? (shown.inputMidi - shown.note) * 100.0 : 0.0;
    g.setColour(style.muted());
    g.setFont(font(13.0f));
    g.drawText(utf("Desvío cantado"), a.removeFromTop(18.0f), juce::Justification::centredLeft);
    g.setColour(style.ink());
    g.setFont(font(20.0f, true));
    g.drawText(shown.voiced ? formatSigned(offset, 0, " cent") : utf("—"), a.removeFromTop(28.0f),
               juce::Justification::centredLeft);
    // Barra de desvío −50 … +50 cent.
    auto bar = a.removeFromTop(16.0f).withTrimmedTop(4.0f);
    g.setColour(style.rim());
    g.fillRoundedRectangle(bar, 4.0f);
    g.setColour(style.ink().withAlpha(0.5f));
    g.fillRect(juce::Rectangle<float>(1.5f, bar.getHeight() + 6.0f).withCentre(bar.getCentre()));
    if (shown.voiced)
    {
        const float x = bar.getCentreX() + static_cast<float>(juce::jlimit(-50.0, 50.0, offset) / 50.0) * bar.getWidth() * 0.5f;
        g.setColour(style.ink());
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, bar.getCentreY()}));
    }
    a.removeFromTop(16.0f);
    g.setColour(style.muted());
    g.setFont(font(13.0f));
    g.drawText(utf("Corrección"), a.removeFromTop(18.0f), juce::Justification::centredLeft);
    g.setColour(style.ink());
    g.setFont(font(17.0f, true));
    const double applied = shown.voiced ? shown.outputMidi - shown.inputMidi : 0.0;
    g.drawText(formatSigned(applied, 2, " st"), a.removeFromTop(26.0f), juce::Justification::centredLeft);
    a.removeFromTop(10.0f);
    g.setColour(style.muted());
    g.setFont(font(13.0f));
    g.drawText(utf("Latencia"), a.removeFromTop(18.0f), juce::Justification::centredLeft);
    g.setColour(style.ink());
    g.setFont(font(17.0f, true));
    const double ms = 1000.0 * processor.wantedLatency() / processor.currentRate();
    g.drawText(juce::String(ms, 1).replaceCharacter('.', ',') + " ms", a.removeFromTop(26.0f),
               juce::Justification::centredLeft);
    if (processor.value(Param::midi) >= 0.5f)
    {
        int count = 0;
        for (int half = 0; half < 2; ++half)
            for (auto bits = processor.heldNotes(half); bits != 0; bits &= bits - 1)
                ++count;
        g.setColour(style.muted());
        g.setFont(font(13.0f));
        g.drawText(count > 0 ? utf("Notas MIDI tocadas: ") + juce::String(count) : utf("Sin notas MIDI: usa la escala"),
                   a.removeFromTop(20.0f), juce::Justification::centredLeft);
    }
}

void Editor::paint(juce::Graphics &g)
{
    g.fillAll(style.paper());
    const float s = static_cast<float>(getWidth()) / baseWidth;
    const auto logo = juce::Rectangle<float>(34.0f * s, 34.0f * s).withCentre({header.toFloat().getX() + 17.0f * s, header.toFloat().getCentreY()});
    stamp(g, logo, style.dark);
    g.setColour(style.ink());
    g.setFont(font(23.0f * s, true));
    const auto titleX = logo.getRight() + 12.0f * s;
    g.drawText(utf("ZUENA Sirena"), juce::Rectangle<float>(titleX, header.toFloat().getY() + 4.0f * s, 260.0f * s, 26.0f * s),
               juce::Justification::centredLeft);
    g.setColour(style.muted());
    g.setFont(font(13.5f * s));
    g.drawText(utf("Afinación vocal"), juce::Rectangle<float>(titleX, header.toFloat().getY() + 29.0f * s, 260.0f * s, 18.0f * s),
               juce::Justification::centredLeft);
    const std::array<const char *, 4> names{{"Tonalidad", "Escala", "Registro", "Modo"}};
    g.setFont(font(13.0f * s));
    for (std::size_t i = 0; i < names.size(); ++i)
        g.drawText(utf(names[i]), selectorLabels[i], juce::Justification::centredLeft);
    drawGraph(g);
    drawReadout(g);
    g.setFont(font(13.5f * s, true));
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        g.setColour(knobs[i].isEnabled() ? style.ink() : style.muted());
        g.drawText(utf(dials[i].name), labels[i], juce::Justification::centred);
    }
}
} // namespace sirena
