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

void scenesPage(Dialog &s)
{
	QDialog &d = s.d;
	const QJsonArray &cams = s.cams;
	const QStringList &scenes = s.scenes;
	std::function<void()> &buildCards = s.buildCards;
	QButtonGroup *group = s.group;

	// ---------- Scene presets: one card per scene, one row per camera move ----------
	QList<SceneMoves> moves;
	for (const QJsonValue v : std::as_const(drone->scenePresets)) {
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
	sceneTop->setSpacing(12);
	sceneTop->addWidget(sceneNote, 1);
	sceneTop->addWidget(addScene, 0, Qt::AlignVCenter);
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
			v->setContentsMargins(10, 8, 10, 8);
			v->setSpacing(5);
			addMove->setStyleSheet("min-height: 24px; font-size: 12px;");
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
				auto *camera = fluid(new QComboBox), *preset = fluid(new QComboBox);
				auto *arrow = new QLabel;
				auto *del =
					iconButton(icons::cross, "flat", T("Settings.RemoveMove"), 24, 12, "#9aa1b2");
				QJsonObject camCfg;
				for (const QJsonValue c : std::as_const(cams)) {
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
		QAction *picked = cams.isEmpty() || menu.isEmpty()
					  ? nullptr
					  : menu.exec(addScene->mapToGlobal(QPoint(0, addScene->height())));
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
	sceneCards->setSpacing(8);
	scenePage->setContentsMargins(16, 12, 10, 10);
	scenePage->setSpacing(8);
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
	cancel->setStyleSheet("min-height: 30px; padding: 0 16px;");
	save->setProperty("kind", "primary");
	save->setDefault(true);
	footer->setContentsMargins(16, 10, 16, 10);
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

	// Fields hidden before the first show leave stale size caches that open the dialog too wide
	for (QLayout *l : d.findChildren<QLayout *>())
		l->invalidate();
	s.ok = d.exec() == QDialog::Accepted;
	if (!s.ok)
		return;
	QJsonArray sceneOut;
	for (const auto &m : std::as_const(moves))
		for (const QJsonValue v : m.second)
			sceneOut << QJsonObject{{"scene", m.first}, {"camera", v["camera"]}, {"preset", v["preset"]}};
	drone->scenePresets = sceneOut;
}
