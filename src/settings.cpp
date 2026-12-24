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
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <obs-frontend-api.h>

static QStringList sourceNames()
{
	QStringList names;
	obs_enum_sources(
		[](void *data, obs_source_t *s) {
			if (obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO)
				static_cast<QStringList *>(data)->append(obs_source_get_name(s));
			return true;
		},
		&names);
	return names;
}

static QStringList sceneNames()
{
	QStringList names;
	char **list = obs_frontend_get_scene_names();
	for (char **p = list; p && *p; p++)
		names << *p;
	bfree(list);
	return names;
}

static QStringList hotkeyNames()
{
	QStringList names;
	obs_enum_hotkeys(
		[](void *data, obs_hotkey_id, obs_hotkey_t *key) {
			static_cast<QStringList *>(data)->append(obs_hotkey_get_name(key));
			return true;
		},
		&names);
	names.sort();
	return names;
}

// Combo box whose item data holds the stable ids and whose labels are translated
static QComboBox *idCombo(const QStringList &ids, const QString &prefix, const QString &current)
{
	auto *c = new QComboBox;
	for (const QString &id : ids)
		c->addItem(T(prefix + id), id);
	c->setCurrentIndex(std::max(0, (int)ids.indexOf(current)));
	return c;
}

static QComboBox *textCombo(const QStringList &items, const QString &current)
{
	auto *c = new QComboBox;
	c->addItems(items);
	c->setCurrentText(current);
	return c;
}

static QDialogButtonBox *okCancel(QDialog *d)
{
	auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	QObject::connect(box, &QDialogButtonBox::accepted, d, &QDialog::accept);
	QObject::connect(box, &QDialogButtonBox::rejected, d, &QDialog::reject);
	return box;
}

static bool editCamera(QJsonObject &c, QWidget *parent)
{
	QDialog d(parent);
	d.setWindowTitle(T("Camera.Title"));
	auto *form = new QFormLayout(&d);
	auto *name = new QLineEdit(c["name"].toString());
	auto *type = idCombo(cameraTypes, "Type.", c["type"].toString());
	auto *host = new QLineEdit(c["host"].toString());
	auto *port = new QSpinBox;
	port->setRange(1, 65535);
	port->setValue(c["port"].toInt(52381));
	auto *serial = new QLineEdit(c["serial"].toString());
	auto *baud = textCombo({"9600", "19200", "38400", "115200"}, QString::number(c["baud"].toInt(9600)));
	auto *address = new QSpinBox;
	address->setRange(1, 7);
	address->setValue(c["address"].toInt(1));
	auto *user = new QLineEdit(c["user"].toString());
	auto *pass = new QLineEdit(c["pass"].toString());
	pass->setEchoMode(QLineEdit::Password);
	auto *source = textCombo(QStringList("") + sourceNames(), c["source"].toString());
	form->addRow(T("Camera.Name"), name);
	form->addRow(T("Camera.Type"), type);
	form->addRow(T("Camera.Host"), host);
	form->addRow(T("Camera.Port"), port);
	form->addRow(T("Camera.Serial"), serial);
	form->addRow(T("Camera.Baud"), baud);
	form->addRow(T("Camera.Address"), address);
	form->addRow(T("Camera.User"), user);
	form->addRow(T("Camera.Pass"), pass);
	form->addRow(T("Camera.Source"), source);
	form->addRow(okCancel(&d));

	auto update = [&] {
		const QString t = type->currentData().toString();
		for (QWidget *w : {(QWidget *)host, (QWidget *)port})
			form->setRowVisible(w, t != "visca-serial");
		for (QWidget *w : {(QWidget *)serial, (QWidget *)baud, (QWidget *)address})
			form->setRowVisible(w, t == "visca-serial");
		for (QWidget *w : {user, pass})
			form->setRowVisible(w, t == "onvif");
	};
	QObject::connect(type, &QComboBox::activated, &d, [&] {
		const QString t = type->currentData().toString();
		port->setValue(t == "onvif" ? 80 : t == "visca-tcp" ? 5678 : t == "visca-udp-raw" ? 1259 : 52381);
		update();
	});
	update();
	if (d.exec() != QDialog::Accepted)
		return false;
	for (auto &[key, value] :
	     std::initializer_list<std::pair<const char *, QJsonValue>>{{"name", name->text()},
									{"type", type->currentData().toString()},
									{"host", host->text().trimmed()},
									{"port", port->value()},
									{"serial", serial->text().trimmed()},
									{"baud", baud->currentText().toInt()},
									{"address", address->value()},
									{"user", user->text()},
									{"pass", pass->text()},
									{"source", source->currentText()}})
		c[key] = value;
	return true;
}

static QPushButton *button(const char *text, QLayout *layout, QObject *ctx, std::function<void()> fn)
{
	auto *b = new QPushButton(T(text));
	QObject::connect(b, &QPushButton::clicked, ctx, fn);
	layout->addWidget(b);
	return b;
}

