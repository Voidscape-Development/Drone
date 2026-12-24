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

#include "ui.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <obs-frontend-api.h>
#include <obs.hpp>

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

// Hotkey name -> description
static QMap<QString, QString> hotkeys()
{
	QMap<QString, QString> keys;
	obs_enum_hotkeys(
		[](void *data, obs_hotkey_id, obs_hotkey_t *key) {
			static_cast<QMap<QString, QString> *>(data)->insert(obs_hotkey_get_name(key),
									    obs_hotkey_get_description(key));
			return true;
		},
		&keys);
	return keys;
}

using SceneMoves = QPair<QString, QJsonArray>;
static const char *const resultColors[] = {"#9aa1b2", "#8fe3b1", "#f0b46a"};
static const char *const hatArrows[] = {"\u2191", "\u2192", "\u2193", "\u2190"};
static const char *const statusDots[] = {"#6b7283", "#5fd38d", "#e0a050"};

// Switch with a title and an explanatory second line
struct Toggle : QCheckBox {
	QString sub;
	Toggle(const QString &text, const QString &subText) : QCheckBox(text), sub(subText) { setMinimumHeight(40); }
	bool hitButton(const QPoint &) const override { return true; }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		QFont subFont = font();
		subFont.setPointSizeF(font().pointSizeF() * 0.9);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(isChecked() ? "#4a78f0" : "#3a3f4c"));
		p.drawRoundedRect(0, 10, 36, 20, 10, 10);
		p.setBrush(Qt::white);
		p.drawEllipse(isChecked() ? 18 : 2, 12, 16, 16);
		p.setPen(QColor("#e8eaf0"));
		p.drawText(QRect(48, 0, width() - 48, 20), Qt::AlignVCenter, text());
		p.setPen(QColor("#9aa1b2"));
		p.setFont(subFont);
		p.drawText(QRect(48, 20, width() - 48, 20), Qt::AlignVCenter, sub);
	}
};

// Live axis position, filled from the centre
struct Meter : QWidget {
	double value = 0;
	Meter() { setMinimumSize(70, 14); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const double mid = width() / 2.0, y = height() / 2.0 - 4;
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor("#2e323d"));
		p.drawRoundedRect(QRectF(0, y, width(), 8), 4, 4);
		p.setBrush(QColor("#5b8cff"));
		p.drawRoundedRect(QRectF(mid, y, value * mid, 8).normalized(), 4, 4);
		p.fillRect(QRectF(mid, y - 3, 1, 14), QColor("#6b7283"));
	}
};

static QComboBox *combo(const QStringList &ids, const QString &prefix, const QString &current)
{
	auto *c = new QComboBox;
	for (const QString &id : ids)
		c->addItem(T(prefix + id), id);
	c->setCurrentIndex(std::max(0, (int)ids.indexOf(current)));
	return c;
}

// Labelled form field
static QWidget *field(const QString &text, QWidget *w)
{
	auto *box = new QWidget;
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(6);
	v->addWidget(label(text, "muted"));
	v->addWidget(w);
	w->setFixedHeight(34); // line edits, combos and spin boxes otherwise differ by a few pixels
	return box;
}

static void clear(QLayout *layout)
{
	while (QLayoutItem *item = layout->takeAt(0)) {
		if (item->widget()) {
			item->widget()->hide(); // deletion may be deferred until a nested event loop exits
			item->widget()->deleteLater();
		}
		if (item->layout())
			clear(item->layout());
		delete item;
	}
}

static QWidget *scrolled(QLayout *content)
{
	auto *area = new QScrollArea;
	auto *inner = new QWidget;
	inner->setLayout(content);
	area->setWidget(inner);
	area->setWidgetResizable(true);
	area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	return area;
}

static QString presetLabel(const QJsonObject &cam, int n)
{
	const QString name = cam["presets"][n - 1].toString();
	return T("Settings.PresetN").arg(n) + (name.isEmpty() ? "" : " \u00b7 " + name);
}

