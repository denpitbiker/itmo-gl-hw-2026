#include "controls.h"
#include "window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {
QVBoxLayout *lightGroup(QVBoxLayout *parent, const QString &name, bool &enabled)
{
    auto *toggle = new QCheckBox(name);
    toggle->setChecked(enabled);
    auto *group = new QGroupBox;
    group->setAccessibleName(name);
    group->setEnabled(enabled);
    QObject::connect(toggle, &QCheckBox::toggled, group, [&enabled, group](bool on) {
        enabled = on;
        group->setEnabled(on);
    });

    auto *section = new QVBoxLayout;
    section->setSpacing(0);
    section->addSpacing(5);
    section->addWidget(toggle);
    section->addSpacing(5);
    section->addWidget(group);
    parent->addLayout(section);
    return new QVBoxLayout(group);
}

void section(QVBoxLayout *layout, const QString &name)
{
    auto *label = new QLabel(name);
    auto font = label->font();
    font.setBold(true);
    label->setFont(font);
    layout->addWidget(label);
}

QSlider *slider(QVBoxLayout *layout, const QString &name, int &setting, int min, int max,
                int divisor = 1, const QString &suffix = {}, bool showValue = true)
{
    auto *row = new QHBoxLayout;
    auto *label = new QLabel(name);
    row->addWidget(label);
    row->addStretch();
    layout->addLayout(row);
    auto *input = new QSlider(Qt::Horizontal);
    input->setAccessibleName(name);
    input->setRange(min, max);
    input->setValue(setting);
    label->setBuddy(input);
    QObject::connect(input, &QSlider::valueChanged, input, [&setting](int v) { setting = v; });
    if (showValue) {
        auto *value = new QLabel;
        row->addWidget(value);
        const auto updateValue = [value, divisor, suffix](int v) {
            const int digits = divisor == 1000 ? 3 : divisor == 100 ? 2 : 0;
            value->setText(QString::number(double(v) / divisor, 'f', digits) + suffix);
        };
        QObject::connect(input, &QSlider::valueChanged, value, updateValue);
        updateValue(setting);
    }
    layout->addWidget(input);
    return input;
}

QVBoxLayout *addTab(QTabWidget *tabs, const QString &name)
{
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setAlignment(Qt::AlignTop);
    layout->setSpacing(5);
    layout->setContentsMargins(12, 4, 12, 12);
    scroll->setWidget(page);
    tabs->addTab(scroll, name);
    return layout;
}
}

QWidget *makeControls(Window *view)
{
    auto *panel = new QWidget;
    panel->setObjectName("panel");
    panel->setFixedWidth(292);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 16, 16, 14);
    layout->setSpacing(8);
    auto *header = new QHBoxLayout;
    auto *title = new QLabel("Colosseum");
    auto titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);
    header->addWidget(title);
    header->addStretch();
    auto *fps = new QLabel("— FPS");
    header->addWidget(fps);
    QObject::connect(view, &Window::fpsUpdated, fps, [fps](double rate) {
        fps->setText(QString("%1 FPS").arg(qRound(rate)));
    });
    layout->addLayout(header);
    auto &s = view->settings;
    slider(layout, "Morph", s.morph, 0, 100, 1, "%");
    auto *hue = slider(layout, "Colosseum color", s.stoneHue, 0, 359, 1, {}, false);
    hue->setStyleSheet(R"(
        QSlider:horizontal { background: transparent; border: none; min-height: 20px; }
        QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
            stop:0 #bc6666, stop:0.167 #baba65, stop:0.333 #67b981, stop:0.5 #65baba,
            stop:0.667 #7377c2, stop:0.833 #b96cb7, stop:1 #bc6666); }
        QSlider::sub-page:horizontal, QSlider::add-page:horizontal { background: transparent; }
        QSlider::handle:horizontal { width: 12px; margin: -5px 0; border-radius: 7px;
            border: 1px solid palette(window); background: palette(text); }
        QSlider::handle:horizontal:focus { border-color: palette(highlight); }
    )");

    auto *display = new QComboBox;
    display->setAccessibleName("Display");
    display->addItems({"Lit scene with SSAO", "Lit scene without SSAO", "Raw SSAO buffer", "Filtered SSAO buffer"});
    QObject::connect(display, &QComboBox::currentIndexChanged, view, [view](int mode) {
        view->settings.displayMode = mode;
    });
    layout->addWidget(display);
    auto *tabs = new QTabWidget;
    layout->addWidget(tabs, 1);
    auto *light = addTab(tabs, "Lighting");
    auto *sun = lightGroup(light, "Directional light", s.sunEnabled);
    slider(sun, "Intensity", s.sunPower, 0, 200, 100);
    slider(sun, "Azimuth", s.sunAzimuth, -180, 180, 1, "°");
    slider(sun, "Elevation", s.sunElevation, 5, 85, 1, "°");
    auto *spot = lightGroup(light, "Spotlight", s.spotEnabled);
    slider(spot, "Spot intensity", s.spotPower, 0, 600, 100);
    slider(spot, "Spot azimuth", s.spotAzimuth, -180, 180, 1, "°");
    slider(spot, "Cone half-angle", s.spotCone, 7, 55, 1, "°");
    section(light, "Phong material");
    slider(light, "Shininess", s.shininess, 2, 128);
    auto *ao = addTab(tabs, "SSAO");
    section(ao, "Hemisphere sampling");
    slider(ao, "Samples", s.samples, 8, 64);
    slider(ao, "World-space radius", s.radius, 5, 75, 100);
    slider(ao, "Depth bias", s.bias, 1, 40, 1000);
    section(ao, "Bilateral filter");
    slider(ao, "Filter radius", s.filterRadius, 0, 8, 1, " px");
    slider(ao, "Depth sigma", s.filterDepth, 1, 40, 100);

    auto *help = new QLabel("Left-drag to look · WASD to move\nQ / E down / up · Shift to move faster");
    help->setWordWrap(true);
    layout->addWidget(help);
    auto *reset = new QPushButton("Reset camera (R)");
    QObject::connect(reset, &QPushButton::clicked, view, [view] {
        view->resetCamera();
        view->setFocus();
    });
    layout->addWidget(reset);
    return panel;
}
