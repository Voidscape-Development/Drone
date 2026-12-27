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
#include <QGraphicsOpacityEffect>
#include <QInputDialog>
#include <QPainter>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <memory>
#include <QSvgRenderer>

QIcon svgIcon(const QString &path, const QString &color, int size, double stroke)
{
	QSvgRenderer svg(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%1' "
				 "stroke-width='%2' stroke-linecap='round' stroke-linejoin='round'>%3</svg>")
				 .arg(color)
				 .arg(stroke)
				 .arg(path)
				 .toUtf8());
	QPixmap pm(size * 2, size * 2);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	svg.render(&p);
	pm.setDevicePixelRatio(2);
	return QIcon(pm);
}

QString styleSheet()
{
	return R"(
#droneRoot, #droneRoot QWidget { background: #1b1d24; }
#droneRoot, #droneRoot QScrollArea { border: none; }
/* OBS themes give buttons and inputs margins and a fixed height, which clips anything taller. Qt reads
   a height of -1 as "not set". */
#droneRoot QPushButton, #droneRoot QComboBox, #droneRoot QAbstractSpinBox, #droneRoot QLineEdit,
	#droneRoot QCheckBox { margin: 0; height: -1px; max-height: 9999px; }
#droneRoot QCheckBox { color: #b4bbcb; }
#droneRoot QLabel { color: #e8eaf0; background: transparent; border: none; }
#droneRoot QLabel[kind="muted"] { color: #9aa1b2; font-size: 12px; }
#droneRoot QLabel[kind="caps"] { color: #9aa1b2; font-size: 11px; font-weight: 600; }
#droneRoot QLabel[kind="title"] { font-size: 15px; font-weight: 700; }
#droneRoot QLabel[kind="pill"] { color: #b4bbcb; background: #262932; border-radius: 11px; padding: 3px 10px; font-size: 12px; }
#droneRoot QLabel[kind="badge"] { background: #2e323d; border-radius: 12px; font-weight: 700; font-size: 12px; }
#droneRoot QLabel[kind="badge"][on="true"] { background: #5b8cff; color: #10131c; }
#droneRoot QPushButton { background: #2e323d; color: #e8eaf0; border: none; border-radius: 8px; padding: 0 12px;
	min-height: 28px; font-weight: 600; }
#droneRoot QPushButton:hover { background: #3a3f4c; }
#droneRoot QPushButton:pressed { background: #5b8cff; color: white; }
#droneRoot QPushButton:disabled { color: #6b7283; }
#droneRoot QPushButton[kind="tile"] { background: #262932; border: 1.5px solid transparent; border-radius: 10px;
	padding: 0; min-height: 0; text-align: left; }
#droneRoot QPushButton[kind="tile"]:hover { background: #2e323d; }
#droneRoot QPushButton[kind="tile"][on="true"] { background: #2b3350; border: 1.5px solid #5b8cff; }
#droneRoot QPushButton[kind="tile"][save="true"] { background: #33291f; border: 1.5px solid #e0a050; }
#droneRoot QPushButton[kind="flat"] { background: transparent; }
#droneRoot QPushButton[kind="flat"]:hover { background: #3a3f4c; }
#droneRoot QPushButton[kind="flat"][on="false"] { border: 1.5px solid transparent; }
#droneRoot QPushButton[kind="flat"][on="true"] { background: #2b3350; border: 1.5px solid #5b8cff; }
#droneRoot QPushButton[kind="pick"] { background: #262932; border: 1px solid #3a3f4c; border-radius: 8px; padding: 0;
	min-height: 0; }
#droneRoot QPushButton[kind="pick"]:hover { background: #2e323d; }
#droneRoot QMenu { background: #262932; color: #e8eaf0; border: 1px solid #3a3f4c; border-radius: 8px; padding: 4px; }
#droneRoot QMenu::item { background: transparent; padding: 5px 24px 5px 12px; border-radius: 6px; }
#droneRoot QMenu::item:selected { background: #2b3350; }
#droneRoot QListWidget { background: #20232b; color: #e8eaf0; border: none; border-radius: 10px; padding: 4px;
	outline: none; }