// The dialog is built by a chain of functions: each page builds itself and calls the next, and the
// last one runs the dialog, so every page's locals stay alive while it is open. Each page stores its
// own settings once the chain returns. (A single function for all of it crashes MSVC with C1001.)
struct Dialog {
	QDialog d;
	QHBoxLayout *tabs = new QHBoxLayout;
	QStackedWidget *pages = new QStackedWidget;
	QButtonGroup *group = new QButtonGroup(&d);
	QJsonArray cams;
	QStringList scenes;
	std::function<void()> buildCards;
	bool ok = false;
	Dialog(QWidget *parent) : d(parent) {}
	void addPage(const char *title, QLayout *content)
	{
		auto *tab = new QPushButton(T(title));
		auto *page = new QWidget;
		tab->setProperty("kind", "tab");
		tab->setCheckable(true);
		tab->setChecked(!pages->count());
		page->setLayout(content);
		group->addButton(tab, pages->count());
		tabs->addWidget(tab);
		pages->addWidget(page);
	}
};

static void scenesPage(Dialog &s)
{
	QDialog &d = s.d;
	const QJsonArray &cams = s.cams;
	const QStringList &scenes = s.scenes;
	std::function<void()> &buildCards = s.buildCards;
	QButtonGroup *group = s.group;

	// ---------- Scene presets: one card per scene, one row per camera move ----------
	QList<SceneMoves> moves;
	for (const QJsonValue &v : std::as_const(drone->scenePresets)) {
		auto it = std::find_if(moves.begin(), moves.end(),
				       [&](const SceneMoves &m) { return m.first == v["scene"].toString(); });
		if (it == moves.end())
			it = moves.insert(moves.end(), SceneMoves(v["scene"].toString(), QJsonArray()));
		it->second << v;
	}
	OBSSourceAutoRelease program = obs_frontend_get_current_scene();
	OBSSourceAutoRelease preview = obs_frontend_get_current_preview_scene();
	const QString programName = program ? obs_source_get_name(program) : "";
	const QString previewName = preview ? obs_source_get_name(preview) : "";
	auto *scenePage = new QVBoxLayout, *sceneCards = new QVBoxLayout;
	auto *sceneTop = new QHBoxLayout;
	auto *sceneNote = new QLabel(T("Settings.SceneHint"));
	auto *addScene = new QPushButton(T("Settings.AddScene"));
	sceneNote->setWordWrap(true);
	sceneNote->setStyleSheet("color: #b4bbcb;");
	addScene->setMinimumHeight(36);
	sceneTop->setSpacing(12);
	sceneTop->addWidget(sceneNote, 1);
	sceneTop->addWidget(addScene);
	std::function<void()> buildScenes = [&] {
		clear(sceneCards);
		auto later = [&] {
			QTimer::singleShot(0, &d, buildScenes);
		};
		for (int s = 0; s < moves.size(); s++) {
			auto *card = frame("card");
			auto *v = new QVBoxLayout(card);
			auto *head = new QHBoxLayout;
			auto *addMove = new QPushButton(T("Settings.AddMove"));
			const QString scene = moves[s].first;
			v->setContentsMargins(12, 10, 12, 10);
			v->setSpacing(6);
			addMove->setStyleSheet("min-height: 28px; font-size: 12px;");
			head->setSpacing(10);
			head->addWidget(label(QString("<b style='font-size:14px'>%1</b>").arg(scene.toHtmlEscaped())));
			if (scene == programName)
				head->addWidget(
					label(QString("<span style='color:#ff9a94; font-size:11px; font-weight:600'>"
						      "%1</span>")
						      .arg(T("Settings.OnProgram"))));
			else if (scene == previewName)
				head->addWidget(
					label(QString("<span style='color:#8fe3b1; font-size:11px; font-weight:600'>"
						      "%1</span>")
						      .arg(T("Settings.InPreview"))));
			head->addStretch();
			head->addWidget(addMove);
			v->addLayout(head);
			QObject::connect(addMove, &QPushButton::clicked, &d, [&, s, later] {
				moves[s].second
					<< QJsonObject{{"camera", cams.at(0)["name"].toString()}, {"preset", 1}};
				later();
			});
			for (int r = 0; r < moves[s].second.size(); r++) {
				const QJsonObject m = moves[s].second[r].toObject();
				auto *line = new QHBoxLayout;
				auto *camera = new QComboBox, *preset = new QComboBox;
				auto *arrow = new QLabel;
				auto *del =
					iconButton(icons::cross, "flat", T("Settings.RemoveMove"), 28, 12, "#9aa1b2");
				QJsonObject camCfg;
				for (const QJsonValue &c : std::as_const(cams)) {
					camera->addItem(c["name"].toString());
					if (c["name"] == m["camera"])
						camCfg = c.toObject();
				}
				camera->setCurrentText(m["camera"].toString());
				for (int n = 1; n <= std::max(presetCount(camCfg), m["preset"].toInt()); n++)
					preset->addItem(presetLabel(camCfg, n), n);
				preset->setCurrentIndex(std::max(0, preset->findData(m["preset"].toInt(1))));
				arrow->setPixmap(svgIcon(icons::arrow, "#9aa1b2", 16).pixmap(16, 16));
				QObject::connect(camera, &QComboBox::activated, &d, [&, s, r, camera, later] {
					QJsonObject o = moves[s].second[r].toObject();
					o["camera"] = camera->currentText();
					moves[s].second[r] = o;
					later(); // preset names depend on the camera
				});
				QObject::connect(preset, &QComboBox::activated, &d, [&, s, r, preset] {
					QJsonObject o = moves[s].second[r].toObject();
					o["preset"] = preset->currentData().toInt();
					moves[s].second[r] = o;
				});
				QObject::connect(del, &QPushButton::clicked, &d, [&, s, r, later] {
					moves[s].second.removeAt(r);
					if (moves[s].second.isEmpty())
						moves.removeAt(s);
					later();
				});
				line->setSpacing(8);
				line->addWidget(camera, 1);
				line->addWidget(arrow);
				line->addWidget(preset, 1);
				line->addWidget(del);
				v->addLayout(line);
			}
			sceneCards->addWidget(card);
		}
		sceneCards->addStretch();
	};
	QObject::connect(addScene, &QPushButton::clicked, &d, [&] {
		QMenu menu(&d);
		for (const QString &s : scenes)
			if (std::none_of(moves.begin(), moves.end(), [&](const SceneMoves &m) { return m.first == s; }))
				menu.addAction(s);
		QAction *picked = cams.isEmpty() || menu.isEmpty() ? nullptr
								   : menu.exec(addScene->mapToGlobal(QPoint(0, 36)));
		if (!picked)
			return;
		QJsonObject move;
		move["camera"] = cams.at(0)["name"].toString();
		move["preset"] = 1;
		moves.append(SceneMoves(picked->text(), QJsonArray{move}));
		buildScenes();
	});
	QObject::connect(group, &QButtonGroup::idClicked, &d, [&](int id) {
		if (id == 1)
			buildCards(); // camera names may have changed on the first tab
		if (id == 2)
			buildScenes();
	});
	buildScenes();
	sceneCards->setContentsMargins(0, 0, 6, 0);
	sceneCards->setSpacing(10);
	scenePage->setContentsMargins(20, 16, 14, 12);
	scenePage->setSpacing(10);
	scenePage->addLayout(sceneTop);
	scenePage->addWidget(scrolled(sceneCards), 1);
	scenePage->addWidget(label(
		QString("<span style='color:#ff5a52'>\u25cf</span>&nbsp; %1").arg(T("Settings.SceneNote")), "muted"));
	s.addPage("Settings.Scenes", scenePage);

	// ---------- Footer ----------
	auto *root = new QVBoxLayout(&d);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);
	auto *footer = new QHBoxLayout;
	auto *cancel = new QPushButton(T("Dock.Cancel")), *save = new QPushButton(T("Settings.Save"));
	cancel->setStyleSheet("min-height: 36px; padding: 0 16px;");
	save->setProperty("kind", "primary");
	save->setDefault(true);
	footer->setContentsMargins(20, 12, 20, 12);
	footer->setSpacing(8);
	footer->addStretch();
	footer->addWidget(cancel);
	footer->addWidget(save);
	QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
	QObject::connect(save, &QPushButton::clicked, &d, &QDialog::accept);
	s.tabs->addStretch();
	root->addLayout(s.tabs);
	root->addWidget(line());
	root->addWidget(s.pages, 1);
	root->addWidget(line());
	root->addLayout(footer);

	s.ok = d.exec() == QDialog::Accepted;
	if (!s.ok)
		return;
	QJsonArray sceneOut;
	for (const auto &m : std::as_const(moves))
		for (const QJsonValue &v : m.second)
			sceneOut << QJsonObject{{"scene", m.first}, {"camera", v["camera"]}, {"preset", v["preset"]}};
	drone->scenePresets = sceneOut;
}

