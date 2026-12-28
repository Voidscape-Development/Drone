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

static const struct {
	const char *name, *color;
} categories[] = {{"Category.ptz", "#9db8ff"}, {"Category.obs", "#8fe3b1"}, {"Category.source", "#f0b46a"}};

// An action as its row shows it: category (-1 for none yet) and a one-line summary
struct Described {
	int category;
	QString text;
};
static Described describe(const QJsonObject &a, const QJsonArray &cams, const QMap<QString, QString> &keys)
{
	const QString t = a["type"].toString(), name = T("Action." + t), text = a["text"].toString();
	const int n = a["num"].toInt(1), cam = a["cam"].toInt();
	auto join = [](QStringList parts) {
		parts.removeAll("");
		return parts.join(" \u00b7 ");
	};
	if (t.startsWith("preset_")) { // without a camera, whichever one is selected when the button is pressed
		const QJsonObject cfg = cam ? cams.at(cam - 1).toObject() : QJsonObject();
		return {0,
			join({name + QString(" %1").arg(n), cfg["presets"][n - 1].toString(), cfg["name"].toString()})};
	}
	if (t == "camera_select")
		return {0, join({name, cams.at(n - 1)["name"].toString()})};
	if (ptzActions.contains(t))
		return {0, name};
	if (obsActions.contains(t))
		return {1, join({name, t == "obs_hotkey" ? keys.value(text, text) : text})};
	if (sourceActions.contains(t))
		return {2, join({text, a["filter"].toString(),
				 t == "source_hotkey" ? a["label"].toString()
						      : T(QString("Mode.%1.%2").arg(t).arg(a["mode"].toInt()))})};
	return {-1, T("Settings.ChooseAction")};
}

// The action dialog's lists: an entry on the left holds the options shown on the right. An option
// without an action is a heading.
struct Option {
	QString name;
	QJsonObject action;
};
struct Entry {
	QString name;
	QList<Option> options;
};

