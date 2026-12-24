/*
Drone - PTZ camera control for OBS Studio
Copyright (C) 2026 Voidscape Development

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "drone.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QPushButton>
#include <QSlider>

static const int presetCount = 12;

QWidget *createDock(QWidget *parent)
{
	auto *dock = new QWidget(parent);
	auto *root = new QVBoxLayout(dock);

	auto *cams = new QComboBox;
	auto *live = new QLabel(T("Dock.Live"));
	live->setStyleSheet("color: white; background: #c0392b; padding: 2px 6px; font-weight: bold;");
	auto *unlock = new QPushButton(T("Dock.Unlock"));
	unlock->setCheckable(true);
	auto *gear = new QPushButton(T("Dock.Settings"));
	auto *top = new QHBoxLayout;
	top->addWidget(cams, 1);
	top->addWidget(live);
	top->addWidget(unlock);
	top->addWidget(gear);
	root->addLayout(top);

	// Controls that are disabled while the selected camera is live and locked
	auto *motion = new QWidget;
	auto *grid = new QGridLayout(motion);
	grid->setContentsMargins(0, 0, 0, 0);
	auto hold = [=](const QString &text, int row, int col, std::function<void(double)> fn) {
		auto *b = new QPushButton(text);
		QObject::connect(b, &QPushButton::pressed, drone, [=] { fn(1); });
		QObject::connect(b, &QPushButton::released, drone, [=] { fn(0); });
		grid->addWidget(b, row, col);
	};
	const char *arrows[] = {"↖", "↑", "↗", "←", "⌂", "→", "↙", "↓", "↘"};
	for (int i = 0; i < 9; i++) {
		const int dx = i % 3 - 1, dy = 1 - i / 3;
		if (i != 4) {
			hold(arrows[i], i / 3, i % 3,
			     [=](double on) { drone->move(on * dx * drone->speed, on * dy * drone->speed); });
			continue;
		}
		auto *home = new QPushButton(arrows[i]);
		QObject::connect(home, &QPushButton::clicked, drone, [] { drone->run({{"type", "home"}}, true); });
		grid->addWidget(home, 1, 1);
	}
	hold(T("Dock.ZoomIn"), 0, 3, [](double on) { drone->zoom(on * drone->zoomSpeed); });
	hold(T("Dock.ZoomOut"), 0, 4, [](double on) { drone->zoom(-on * drone->zoomSpeed); });
	hold(T("Dock.FocusFar"), 1, 3, [](double on) { drone->focus(on * drone->zoomSpeed); });
	hold(T("Dock.FocusNear"), 1, 4, [](double on) { drone->focus(-on * drone->zoomSpeed); });
	auto *af = new QCheckBox(T("Dock.AutoFocus"));
	auto *onePush = new QPushButton(T("Dock.OnePush"));
	grid->addWidget(af, 2, 3);
	grid->addWidget(onePush, 2, 4);
	root->addWidget(motion);

	auto *speeds = new QFormLayout;
	auto slider = [&](const char *label, double Drone::*value) {
		auto *s = new QSlider(Qt::Horizontal);
		s->setRange(1, 100);
		QObject::connect(s, &QSlider::valueChanged, drone, [=](int v) { drone->*value = v / 100.0; });
		speeds->addRow(T(label), s);
		return s;
	};
	auto *speed = slider("Dock.Speed", &Drone::speed), *zoomSpeed = slider("Dock.ZoomSpeed", &Drone::zoomSpeed);
	root->addLayout(speeds);

	auto *presets = new QGridLayout;
	auto *store = new QPushButton(T("Dock.SavePreset"));
	store->setCheckable(true);
	QList<QPushButton *> presetButtons;
	for (int i = 0; i < presetCount; i++) {
		auto *b = new QPushButton;
		b->setContextMenuPolicy(Qt::CustomContextMenu);
		QObject::connect(b, &QPushButton::clicked, drone, [=] {
			drone->preset(i + 1, store->isChecked());
			store->setChecked(false);
		});
		QObject::connect(b, &QPushButton::customContextMenuRequested, drone, [=] { // rename
			Camera *c = drone->cam();
			bool ok = c;
			const QString name = ok ? QInputDialog::getText(dock, T("Dock.RenamePreset"),
									T("Dock.PresetName"), QLineEdit::Normal,
									b->text(), &ok)
						: "";
			if (!ok)
				return;
			QJsonArray names = c->cfg["presets"].toArray();
			while (names.size() <= i)
				names << "";
			names[i] = name;
			c->cfg["presets"] = names;
			drone->save();
			emit drone->changed();
		});
		presets->addWidget(b, i / 4, i % 4);
		presetButtons << b;
	}
	presets->addWidget(store, presetCount / 4, 0, 1, 4);
	root->addLayout(presets);
	root->addStretch();

	QObject::connect(cams, &QComboBox::activated, drone, [](int i) { drone->select(i); });
	QObject::connect(unlock, &QPushButton::toggled, drone, [](bool on) {
		drone->unlocked = on;
		emit drone->changed();
	});
	QObject::connect(gear, &QPushButton::clicked, dock, [=] { showSettings(dock); });
	QObject::connect(af, &QCheckBox::clicked, drone, [] { drone->run({{"type", "af_toggle"}}, true); });
	QObject::connect(onePush, &QPushButton::clicked, drone, [] { drone->run({{"type", "one_push"}}, true); });

	auto refresh = [=] {
		const QSignalBlocker b1(cams), b2(unlock), b3(speed), b4(zoomSpeed);
		Camera *c = drone->cam();
		cams->clear();
		for (Camera *cam : drone->cameras)
			cams->addItem(cam->name());
		cams->setCurrentIndex(drone->current);
		const bool isLive = drone->lockLive && drone->live(c);
		live->setVisible(isLive);
		unlock->setVisible(isLive);
		unlock->setChecked(drone->unlocked);
		motion->setEnabled(c && !drone->locked(c));
		af->setChecked(c && c->af);
		speed->setValue(qRound(drone->speed * 100));
		zoomSpeed->setValue(qRound(drone->zoomSpeed * 100));
		for (int i = 0; i < presetCount; i++) {
			const QString name = c ? c->cfg.value("presets")[i].toString() : "";
			presetButtons[i]->setText(name.isEmpty() ? QString::number(i + 1) : name);
			presetButtons[i]->setEnabled(c);
		}
	};
	QObject::connect(drone, &Drone::changed, dock, refresh);
	refresh();
	return dock;
}