static void controllerPage(Dialog &s)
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
	devRow->setSpacing(12);
	devRow->addWidget(field(T("Settings.Controller"), device), 2);
	devRow->addWidget(field(T("Settings.Deadzone"), deadzone), 1);

	QList<Meter *> meters;
	QList<QComboBox *> axisFunc;
	QList<QCheckBox *> axisInvert;
	axisGrid->setVerticalSpacing(10);
	axisGrid->setHorizontalSpacing(12);
	axisGrid->setColumnStretch(1, 1);
	for (int i = 0; i < std::max({joy->axes(), (int)axisCfg.size(), 6}); i++) {
		const QJsonObject a = axisCfg[i].toObject();
		meters << new Meter;
		axisFunc << combo(axisFuncs, "Axis.", a["func"].toString());
		axisInvert << new QCheckBox(T("Settings.Invert"));
		axisInvert[i]->setChecked(a["invert"].toBool());
		axisGrid->addWidget(label(T("Settings.Axis").arg(i + 1), "muted"), i, 0);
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
	ctlLeft->setContentsMargins(20, 18, 20, 18);
	ctlLeft->setSpacing(14);
	ctlLeft->addLayout(devRow);
	ctlLeft->addWidget(label(T("Settings.Axes"), "caps"));
	ctlLeft->addLayout(axisGrid);
	ctlLeft->addStretch();
	ctlLeft->addWidget(axisHint);

	// Each button owns an ordered list of actions
	const QJsonArray btnCfg = ctl["buttons"].toArray();
	QList<QJsonArray> btns;
	for (int i = 0; i < std::max({joy->buttons(), (int)btnCfg.size(), 12}); i++)
		btns << actionsOf(btnCfg[i]);
	QList<QFrame *> cardFrames;
	int hot = -1;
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
		for (int b = 0; b < btns.size(); b++) {
			auto *card = frame("card");
			auto *grid = new QGridLayout(card);
			grid->setContentsMargins(6, 5, 6, 5);
			grid->setHorizontalSpacing(8);
			grid->setVerticalSpacing(4);
			grid->setColumnStretch(1, 1);
			grid->setColumnStretch(2, 1);
			if (btns[b].isEmpty())
				btns[b] << QJsonObject{{"type", "none"}};
			const int count = (int)btns[b].size();
			for (int r = 0; r < count; r++) {
				const QJsonObject a = btns[b][r].toObject();
				auto *lead = label(r           ? QString::number(r + 1)
						   : b < plain ? QString::number(b + 1)
							       : QString::fromUtf8(hatArrows[(b - plain) % 4]),
						   r ? "muted" : "badge");
				auto *action = combo(actionIds, "Action.", a["type"].toString());
				auto *target = new QComboBox;
				const bool last = r == count - 1;
				auto *edit = iconButton(last ? icons::plus : icons::cross, last ? "" : "flat",
							T(last ? "Settings.AddAction" : "Settings.RemoveAction"), 28,
							12, last ? "#e8eaf0" : "#9aa1b2");
				lead->setFixedSize(28, 28);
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
		pressed->setText(
			QString("<span style='color:#9db8ff'>%1</span>").arg(T("Settings.Pressed").arg(i + 1)));
		if (auto *area = cardFrames[i]->parentWidget()->parentWidget()->parentWidget())
			static_cast<QScrollArea *>(area)->ensureWidgetVisible(cardFrames[i]);
	};
	auto *btnHeader = new QHBoxLayout;
	btnHeader->addWidget(label(T("Settings.Buttons"), "caps"));
	btnHeader->addStretch();
	btnHeader->addWidget(pressed);
	cards->setContentsMargins(0, 0, 6, 0);
	cards->setSpacing(5);
	ctlRight->setContentsMargins(16, 16, 10, 16);
	ctlRight->setSpacing(10);
	ctlRight->addLayout(btnHeader);
	ctlRight->addWidget(scrolled(cards), 1);
	auto *ctlLeftBox = new QWidget;
	ctlLeftBox->setLayout(ctlLeft);
	ctlLeftBox->setFixedWidth(400);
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
		for (const QJsonValue &a : list)
			if (a["type"] != "none")
				kept << a;
		btnOut << kept;
	}
	drone->controller = {{"device", device->currentData().toString()},
			     {"deadzone", deadzone->value()},
			     {"axes", axisOut},
			     {"buttons", btnOut}};
}