#droneRoot QListWidget::item { padding: 5px 8px; border: 1.5px solid transparent; border-radius: 6px; }
#droneRoot QListWidget::item:hover { background: #2e323d; }
#droneRoot QListWidget::item:selected { background: #2b3350; border: 1.5px solid #5b8cff; color: #e8eaf0; }
#droneRoot QListWidget::item:disabled { background: transparent; color: #9aa1b2; font-size: 11px; font-weight: 600; }
#droneRoot QPushButton[kind="toggle"] { border-radius: 10px; padding: 0; min-height: 0; }
#droneRoot QPushButton[kind="toggle"][on="true"] { background: #2b3350; }
#droneRoot QPushButton[kind="rocker"] { background: transparent; border-radius: 0; padding: 0; min-height: 50px; }
#droneRoot QPushButton[kind="rocker"]:hover { background: #3a3f4c; }
#droneRoot QPushButton[kind="rocker"]:pressed, #droneRoot QPushButton[kind="dir"]:pressed { background: #5b8cff; }
#droneRoot QPushButton[kind="dir"] { background: transparent; border-radius: 18px; padding: 0; min-height: 0; }
#droneRoot QPushButton[kind="dir"]:hover { background: #3a3f4c; }
#droneRoot QPushButton[kind="home"] { background: #1b1d24; border: 1px solid #3a3f4c; border-radius: 23px; padding: 0; }
#droneRoot QPushButton[kind="home"]:hover { background: #262932; }
#droneRoot QPushButton[kind="primary"] { background: #4a78f0; color: white; padding: 0 20px; min-height: 30px; }
#droneRoot QPushButton[kind="primary"]:hover { background: #5b8cff; }
#droneRoot QPushButton[kind="danger"] { background: transparent; color: #ff9a94; border: 1px solid #5b2a2a; }
#droneRoot QPushButton[kind="warn"] { background: #b9742a; }
#droneRoot QPushButton[kind="unlock"] { background: #c9443c; }
#droneRoot QPushButton[kind="relock"] { background: #5b2a2a; }
#droneRoot QPushButton[kind="tab"] { background: transparent; border-radius: 0; border-bottom: 2px solid transparent;
	color: #9aa1b2; min-height: 34px; padding: 0 14px; }
#droneRoot QPushButton[kind="tab"]:checked { color: #e8eaf0; border-bottom: 2px solid #5b8cff; }
#droneRoot QFrame[kind="panel"] { background: #22252d; border-radius: 14px; }
#droneRoot QFrame[kind="card"] { background: #20232b; border: 1.5px solid transparent; border-radius: 10px; }
#droneRoot QFrame[kind="card"][on="true"] { background: #2b3350; border: 1.5px solid #5b8cff; }
#droneRoot QFrame[kind="rocker"] { background: #2e323d; border-radius: 20px; }
#droneRoot QFrame[kind="pad"] { background: #2e323d; border: 1px solid #3a3f4c; border-radius: 76px; }
#droneRoot QFrame[kind="lock"] { background: #3a1f22; border-radius: 10px; }
#droneRoot QFrame[kind="lock"] QLabel { color: #ffd9d6; }
#droneRoot QFrame[kind="line"] { background: #2e323d; }
#droneRoot QLineEdit, #droneRoot QComboBox, #droneRoot QSpinBox, #droneRoot QDoubleSpinBox { background: #262932;
	color: #e8eaf0; border: 1px solid #3a3f4c; border-radius: 8px; padding: 0 8px; min-height: 26px; max-height: 26px; }