static QTableWidget *table(const QStringList &headers)
{
	auto *t = new QTableWidget(0, (int)headers.size());
	t->setHorizontalHeaderLabels(headers);
	t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	t->setSelectionBehavior(QAbstractItemView::SelectRows);
	return t;
}

template<typename W> static W *cell(QTableWidget *t, int row, int col)
{
	return static_cast<W *>(t->cellWidget(row, col));
}

void showSettings(QWidget *parent)
{
	QDialog d(parent);
	d.setWindowTitle(T("Settings.Title"));
	d.resize(640, 520);
	auto *root = new QVBoxLayout(&d);
	auto *tabs = new QTabWidget;
	root->addWidget(tabs);
	root->addWidget(okCancel(&d));

	// --- Cameras ---
	QJsonArray cams = drone->cameraConfigs();
	auto *camPage = new QWidget;
	auto *camLayout = new QVBoxLayout(camPage);
	auto *camList = new QListWidget;
	auto *camButtons = new QHBoxLayout;
	auto *lockLive = new QCheckBox(T("Settings.LockLive"));
	auto *autoSelect = new QCheckBox(T("Settings.AutoSelect"));
	lockLive->setChecked(drone->lockLive);
	autoSelect->setChecked(drone->autoSelect);
	auto listCams = [&] {
		camList->clear();
		for (const QJsonValue &c : std::as_const(cams))
			camList->addItem(
				QString("%1 (%2)").arg(c["name"].toString(), T("Type." + c["type"].toString())));
	};
	auto edit = [&](int row) {
		QJsonObject c =
			row < 0 ? QJsonObject{{"name", T("Camera.Default").arg(cams.size() + 1)}, {"type", "visca-udp"}}
				: cams[row].toObject();
		if (!editCamera(c, &d))
			return;
		if (row < 0)
			cams << c;
		else
			cams[row] = c;
		listCams();
	};
	button("Settings.Add", camButtons, &d, [&] { edit(-1); });
	button("Settings.Edit", camButtons, &d, [&] {
		if (camList->currentRow() >= 0)
			edit(camList->currentRow());
	});
	button("Settings.Remove", camButtons, &d, [&] {
		if (camList->currentRow() >= 0)
			cams.removeAt(camList->currentRow());
		listCams();
	});
	QObject::connect(camList, &QListWidget::itemDoubleClicked, &d, [&] { edit(camList->currentRow()); });
	listCams();
	camLayout->addWidget(camList);
	camLayout->addLayout(camButtons);
	camLayout->addWidget(lockLive);
	camLayout->addWidget(autoSelect);
	tabs->addTab(camPage, T("Settings.Cameras"));

	// --- Controller ---
	const QJsonObject ctl = drone->controller;
	const QJsonArray axisCfg = ctl["axes"].toArray(), btnCfg = ctl["buttons"].toArray();
	Joystick *joy = drone->joystick;
	auto *ctlPage = new QWidget;
	auto *ctlLayout = new QVBoxLayout(ctlPage);
	auto *ctlForm = new QFormLayout;
	auto *device = textCombo(QStringList("") + joy->devices(), ctl["device"].toString());
	device->setItemText(0, T("Settings.AnyController"));
	auto *deadzone = new QDoubleSpinBox;
	deadzone->setRange(0, 0.9);
	deadzone->setSingleStep(0.05);
	deadzone->setValue(ctl["deadzone"].toDouble(0.15));
	ctlForm->addRow(T("Settings.Controller"), device);
	ctlForm->addRow(T("Settings.Deadzone"), deadzone);
	ctlLayout->addLayout(ctlForm);

	auto *axes = table({T("Settings.Function"), T("Settings.Invert")});
	axes->setRowCount(std::max({joy->axes(), (int)axisCfg.size(), 4}));
	axes->setMaximumHeight(170);
	for (int i = 0; i < axes->rowCount(); i++) {
		const QJsonObject a = axisCfg[i].toObject();
		auto *invert = new QCheckBox;
		invert->setChecked(a["invert"].toBool());
		axes->setVerticalHeaderItem(i, new QTableWidgetItem(T("Settings.Axis").arg(i + 1)));
		axes->setCellWidget(i, 0, idCombo(axisFuncs, "Axis.", a["func"].toString()));
		axes->setCellWidget(i, 1, invert);
	}
	ctlLayout->addWidget(axes);

	const QStringList scenes = sceneNames(), keys = hotkeyNames(), hat = {"↑", "→", "↓", "←"};
	auto *buttons = table({T("Settings.Action"), T("Settings.Number"), T("Settings.Target")});
	buttons->setRowCount(std::max({joy->buttons(), (int)btnCfg.size(), 16}));
	for (int i = 0; i < buttons->rowCount(); i++) {
		const QJsonObject a = btnCfg[i].toObject();
		const int plain = joy->buttons() ? joy->plainButtons() : buttons->rowCount(), h = i - plain;
		auto *type = idCombo(actionIds, "Action.", a["type"].toString());
		auto *num = new QSpinBox;
		num->setRange(0, 127);
		num->setValue(a["num"].toInt(1));
		auto *text = new QComboBox;
		text->setEditable(true);
		auto fill = [=] { // offer scene or hotkey names depending on the chosen action
			const QString t = type->currentData().toString(), keep = text->currentText();
			text->clear();
			text->addItems(t == "scene" ? scenes : t == "obs_hotkey" ? keys : QStringList());
			text->setCurrentText(keep);
			text->setEnabled(t == "scene" || t == "obs_hotkey");
			num->setEnabled(t == "preset_recall" || t == "preset_save" || t == "camera_select");
		};
		QObject::connect(type, &QComboBox::activated, &d, fill);
		text->setCurrentText(a["text"].toString());
		fill();
		buttons->setVerticalHeaderItem(
			i, new QTableWidgetItem(h < 0 ? T("Settings.Button").arg(i + 1)
						      : T("Settings.Hat").arg(h / 4 + 1).arg(hat[h % 4])));
		buttons->setCellWidget(i, 0, type);
		buttons->setCellWidget(i, 1, num);
		buttons->setCellWidget(i, 2, text);
	}
	ctlLayout->addWidget(new QLabel(T("Settings.ButtonHint")));
	ctlLayout->addWidget(buttons);
	joy->onButton = [=](int i) {
		buttons->selectRow(i);
	}; // highlight the pressed button's row
	tabs->addTab(ctlPage, T("Settings.ControllerTab"));

	// --- Scene presets ---
	auto *scenePage = new QWidget;
	auto *sceneLayout = new QVBoxLayout(scenePage);
	auto *sceneButtons = new QHBoxLayout;
	auto *sceneTable = table({T("Settings.Scene"), T("Settings.Camera"), T("Settings.Preset")});
	auto addScene = [&](const QJsonObject &o) {
		QStringList names;
		for (const QJsonValue &c : std::as_const(cams))
			names << c["name"].toString();
		const int row = sceneTable->rowCount();
		auto *preset = new QSpinBox;
		preset->setRange(0, 127);
		preset->setValue(o["preset"].toInt(1));
		sceneTable->insertRow(row);
		sceneTable->setCellWidget(row, 0, textCombo(scenes, o["scene"].toString()));
		sceneTable->setCellWidget(row, 1, textCombo(names, o["camera"].toString()));
		sceneTable->setCellWidget(row, 2, preset);
	};
	for (const QJsonValue &v : std::as_const(drone->scenePresets))
		addScene(v.toObject());
	button("Settings.Add", sceneButtons, &d, [&] { addScene({}); });
	button("Settings.Remove", sceneButtons, &d, [&] { sceneTable->removeRow(sceneTable->currentRow()); });
	sceneLayout->addWidget(new QLabel(T("Settings.SceneHint")));
	sceneLayout->addWidget(sceneTable);
	sceneLayout->addLayout(sceneButtons);
	tabs->addTab(scenePage, T("Settings.Scenes"));

	const bool ok = d.exec() == QDialog::Accepted;
	joy->onButton = nullptr;
	if (!ok)
		return;

	QJsonArray axisOut, btnOut, sceneOut;
	for (int i = 0; i < axes->rowCount(); i++)
		axisOut << QJsonObject{{"func", cell<QComboBox>(axes, i, 0)->currentData().toString()},
				       {"invert", cell<QCheckBox>(axes, i, 1)->isChecked()}};
	for (int i = 0; i < buttons->rowCount(); i++)
		btnOut << QJsonObject{{"type", cell<QComboBox>(buttons, i, 0)->currentData().toString()},
				      {"num", cell<QSpinBox>(buttons, i, 1)->value()},
				      {"text", cell<QComboBox>(buttons, i, 2)->currentText()}};
	for (int i = 0; i < sceneTable->rowCount(); i++)
		sceneOut << QJsonObject{{"scene", cell<QComboBox>(sceneTable, i, 0)->currentText()},
					{"camera", cell<QComboBox>(sceneTable, i, 1)->currentText()},
					{"preset", cell<QSpinBox>(sceneTable, i, 2)->value()}};
	drone->controller = {{"device", device->currentIndex() ? device->currentText() : ""},
			     {"deadzone", deadzone->value()},
			     {"axes", axisOut},
			     {"buttons", btnOut}};
	drone->scenePresets = sceneOut;
	drone->lockLive = lockLive->isChecked();
	drone->autoSelect = autoSelect->isChecked();
	drone->setCameras(cams);
	drone->save();
}