static void camerasPage(Dialog &s)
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
	form->setContentsMargins(20, 18, 20, 18);
	form->setSpacing(14);
	for (QLayout *l : {row1, row2, row3})
		l->setSpacing(12);
	form->addLayout(row1);
	form->addLayout(row2);
	form->addWidget(authRow);
	form->addWidget(result);
	form->addWidget(line());
	auto *row4 = new QHBoxLayout;
	row4->setSpacing(12);
	row4->addWidget(field(T("Camera.Source"), source), 3);
	row4->addWidget(field(T("Camera.Presets"), presetN), 1);
	form->addLayout(row4);
	form->addWidget(lockLive);
	form->addWidget(follow);
	form->addStretch();
	form->addWidget(remove, 0, Qt::AlignLeft);
	formBox->setLayout(form);

	std::function<void()> listCams, loadForm;
	auto showResult = [=](int state, const QString &text) {
		result->setVisible(!text.isEmpty());
		result->setText(text.isEmpty() ? ""
					       : QString("<span style='color:%1'>\u25cf&nbsp; %2</span>")
							 .arg(resultColors[state], text));
	};
	listCams = [&] {
		clear(camList);
		for (int i = 0; i < cams.size(); i++) {
			const QJsonObject c = cams[i].toObject();
			const bool isSerial = c["type"] == "visca-serial";
			auto *b = tileButton(52);
			auto *top = tileRow(b), *sub = tileRow(b);
			dot(top, statusDots[status[i]]);
			part(top, c["name"].toString(), "font-weight: 700;", true);
			dot(sub, "transparent");
			part(sub,
			     T("TypeShort." + c["type"].toString()) + " \u00b7 " +
				     (status[i] == 2 ? T("Settings.Unreachable")
						     : (isSerial ? c["serial"] : c["host"]).toString()),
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
		for (auto &[key, value] : std::initializer_list<std::pair<const char *, QJsonValue>>{
			     {"name", name->text()},
			     {"type", type->currentData().toString()},
			     {"host", host->text().trimmed()},
			     {"port", port->value()},
			     {"serial", serial->text().trimmed()},
			     {"baud", baud->currentText().toInt()},
			     {"address", address->value()},
			     {"presetCount", presetN->value()},
			     {"user", user->text()},
			     {"pass", pass->text()},
			     {"source", source->currentData().toString()},
			     {"lock", lockLive->isChecked()},
			     {"follow", follow->isChecked()}})
			c[key] = value;
		cams[row] = c;
		status[row] = 0;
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
			if (i >= cams.size() || cams[i].toObject() != c)
				return; // edited or removed while the probe was running
			status[i] = ok ? 1 : 2;
			listCams();
			if (report && i == row)
				showResult(status[i], !ok                           ? T("Settings.NoResponse")
						      : c["type"] == "visca-serial" ? T("Settings.PortOpened")
										    : T("Settings.Responded").arg(ms));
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
	add->setMinimumHeight(40);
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
	camSide->setContentsMargins(14, 14, 14, 14);
	camSide->setSpacing(4);
	camSide->addLayout(camList, 1);
	camSide->addWidget(add);
	auto *camSideBox = new QWidget;
	camSideBox->setLayout(camSide);
	camSideBox->setFixedWidth(250);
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

void showSettings(QWidget *parent)
{
	Dialog s(parent);
	s.d.setObjectName("droneRoot");
	s.d.setStyleSheet(styleSheet());
	s.d.setWindowTitle(T("Settings.Title"));
	s.d.resize(840, 620);
	s.tabs->setContentsMargins(20, 14, 20, 0);
	s.tabs->setSpacing(4);
	s.tabs->addWidget(label(T("Settings.Title"), "title"));
	s.tabs->addSpacing(20);
	QObject::connect(s.group, &QButtonGroup::idClicked, s.pages, &QStackedWidget::setCurrentIndex);
	camerasPage(s);
	if (s.ok)
		drone->save();
}