#droneRoot QComboBox:disabled { color: #9aa1b2; }
#droneRoot QComboBox::drop-down { border: none; width: 22px; }
/* The steppers are laid out here in full: a theme's own sizes for them end up clipped by the rounded border */
#droneRoot QAbstractSpinBox { padding-right: 24px; }
#droneRoot QAbstractSpinBox::up-button, #droneRoot QAbstractSpinBox::down-button { subcontrol-origin: border;
	width: 20px; height: 13px; margin: 0 1px; border: none; border-left: 1px solid #3a3f4c; border-radius: 0;
	background: transparent; }
#droneRoot QAbstractSpinBox::up-button { subcontrol-position: top right; margin-top: 1px; border-top-right-radius: 7px; }
#droneRoot QAbstractSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 1px;
	border-bottom-right-radius: 7px; }
#droneRoot QAbstractSpinBox::up-button:hover, #droneRoot QAbstractSpinBox::down-button:hover { background: #3a3f4c; }
#droneRoot QAbstractSpinBox::up-arrow, #droneRoot QAbstractSpinBox::down-arrow { width: 8px; height: 8px; margin: 0;
	padding: 0; }
#droneRoot QAbstractSpinBox::up-arrow { image: url(:/drone/up.svg); }
#droneRoot QAbstractSpinBox::down-arrow { image: url(:/drone/down.svg); }
#droneRoot QSlider { background: transparent; min-height: 20px; }
#droneRoot QSlider::groove:horizontal { height: 6px; background: #2e323d; border-radius: 3px; }
#droneRoot QSlider::sub-page:horizontal { background: #5b8cff; border-radius: 3px; }
#droneRoot QSlider::handle:horizontal { width: 16px; margin: -5px 0; border-radius: 8px; background: #5b8cff; }
)";
}

