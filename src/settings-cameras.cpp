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

void camerasPage(Dialog &s)
{
	QDialog &d = s.d;
	QJsonArray &cams = s.cams;

	// ---------- Cameras: list on the left, inline form on the right ----------
	cams = drone->cameraConfigs();
	QList<int> status(cams.size(), 0); // 0 unknown, 1 reachable, 2 unreachable
	int row = cams.isEmpty() ? -1 : std::max(0, drone->current);
	auto *camPage = new QHBoxLayout;
	auto *camSide = new QVBoxLayout, *camList = new QVBoxLayout, *form = new QVBoxLayout;
	auto *formBox = new QWidget;
	auto *name = new QLineEdit, *host = new QLineEdit, *serial = new QLineEdit, *user = new QLineEdit;
	auto *pass = new QLineEdit;
	auto *type = combo(cameraTypes, "Type.", "");
	auto *baud = new QComboBox, *source = new QComboBox;
	auto *port = new QSpinBox, *address = new QSpinBox, *presetN = new QSpinBox;
	auto *test = new QPushButton(T("Settings.Test")), *remove = new QPushButton(T("Settings.RemoveCamera"));
	auto *result = new QLabel;
	auto *lockLive = new Toggle(T("Settings.LockLive"), T("Settings.LockLiveSub"));
	auto *follow = new Toggle(T("Settings.Follow"), T("Settings.FollowSub"));
	QWidget *hostF = field(T("Camera.Host"), host), *portF = field(T("Camera.Port"), port);
	QWidget *serialF = field(T("Camera.Serial"), serial), *baudF = field(T("Camera.Baud"), baud);
	QWidget *addressF = field(T("Camera.Address"), address), *userF = field(T("Camera.User"), user);
	QWidget *passF = field(T("Camera.Pass"), pass);
	pass->setEchoMode(QLineEdit::Password);
	port->setRange(1, 65535);
	address->setRange(1, 7);
	presetN->setRange(1, maxPresets);
	baud->addItems({"9600", "19200", "38400", "115200"});
	source->addItem(T("Settings.NoSource"), "");
	for (const QString &s : sourceNames())
		source->addItem(s, s);
	remove->setProperty("kind", "danger");

	auto *row1 = new QHBoxLayout, *row2 = new QHBoxLayout, *row3 = new QHBoxLayout;
	row1->addWidget(field(T("Camera.Name"), name), 1);
	row1->addWidget(field(T("Camera.Type"), type), 1);
	row2->addWidget(hostF, 2);
	row2->addWidget(portF, 1);
	row2->addWidget(serialF, 2);
	row2->addWidget(baudF, 1);
	row2->addWidget(addressF, 1);
	row2->addWidget(test, 0, Qt::AlignBottom);
	row3->addWidget(userF, 1);
	row3->addWidget(passF, 1);
	row3->setContentsMargins(0, 0, 0, 0);
	auto *authRow = new QWidget;
	authRow->setLayout(row3);
	form->setContentsMargins(16, 14, 16, 14);
	form->setSpacing(10);
	for (QLayout *l : {row1, row2, row3})
		l->setSpacing(10);
	form->addLayout(row1);
	form->addLayout(row2);
	form->addWidget(authRow);
	form->addWidget(result);
	form->addWidget(line());
	auto *row4 = new QHBoxLayout;
	row4->setSpacing(10);
	row4->addWidget(field(T("Camera.Source"), source), 3);
	row4->addWidget(field(T("Camera.Presets"), presetN), 1);
	form->addLayout(row4);
	form->addWidget(lockLive);
	form->addWidget(follow);
	form->addStretch();
	form->addWidget(remove, 0, Qt::AlignLeft);
	formBox->setLayout(form);

	std::function<void()> listCams, loadForm;
	// What a probe depends on; a camera's status only goes stale when this changes
	auto link = [](const QJsonValue &c) { // read as the form shows them, so unset fields compare equal
		QJsonArray a{c["type"], c["port"].toInt(52381), c["baud"].toInt(9600), c["address"].toInt(1)};
		for (const char *key : {"host", "serial", "user", "pass"})
			a << c[key].toString();
		return a;
	};
	auto showResult = [=](int state, const QString &text) {
		result->setVisible(!text.isEmpty());
		result->setText(
			QString("<span style='color:%1'>\u25cf&nbsp; %2</span>").arg(resultColors[state], text));
	};
	listCams = [&] {
		clear(camList);
		for (int i = 0; i < cams.size(); i++) {
			const QJsonObject c = cams[i].toObject();
			const bool isSerial = c["type"] == "visca-serial";
			auto *b = tileButton(46);
			auto *top = tileRow(b), *sub = tileRow(b);
			dot(top, statusDots[status[i]]);
			part(top, c["name"].toString(), "font-weight: 700;", true);
			dot(sub, "transparent");
			QString where = c[isSerial ? "serial" : "host"].toString();
			if (status[i] == 2)
				where = T("Settings.Unreachable");
			part(sub, T("TypeShort." + c["type"].toString()) + " \u00b7 " + where,
			     "color: #9aa1b2; font-size: 12px;", true);
			b->setProperty("kind", "flat");
			setProp(b, "on", i == row);
			QObject::connect(b, &QPushButton::clicked, &d, [&, i] {
				row = i;
				listCams();
				loadForm();
			});
			camList->addWidget(b);
		}
		camList->addStretch();
	};
	loadForm = [&] {
		formBox->setVisible(row >= 0);
		if (row < 0)
			return;
		const QJsonObject c = cams[row].toObject();
		const QString t = c["type"].toString();
		for (QWidget *w : formBox->findChildren<QWidget *>())
			w->blockSignals(true);
		name->setText(c["name"].toString());
		type->setCurrentIndex(std::max(0, (int)cameraTypes.indexOf(t)));
		host->setText(c["host"].toString());
		port->setValue(c["port"].toInt(52381));
		serial->setText(c["serial"].toString());
		baud->setCurrentText(QString::number(c["baud"].toInt(9600)));
		address->setValue(c["address"].toInt(1));
		presetN->setValue(presetCount(c));
		user->setText(c["user"].toString());
		pass->setText(c["pass"].toString());
		source->setCurrentIndex(std::max(0, source->findData(c["source"].toString())));
		lockLive->setChecked(c["lock"].toBool(true));
		follow->setChecked(c["follow"].toBool(true));
		for (QWidget *w : formBox->findChildren<QWidget *>())
			w->blockSignals(false);
		for (QWidget *w : {hostF, portF})
			w->setVisible(t != "visca-serial");
		for (QWidget *w : {serialF, baudF, addressF})
			w->setVisible(t == "visca-serial");
		authRow->setVisible(t == "onvif");
		showResult(0, "");
	};
	auto storeForm = [&] {
		if (row < 0)
			return;
		QJsonObject c = cams[row].toObject();
		c["name"] = name->text();
		c["type"] = type->currentData().toString();
		c["host"] = host->text().trimmed();
		c["port"] = port->value();
		c["serial"] = serial->text().trimmed();
		c["baud"] = baud->currentText().toInt();
		c["address"] = address->value();
		c["presetCount"] = presetN->value();
		c["user"] = user->text();
		c["pass"] = pass->text();
		c["source"] = source->currentData().toString();
		c["lock"] = lockLive->isChecked();
		c["follow"] = follow->isChecked();
		if (link(c) != link(cams[row]))
			status[row] = 0;
		cams[row] = c;
		listCams();
	};
	for (QLineEdit *e : {name, host, serial, user, pass})
		QObject::connect(e, &QLineEdit::textEdited, &d, storeForm);
	for (QComboBox *c : {baud, source})
		QObject::connect(c, &QComboBox::activated, &d, storeForm);
	for (QSpinBox *s : {port, address, presetN})
		QObject::connect(s, &QSpinBox::valueChanged, &d, storeForm);
	for (QCheckBox *c : {(QCheckBox *)lockLive, (QCheckBox *)follow})
		QObject::connect(c, &QCheckBox::clicked, &d, storeForm);
	QObject::connect(type, &QComboBox::activated, &d, [&] {
		const QString t = type->currentData().toString();
		port->setValue(t == "onvif" ? 80 : t == "visca-tcp" ? 5678 : t == "visca-udp-raw" ? 1259 : 52381);
		storeForm();
		loadForm();
	});
	// Probes a camera built from the given config and records the outcome for row i
	auto probe = [&](int i, bool report) {
		const QJsonObject c = cams[i].toObject();
		Camera *cam = c["type"] == "onvif" ? createOnvif(c, &d) : createVisca(c, &d);
		cam->probe([&, cam, c, i, report](bool ok, int ms) {
			cam->deleteLater();
			if (i >= cams.size() || link(cams[i]) != link(c))
				return; // edited or removed while the probe was running
			status[i] = ok ? 1 : 2;
			listCams();
			if (!report || i != row)
				return;
			QString text = T("Settings.Responded").arg(ms);
			if (!ok)
				text = T("Settings.NoResponse");
			else if (c["type"] == "visca-serial")
				text = T("Settings.PortOpened");
			showResult(status[i], text);
		});
	};
	QObject::connect(test, &QPushButton::clicked, &d, [&] {
		showResult(0, T("Settings.Testing"));
		probe(row, true);
	});
	QObject::connect(remove, &QPushButton::clicked, &d, [&] {
		cams.removeAt(row);
		status.removeAt(row);
		row = std::min(row, (int)cams.size() - 1);
		listCams();
		loadForm();
	});
	auto *add = new QPushButton(T("Settings.AddCamera"));
	QObject::connect(add, &QPushButton::clicked, &d, [&] {
		cams << QJsonObject{{"name", T("Camera.Default").arg(cams.size() + 1)},
				    {"type", "visca-udp"},
				    {"port", 52381}};
		status << 0;
		row = (int)cams.size() - 1;
		listCams();
		loadForm();
		name->setFocus();
		name->selectAll();
	});
	camSide->setContentsMargins(10, 10, 10, 10);
	camSide->setSpacing(4);
	camSide->addLayout(camList, 1);
	camSide->addWidget(add);
	auto *camSideBox = new QWidget;
	camSideBox->setLayout(camSide);
	camSideBox->setFixedWidth(210);
	camPage->setContentsMargins(0, 0, 0, 0);
	camPage->setSpacing(0);
	camPage->addWidget(camSideBox);
	camPage->addWidget(line(true));
	camPage->addWidget(formBox, 1);
	s.addPage("Settings.Cameras", camPage);
	listCams();
	loadForm();
	for (int i = 0; i < cams.size(); i++)
		probe(i, false);

	controllerPage(s);
	if (s.ok)
		drone->setCameras(cams);
}