// Three tabs, each a list of things to act on and what can be done with the chosen one. Opens on
// the given action and returns whether another was picked.
static bool pickAction(QWidget *parent, const QJsonArray &cams, const QStringList &scenes,
		       const QMap<QString, QString> &keys, QJsonObject &action)
{
	QList<Entry> tabs[3];
	auto addAll = [](Entry &e, const QStringList &types) {
		for (const QString &t : types)
			e.options << Option{T("Action." + t), {{"type", t}}};
	};
	auto addModes = [](Entry &e, QJsonObject a) { // toggle / on / off
		for (int mode = 0; mode < 3; mode++) {
			a["mode"] = mode;
			e.options << Option{T(QString("Mode.%1.%2").arg(a["type"].toString()).arg(mode)), a};
		}
	};
	auto addKeys = [](Entry &e, const QMap<QString, QString> &keys, QJsonObject a, const char *name) {
		QList<Option> found;
		for (auto k = keys.begin(); k != keys.end(); ++k) {
			const QString label = k.value().isEmpty() ? k.key() : k.value();
			a[name] = k.key();
			if (a.contains("key"))
				a["label"] = label;
			if (!k.key().startsWith("Drone.")) // the plugin's own are on the PTZ tab
				found << Option{label, a};
		}
		std::sort(found.begin(), found.end(),
			  [](const Option &x, const Option &y) { return naturalOrder()(x.name, y.name); });
		e.options << found;
	};

	int most = 9;
	for (const QJsonValue c : cams)
		most = std::max(most, presetCount(c.toObject()));
	for (int c = 0; c <= cams.size(); c++) { // 0: whichever camera is selected at the time
		const QJsonObject cfg = cams.at(c - 1).toObject();
		Entry e{c ? cfg["name"].toString() : T("Settings.SelectedCamera"), {}};
		if (c)
			e.options << Option{T("Action.camera_select"), {{"type", "camera_select"}, {"num", c}}};
		else
			addAll(e, ptzActions.mid(3));
		for (const QString &t : ptzActions.mid(0, 2)) {
			e.options << Option{T("Action." + t), {}};
			for (int n = 1; n <= (c ? presetCount(cfg) : most); n++)
				e.options << Option{presetLabel(cfg, n), {{"type", t}, {"num", n}, {"cam", c}}};
		}
		tabs[0] << e;
	}

	Entry general{T("Picker.General"), {}}, scene{T("Action.scene"), {}}, hotkey{T("Action.obs_hotkey"), {}};
	addAll(general, obsActions.mid(1, 7));
	for (const QString &s : natural(scenes))
		scene.options << Option{s, {{"type", "scene"}, {"text", s}}};
	addKeys(hotkey, keys, {{"type", "obs_hotkey"}}, "text");
	tabs[1] << general << scene << hotkey;

	for (const QString &name : allSources()) {
		OBSSourceAutoRelease s = obs_get_source_by_name(qUtf8Printable(name));
		const uint32_t flags = obs_source_get_output_flags(s);
		const struct {
			const char *type;
			uint32_t flag;
		} kinds[] = {{"source_visible", OBS_SOURCE_VIDEO},
			     {"source_mute", OBS_SOURCE_AUDIO},
			     {"source_media", OBS_SOURCE_CONTROLLABLE_MEDIA}};
		Entry e{name, {}};
		QStringList filters;
		for (const auto &k : kinds)
			if (flags & k.flag)
				addModes(e, {{"type", k.type}, {"text", name}});
		if (const auto own = hotkeys(s); !own.isEmpty()) {
			e.options << Option{T("Picker.Hotkeys"), {}};
			addKeys(e, own, {{"type", "source_hotkey"}, {"text", name}}, "key");
		}
		obs_source_enum_filters(
			s,
			[](obs_source_t *, obs_source_t *filter, void *data) {
				static_cast<QStringList *>(data)->append(obs_source_get_name(filter));
			},
			&filters);
		for (const QString &f : natural(filters)) {
			e.options << Option{T("Settings.Filter").arg(f), {}};
			addModes(e, {{"type", "filter"}, {"text", name}, {"filter", f}});
		}
		if (!e.options.isEmpty())
			tabs[2] << e;
	}

	// Open where the current action is, or failing that on its target
	const QJsonObject was = action; // read-only: [] on the original would add the keys it looks up
	int tab = 0, row = 0;
	bool exact = false;
	for (int t = 0; t < 3; t++)
		for (int e = 0; e < tabs[t].size(); e++)
			for (const Option &o : std::as_const(tabs[t][e].options)) {
				const bool same = o.action == was;
				if (same || (!exact && o.action["type"] == was["type"] &&
					     o.action["text"] == was["text"] && o.action["cam"] == was["cam"]))
					tab = t, row = e;
				exact |= same;
			}

	QDialog d(parent);
	auto *root = new QVBoxLayout(&d), *footer = new QVBoxLayout;
	auto *bar = new QHBoxLayout, *body = new QHBoxLayout;
	auto *group = new QButtonGroup(&d);
	auto *left = new QListWidget, *right = new QListWidget;
	auto *cancel = new QPushButton(T("Dock.Cancel"));
	bool picked = false;
	auto showEntry = [&](int e) {
		right->clear();
		for (const Option &o : e < 0 ? QList<Option>() : tabs[tab][e].options) {
			auto *item = new QListWidgetItem(o.name, right);
			if (o.action.isEmpty())
				item->setFlags(Qt::NoItemFlags);
			item->setData(Qt::UserRole, o.action);
			if (o.action == was)
				right->setCurrentItem(item);
		}
		if (right->currentItem())
			right->scrollToItem(right->currentItem(), QAbstractItemView::PositionAtCenter);
		else
			right->scrollToTop(); // clear() keeps the old scroll position
	};
	auto showTab = [&](int t, int e) {
		tab = t;
		left->clear();
		for (const Entry &entry : std::as_const(tabs[t]))
			left->addItem(entry.name);
		left->setCurrentRow(e);
		left->scrollToItem(left->currentItem(), QAbstractItemView::PositionAtCenter);
	};
	auto choose = [&](QListWidgetItem *item) {
		if (!(item->flags() & Qt::ItemIsEnabled))
			return;
		action = item->data(Qt::UserRole).toJsonObject();
		picked = true;
		d.accept();
	};
	d.setWindowTitle(T("Settings.ChooseAction"));
	d.resize(620, 440);
	bar->setContentsMargins(16, 8, 16, 0);
	bar->setSpacing(4);
	for (int t = 0; t < 3; t++) {
		auto *b = new QPushButton(T(QString("Menu.") + (t == 0 ? "ptz" : t == 1 ? "obs" : "source")));
		b->setProperty("kind", "tab");
		b->setCheckable(true);
		b->setChecked(t == tab);
		group->addButton(b, t);
		bar->addWidget(b);
	}
	bar->addStretch();
	left->setFixedWidth(220);
	body->setContentsMargins(12, 12, 12, 0);
	body->setSpacing(10);
	body->addWidget(left);
	body->addWidget(right, 1);
	footer->setContentsMargins(16, 10, 16, 10);
	footer->addWidget(cancel, 0, Qt::AlignRight);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);
	root->addLayout(bar);
	root->addWidget(line());
	root->addLayout(body, 1);
	root->addLayout(footer);
	QObject::connect(left, &QListWidget::currentRowChanged, &d, showEntry);
	QObject::connect(group, &QButtonGroup::idClicked, &d, [&](int t) { showTab(t, 0); });
	QObject::connect(right, &QListWidget::itemClicked, &d, choose);
	QObject::connect(right, &QListWidget::itemActivated, &d, choose);
	QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
	showTab(tab, row);
	d.exec();
	return picked;
}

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
			if (btns[b].isEmpty())
				btns[b] << QJsonObject{{"type", "none"}};
			const int count = (int)btns[b].size();
			for (int r = 0; r < count; r++) {
				const QJsonObject a = btns[b][r].toObject();
				auto *lead =
					label(r ? QString::number(r + 1) : buttonName(b, plain), r ? "muted" : "badge");
				const Described text = describe(a, cams, keys);
				const bool last = r == count - 1;
				auto *pick = tileButton(26);
				auto *row = tileRow(pick);
				auto *edit = iconButton(last ? icons::plus : icons::cross, last ? "" : "flat",
							T(last ? "Settings.AddAction" : "Settings.RemoveAction"), 24,
							12, last ? "#e8eaf0" : "#9aa1b2");
				lead->setFixedSize(leadWidth, 24);
				lead->setAlignment(Qt::AlignCenter);
				pick->setProperty("kind", "pick");
				if (text.category >=
				    0) { // small capitals sit high when centred by their box: push down
					auto *tag = part(
						row, T(categories[text.category].name),
						QString("font-size: 10px; font-weight: 700; color: %1; padding-top: 2px;")
							.arg(categories[text.category].color));
					tag->setFixedWidth(46);
					tag->setIndent(0); // padding would otherwise add the frame's automatic indent
				}
				part(row, text.text, text.category < 0 ? "color: #9aa1b2;" : "", true);
				part(row, "\u25be", "color: #9aa1b2;");
				QObject::connect(pick, &QPushButton::clicked, &d, [&, b, r] {
					QJsonObject chosen = btns[b][r].toObject();
					if (!pickAction(&d, cams, scenes, keys, chosen))
						return;
					btns[b][r] = chosen;
					QTimer::singleShot(0, &d, buildCards);
				});
				QObject::connect(edit, &QPushButton::clicked, &d, [&, b, r, last] {
					if (last)
						btns[b] << QJsonObject{{"type", "none"}};
					else
						btns[b].removeAt(r);
					QTimer::singleShot(0, &d, buildCards); // rebuild after this click returns
				});
				grid->addWidget(lead, r, 0);
				grid->addWidget(pick, r, 1);
				grid->addWidget(edit, r, 2);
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