QWidget *createDock(QWidget *parent)
{
	auto *scroll = new QScrollArea(parent);
	scroll->setObjectName("droneRoot");
	scroll->setStyleSheet(styleSheet());
	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setMinimumWidth(300);
	auto *dock = new QWidget;
	scroll->setWidget(dock);
	auto *root = new QVBoxLayout(dock);
	root->setContentsMargins(12, 12, 12, 12);
	root->setSpacing(10);

	// Header: title, controller status, settings
	auto *header = new QHBoxLayout;
	auto *pad = new QLabel;
	auto *gear = iconButton(icons::settings, "flat", T("Dock.Settings"), 30);
	header->setSpacing(10);
	header->addWidget(label("Drone", "title"));
	header->addWidget(pad);
	header->addStretch();
	header->addWidget(gear);
	root->addLayout(header);

	auto *tiles = new QGridLayout;
	tiles->setSpacing(6);
	root->addLayout(tiles);

	// Live lock banner
	auto *lock = frame("lock");
	auto *lockRow = new QHBoxLayout(lock);
	auto *lockIcon = new QLabel, *lockText = new QLabel;
	auto *unlock = new QPushButton;
	lockIcon->setPixmap(svgIcon(icons::lock, "#ff7a72", 16).pixmap(16, 16));
	lockRow->setContentsMargins(12, 8, 8, 8);
	lockRow->addWidget(lockIcon);
	lockRow->addWidget(lockText, 1);
	lockRow->addWidget(unlock);
	root->addWidget(lock);

	// Zoom rocker, pan/tilt pad, focus rocker
	auto *motion = frame("panel");
	auto *fade = new QGraphicsOpacityEffect(motion);
	motion->setGraphicsEffect(fade);
	auto *motionRow = new QHBoxLayout(motion);
	motionRow->setContentsMargins(12, 10, 12, 10);
	auto hold = [](QPushButton *b, std::function<void(double)> fn) {
		QObject::connect(b, &QPushButton::pressed, drone, [=] { fn(1); });
		QObject::connect(b, &QPushButton::released, drone, [=] { fn(0); });
		return b;
	};
	auto rocker = [&](const QString &up, const QString &down, const QString &caption, bool big,
			  std::function<void(double)> fn) {
		auto *col = new QVBoxLayout;
		auto *box = frame("rocker");
		auto *v = new QVBoxLayout(box);
		v->setContentsMargins(0, 0, 0, 0);
		v->setSpacing(0);
		box->setFixedWidth(40);
		for (int sign : {1, -1}) {
			auto *b = hold(new QPushButton(sign > 0 ? up : down), [=](double on) { fn(on * sign); });
			b->setProperty("kind", "rocker");
			b->setStyleSheet(QString("font-size: %1px;").arg(big ? 18 : 12));
			v->addWidget(b);
			if (sign > 0)
				v->addWidget(line());
		}
		col->setSpacing(6);
		col->addStretch();
		col->addWidget(box, 0, Qt::AlignHCenter);
		col->addWidget(label(caption, "caps"), 0, Qt::AlignHCenter);
		col->addStretch();
		motionRow->addLayout(col);
	};
	rocker("+", "\u2212", T("Dock.Zoom"), true, [](double v) { drone->zoom(v * drone->zoomSpeed); });
	motionRow->addStretch();
	auto *ring = frame("pad");
	ring->setFixedSize(152, 152);
	struct Dir {
		const char *icon;
		int x, y, dx, dy;
	};
	for (const Dir &d :
	     {Dir{icons::up, 58, 4, 0, 1}, Dir{icons::down, 58, 112, 0, -1}, Dir{icons::left, 4, 58, -1, 0},
	      Dir{icons::right, 112, 58, 1, 0}, Dir{icons::upLeft, 20, 20, -1, 1}, Dir{icons::upRight, 96, 20, 1, 1},
	      Dir{icons::downLeft, 20, 96, -1, -1}, Dir{icons::downRight, 96, 96, 1, -1}}) {
		const bool diagonal = d.dx && d.dy;
		auto *b = hold(new QPushButton(ring),
			       [=](double on) { drone->move(on * d.dx * drone->speed, on * d.dy * drone->speed); });
		b->setProperty("kind", "dir");
		b->setIcon(svgIcon(d.icon, diagonal ? "#8d94a6" : "#c9cfdd", diagonal ? 12 : 18, diagonal ? 3 : 2.5));
		b->setIconSize(diagonal ? QSize(12, 12) : QSize(18, 18));
		b->setGeometry(d.x, d.y, 36, 36);
	}
	auto *home = iconButton(icons::home, "home", T("Action.home"), 46, 18);
	home->setParent(ring);
	home->move(53, 53);
	QObject::connect(home, &QPushButton::clicked, drone, [] { drone->run({{"type", "home"}}, true); });
	motionRow->addWidget(ring);
	motionRow->addStretch();
	rocker(T("Dock.Far"), T("Dock.Near"), T("Dock.Focus"), false,
	       [](double v) { drone->focus(v * drone->zoomSpeed); });
	root->addWidget(motion);

	// Focus buttons
	auto *focusRow = new QHBoxLayout;
	auto *af = tileButton(36), *onePush = new QPushButton(T("Dock.OnePush"));
	for (QPushButton *b : {af, onePush}) {
		b->setProperty("kind", "toggle");
		b->setStyleSheet("QPushButton { min-height: 36px; max-height: 36px; }");
		focusRow->addWidget(b, 1);
	}
	auto *afRow = tileRow(af);
	afRow->addStretch();
	auto *afDot = dot(afRow, ""), *afText = part(afRow, "", "font-weight: 600;");
	afRow->addStretch();
	focusRow->setSpacing(6);
	root->addLayout(focusRow);

	// Speed sliders
	auto *speeds = frame("panel");
	auto *speedGrid = new QGridLayout(speeds);
	speedGrid->setContentsMargins(12, 8, 12, 8);
	speedGrid->setSpacing(8);
	auto slider = [&](int row, const char *text, double Drone::*value) {
		auto *s = new QSlider(Qt::Horizontal);
		auto *pct = new QLabel;
		s->setRange(1, 100);
		pct->setMinimumWidth(36);
		pct->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		auto show = [=](int v) {
			pct->setText(QString("%1%").arg(v));
		};
		QObject::connect(s, &QSlider::valueChanged, drone, [=](int v) { drone->*value = v / 100.0; });
		QObject::connect(s, &QSlider::valueChanged, pct, show);
		QObject::connect(s, &QSlider::rangeChanged, pct, [=] { show(s->value()); });
		speedGrid->addWidget(label(T(text), "muted"), row, 0);
		speedGrid->addWidget(s, row, 1);
		speedGrid->addWidget(pct, row, 2);
		return s;
	};
	auto *speed = slider(0, "Dock.Speed", &Drone::speed),
	     *zoomSpeed = slider(1, "Dock.ZoomSpeed", &Drone::zoomSpeed);
	root->addWidget(speeds);

	// Presets
	auto *presetHeader = new QHBoxLayout;
	auto *store = new QPushButton;
	auto *presets = new QGridLayout;
	auto *hint = label("", "muted");
	store->setCheckable(true);
	presetHeader->addWidget(label(T("Dock.Presets"), "caps"));
	presetHeader->addStretch();
	presetHeader->addWidget(store);
	presets->setSpacing(6);
	QList<QPushButton *> presetButtons;
	QList<QLabel *> presetNum, presetName;
	auto setName = [](Camera *c, int i, const QString &name) {
		QJsonArray names = c->cfg["presets"].toArray();
		while (names.size() <= i)
			names << "";
		names[i] = name;
		c->cfg["presets"] = names;
		drone->save();
	};
	for (int i = 0; i < maxPresets; i++) {
		auto *b = tileButton(38);
		auto *row = tileRow(b);
		presetNum << part(row, QString::number(i + 1), "");
		presetName << part(row, "", "", true);
		b->setContextMenuPolicy(Qt::CustomContextMenu);
		QObject::connect(b, &QPushButton::clicked, drone, [=] {
			Camera *c = drone->cam();
			if (store->isChecked() && c && c->cfg.value("presets")[i].toString().isEmpty())
				setName(c, i, T("Dock.PresetDefault").arg(i + 1)); // a saved slot is no longer "Empty"
			drone->preset(i + 1, store->isChecked());
			store->setChecked(false);
		});
		QObject::connect(b, &QPushButton::customContextMenuRequested, drone, [=] { // rename
			Camera *c = drone->cam();
			bool ok = c;
			const QString name = ok ? QInputDialog::getText(dock, T("Dock.RenamePreset"),
									T("Dock.PresetName"), QLineEdit::Normal,
									c->cfg.value("presets")[i].toString(), &ok)
						: "";
			if (!ok)
				return;
			setName(c, i, name);
			emit drone->changed();
		});
		presets->addWidget(b, i / 3, i % 3);
		presetButtons << b;
	}
	root->addLayout(presetHeader);
	root->addLayout(presets);
	root->addWidget(hint);
	root->addStretch();

	QObject::connect(unlock, &QPushButton::clicked, drone, [] {
		drone->unlocked = !drone->unlocked;
		emit drone->changed();
	});
	QObject::connect(gear, &QPushButton::clicked, dock, [=] { showSettings(dock); });
	QObject::connect(af, &QPushButton::clicked, drone, [] { drone->run({{"type", "af_toggle"}}, true); });
	QObject::connect(onePush, &QPushButton::clicked, drone, [] { drone->run({{"type", "one_push"}}, true); });

	auto tilesShown = std::make_shared<QString>();
	auto clearLayout = [](QLayout *l) {
		while (QLayoutItem *item = l->takeAt(0)) {
			delete item->widget();
			delete item;
		}
	};
	auto refresh = [=] {
		Camera *c = drone->cam();
		const bool live = c && c->cfg["lock"].toBool(true) && drone->live(c), locked = drone->locked(c);
		const bool saving = store->isChecked();
		const QString joy = drone->joystick->name();
		pad->setProperty("kind", "pill");
		pad->setText(QString("<span style='color:%1'>\u25cf</span>&nbsp; %2")
				     .arg(joy.isEmpty() ? "#6b7283" : "#5fd38d",
					  joy.isEmpty() ? T("Dock.NoController") : joy.toHtmlEscaped()));

		// One tile per camera: tally line above the name. Rebuilt only when what they show changes.
		static const char *tallyColor[][2] = {{"#6b7283", "#9aa1b2"},
						      {"#5fd38d", "#8fe3b1"},
						      {"#ff5a52", "#ff9a94"}};
		QList<int> tally;
		QString shown = QString::number(drone->current);
		for (Camera *each : drone->cameras) {
			tally << drone->tally(each);
			shown += QString("\n%1%2").arg(tally.last()).arg(each->name());
		}
		if (std::exchange(*tilesShown, shown) != shown)
			clearLayout(tiles);
		for (int i = tiles->count(); i < drone->cameras.size(); i++) {
			const int t = tally[i];
			auto *tile = tileButton(46);
			auto *top = tileRow(tile);
			dot(top, tallyColor[t][0]);
			part(top, T(QString("Dock.Tally%1").arg(t)),
			     QString("font-size: 11px; font-weight: 600; color: %1;").arg(tallyColor[t][1]), true);
			part(tileRow(tile), drone->cameras[i]->name(), "font-weight: 700;", true);
			setProp(tile, "on", i == drone->current);
			QObject::connect(tile, &QPushButton::clicked, drone, [i] { drone->select(i); });
			tiles->addWidget(tile, i / 3, i % 3);
			tiles->setColumnStretch(i % 3, 1);
		}

		lock->setVisible(live);
		lockText->setText(
			QString("<b>%1</b> %2")
				.arg(T("Dock.OnProgram"), T(drone->unlocked ? "Dock.Unlocked" : "Dock.Locked")));
		unlock->setText(T(drone->unlocked ? "Dock.Lock" : "Dock.Unlock"));
		setProp(unlock, "kind", drone->unlocked ? "relock" : "unlock");
		motion->setEnabled(c && !locked);
		fade->setOpacity(c && !locked ? 1 : 0.4);

		setStyle(afDot, dotStyle(c && c->af ? "#5b8cff" : "#6b7283"));
		afText->setText(T(c && c->af ? "Dock.AfOn" : "Dock.AfOff"));
		setProp(af, "on", c && c->af);
		speed->setValue(qRound(drone->speed * 100));
		zoomSpeed->setValue(qRound(drone->zoomSpeed * 100));

		store->setText(T(saving ? "Dock.Cancel" : "Dock.SavePreset"));
		setProp(store, "kind", saving ? "warn" : "");
		hint->setText(T(saving ? "Dock.SaveHint" : "Dock.PresetHint"));
		for (int i = 0; i < maxPresets; i++) {
			presetButtons[i]->setVisible(i < (c ? presetCount(c->cfg) : 9));
			const QString name = c ? c->cfg.value("presets")[i].toString() : "";
			const bool on = c && c->lastPreset == i + 1;
			setStyle(presetNum[i], QString("font-size: 11px; font-weight: 700; color: %1;")
						       .arg(on ? "#9db8ff" : "#9aa1b2"));
			setStyle(presetName[i], name.isEmpty() ? "color: #9aa1b2;" : "");
			presetName[i]->setText(name.isEmpty() ? T("Dock.Empty") : name);
			setProp(presetButtons[i], "on", on);
			setProp(presetButtons[i], "save", saving && !on);
			presetButtons[i]->setEnabled(c);
		}
	};
	QObject::connect(store, &QPushButton::toggled, dock, refresh);
	// Several changes in one event (a multi-action button, a scene switch) update the dock once
	auto pending = std::make_shared<bool>(false);
	QObject::connect(drone, &Drone::changed, dock, [=] {
		if (std::exchange(*pending, true))
			return;
		QTimer::singleShot(0, dock, [=] {
			*pending = false;
			refresh();
		});
	});
	refresh();
	return scroll;
}
