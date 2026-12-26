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

#include "settings.hpp"
#include <QTimer>

void controllerPage(Dialog &s)
{
	QDialog &d = s.d;
	const QJsonArray &cams = s.cams;
	QStringList &scenes = s.scenes;
	std::function<void()> &buildCards = s.buildCards;

	// ---------- Controller: axes on the left, button action lists on the right ----------
	const QJsonObject ctl = drone->controller;
	const QJsonArray axisCfg = ctl["axes"].toArray();
	Joystick *joy = drone->joystick;
	scenes = sceneNames();
	const QMap<QString, QString> keys = hotkeys();
	auto *ctlPage = new QHBoxLayout, *devRow = new QHBoxLayout;
	auto *ctlLeft = new QVBoxLayout, *ctlRight = new QVBoxLayout, *cards = new QVBoxLayout;
	auto *axisGrid = new QGridLayout;
	auto *device = new QComboBox;
	auto *deadzone = new QDoubleSpinBox;
	auto *pressed = label("", "muted");
	device->addItem(T("Settings.AnyController"), "");
	for (const QString &n : joy->devices())
		device->addItem(n == joy->name() ? T("Settings.Connected").arg(n) : n, n);
	if (device->findData(ctl["device"].toString()) < 0)
		device->addItem(ctl["device"].toString(), ctl["device"].toString());
	device->setCurrentIndex(device->findData(ctl["device"].toString()));
	deadzone->setRange(0, 0.9);
	deadzone->setSingleStep(0.05);
	deadzone->setValue(ctl["deadzone"].toDouble(0.15));
	devRow->setSpacing(10);
	devRow->addWidget(field(T("Settings.Controller"), device), 2);
	devRow->addWidget(field(T("Settings.Deadzone"), deadzone), 1);

	QList<Meter *> meters;
	QList<QComboBox *> axisFunc;
	QList<QCheckBox *> axisInvert;
	axisGrid->setContentsMargins(0, 0, 6, 0);
	axisGrid->setVerticalSpacing(6);
	axisGrid->setHorizontalSpacing(10);
	axisGrid->setColumnStretch(1, 1);
	for (int i = 0; i < std::max({joy->axes(), (int)axisCfg.size(), 6}); i++) {
		const QJsonObject a = axisCfg[i].toObject();
		meters << new Meter;
		axisFunc << combo(axisFuncs, "Axis.", a["func"].toString());
		axisInvert << new QCheckBox(T("Settings.Invert"));
		axisInvert[i]->setChecked(a["invert"].toBool());
		const QString name = joy->axisNames.value(i);
		axisGrid->addWidget(label(name.isEmpty() ? T("Settings.Axis").arg(i + 1) : name, "muted"), i, 0);
		axisGrid->addWidget(meters[i], i, 1);
		axisGrid->addWidget(axisFunc[i], i, 2);
		axisGrid->addWidget(axisInvert[i], i, 3);
	}
	QTimer meterTimer;
	QObject::connect(&meterTimer, &QTimer::timeout, &d, [&] {
		for (int i = 0; i < meters.size(); i++) {
			meters[i]->value = joy->axis(i);
			meters[i]->update();
		}
	});
	meterTimer.start(33);
	auto *axisHint = label(T("Settings.AxisHint"), "muted");
	axisHint->setWordWrap(true);
	axisGrid->setRowStretch(axisGrid->rowCount(), 1);
	ctlLeft->setContentsMargins(16, 14, 10, 12);
	ctlLeft->setSpacing(10);
	ctlLeft->addLayout(devRow);
	ctlLeft->addWidget(label(T("Settings.Axes"), "caps"));
	ctlLeft->addWidget(scrolled(axisGrid), 1); // flight sticks have more axes than fit
	ctlLeft->addWidget(axisHint);
	devRow->setContentsMargins(0, 0, 6, 0);

	// Each button owns an ordered list of actions
	const QJsonArray btnCfg = ctl["buttons"].toArray();
	QList<QJsonArray> btns;
	for (int i = 0; i < std::max({joy->buttons(), (int)btnCfg.size(), 12}); i++)
		btns << actionsOf(btnCfg[i]);
	QList<QFrame *> cardFrames;
	int hot = -1;
	// The controller's own name for a button (A, LB, Start), else its number or hat direction
	auto buttonName = [&](int b, int plain) {
		const QString name = joy->buttonNames.value(b);
		return !name.isEmpty() ? name
		       : b < plain     ? QString::number(b + 1)
				       : QString::fromUtf8(hatArrows[(b - plain) % 4]);
	};
	auto fillTarget = [&](QComboBox *target, const QJsonObject &a) {
		const QString t = a["type"].toString();
		target->clear();
		if (t == "preset_recall" || t == "preset_save")
			for (int n = 1; n <= maxPresets; n++) // applies to whichever camera is selected
				target->addItem(presetLabel(drone->cam() ? drone->cam()->cfg : QJsonObject(), n), n);
		else if (t == "camera_select")
			for (int n = 1; n <= cams.size(); n++)
				target->addItem(cams.at(n - 1)["name"].toString(), n);
		else if (t == "scene")
			for (const QString &s : scenes)
				target->addItem(T("Settings.SceneTarget").arg(s), s);
		else if (t == "obs_hotkey")
			for (auto k = keys.begin(); k != keys.end(); ++k)
				target->addItem(k.value().isEmpty() ? k.key() : k.value(), k.key());
		target->setEnabled(target->count());
		if (!target->count())
			target->addItem(T("Settings.NoTarget"));
		const QVariant want = t == "scene" || t == "obs_hotkey" ? QVariant(a["text"].toString())
									: QVariant(a["num"].toInt(1));
		target->setCurrentIndex(std::max(0, target->findData(want)));
	};
	buildCards = [&] {
		clear(cards);
		cardFrames.clear();
		const int plain = joy->buttons() ? joy->plainButtons() : (int)btns.size();
		const int leadWidth = joy->buttonNames.join("").isEmpty() ? 24 : 44; // room for "Start"
		for (int b = 0; b < btns.size(); b++) {
			auto *card = frame("card");
			auto *grid = new QGridLayout(card);
			grid->setContentsMargins(5, 4, 5, 4);
			grid->setHorizontalSpacing(6);
			grid->setVerticalSpacing(4);
			grid->setColumnStretch(1, 1);
			grid->setColumnStretch(2, 1);
			if (btns[b].isEmpty())
				btns[b] << QJsonObject{{"type", "none"}};
			const int count = (int)btns[b].size();
			for (int r = 0; r < count; r++) {
				const QJsonObject a = btns[b][r].toObject();
				auto *lead =
					label(r ? QString::number(r + 1) : buttonName(b, plain), r ? "muted" : "badge");
				auto *action = fluid(combo(actionIds, "Action.", a["type"].toString()));
				auto *target = fluid(new QComboBox);
				const bool last = r == count - 1;
				auto *edit = iconButton(last ? icons::plus : icons::cross, last ? "" : "flat",
							T(last ? "Settings.AddAction" : "Settings.RemoveAction"), 24,
							12, last ? "#e8eaf0" : "#9aa1b2");
				lead->setFixedSize(leadWidth, 24);
				lead->setAlignment(Qt::AlignCenter);
				fillTarget(target, a);
				auto write = [&, b, r, action, target] {
					const QVariant v = target->currentData();
					btns[b][r] = QJsonObject{
						{"type", action->currentData().toString()},
						{"num", v.typeId() == QMetaType::Int ? v.toInt() : 1},
						{"text", v.typeId() == QMetaType::QString ? v.toString() : ""}};
				};
				QObject::connect(action, &QComboBox::activated, &d, [&, b, r, action, target, write] {
					btns[b][r] = QJsonObject{{"type", action->currentData().toString()}};
					fillTarget(target, btns[b][r].toObject());
					write();
				});
				QObject::connect(target, &QComboBox::activated, &d, write);
				QObject::connect(edit, &QPushButton::clicked, &d, [&, b, r, last] {
					if (last)
						btns[b] << QJsonObject{{"type", "none"}};
					else
						btns[b].removeAt(r);
					QTimer::singleShot(0, &d, buildCards); // rebuild after this click returns
				});
				grid->addWidget(lead, r, 0);
				grid->addWidget(action, r, 1);
				grid->addWidget(target, r, 2);
				grid->addWidget(edit, r, 3);
			}
			setProp(card, "on", b == hot);
			cards->addWidget(card);
			cardFrames << card;
		}
		cards->addStretch();
	};
	buildCards();
	joy->onButton = [&](int i) { // highlight the pressed button's card
		if (i >= cardFrames.size())
			return;
		for (int b = 0; b < cardFrames.size(); b++) {
			setProp(cardFrames[b], "on", b == i);
			setProp(cardFrames[b]->findChild<QLabel *>(), "on", b == i);
		}
		hot = i;
		pressed->setText(QString("<span style='color:#9db8ff'>%1</span>")
					 .arg(T("Settings.Pressed").arg(buttonName(i, joy->plainButtons()))));
		if (auto *area = cardFrames[i]->parentWidget()->parentWidget()->parentWidget())
			static_cast<QScrollArea *>(area)->ensureWidgetVisible(cardFrames[i]);
	};
	auto *btnHeader = new QHBoxLayout;
	btnHeader->addWidget(label(T("Settings.Buttons"), "caps"));
	btnHeader->addStretch();
	btnHeader->addWidget(pressed);
	cards->setContentsMargins(0, 0, 6, 0);
	cards->setSpacing(4);
	ctlRight->setContentsMargins(12, 14, 8, 12);
	ctlRight->setSpacing(8);
	ctlRight->addLayout(btnHeader);
	ctlRight->addWidget(scrolled(cards), 1);
	auto *ctlLeftBox = new QWidget;
	ctlLeftBox->setLayout(ctlLeft);
	ctlLeftBox->setFixedWidth(340);
	ctlPage->setContentsMargins(0, 0, 0, 0);
	ctlPage->setSpacing(0);
	ctlPage->addWidget(ctlLeftBox);
	ctlPage->addWidget(line(true));
	ctlPage->addLayout(ctlRight, 1);
	s.addPage("Settings.ControllerTab", ctlPage);

	scenesPage(s);
	joy->onButton = nullptr;
	if (!s.ok)
		return;
	QJsonArray axisOut, btnOut;
	for (int i = 0; i < axisFunc.size(); i++)
		axisOut << QJsonObject{{"func", axisFunc[i]->currentData().toString()},
				       {"invert", axisInvert[i]->isChecked()}};
	for (const QJsonArray &list : std::as_const(btns)) {
		QJsonArray kept;
		for (const QJsonValue a : list)
			if (a["type"] != "none")
				kept << a;
		btnOut << kept;
	}
	drone->controller = {{"device", device->currentData().toString()},
			     {"deadzone", deadzone->value()},
			     {"axes", axisOut},
			     {"buttons", btnOut}};
	drone->joystick->configure(drone->controller);
}
