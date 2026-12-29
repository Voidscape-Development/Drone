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
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <plugin-support.h>
#include <util/util.hpp>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

Drone *drone = nullptr;

Drone::Drone() : joystick(new Joystick(this))
{
	// Hotkeys cover every argument-less action plus the first nine preset recalls
	QList<QJsonObject> actions;
	for (const QString &id : ptzActions.mid(3) + QStringList{"transition"})
		actions << QJsonObject{{"type", id}};
	for (int i = 1; i <= 9; i++)
		actions << QJsonObject{{"type", "preset_recall"}, {"num", i}};
	hotkeys.reserve(actions.size());
	for (const QJsonObject &a : actions) {
		const QString id = a["type"].toString(),
			      n = a.contains("num") ? QString(" %1").arg(a["num"].toInt()) : "";
		hotkeys.append({0, ("Drone." + id + n.trimmed()).toUtf8(), a});
		hotkeys.last().id = obs_hotkey_register_frontend(
			hotkeys.last().name, qUtf8Printable("Drone: " + T("Action." + id) + n),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				const QJsonObject action = *static_cast<QJsonObject *>(data);
				QMetaObject::invokeMethod(drone, [=] { drone->run(action, pressed); });
			},
			&hotkeys.last().action);
	}
}

int Drone::tally(Camera *c) const
{
	OBSSourceAutoRelease s = c && !c->source().isEmpty() ? obs_get_source_by_name(qUtf8Printable(c->source()))
							     : nullptr;
	return !s ? 0 : obs_source_active(s) ? 2 : obs_source_showing(s) ? 1 : 0;
}

void Drone::setCameras(const QJsonArray &list)
{
	qDeleteAll(cameras);
	cameras.clear();
	for (const QJsonValue v : list) {
		const QJsonObject c = v.toObject();
		cameras << (c["type"] == "onvif" ? createOnvif(c, this) : createVisca(c, this));
	}
	current = cameras.isEmpty() ? -1 : std::clamp(current, 0, (int)cameras.size() - 1);
	emit changed();
}

QJsonArray Drone::cameraConfigs() const
{
	QJsonArray list;
	for (Camera *c : cameras)
		list << c->cfg;
	return list;
}

void Drone::select(int i)
{
	if (cameras.isEmpty() || i == current)
		return;
	move(0, 0);
	zoom(0);
	focus(0);
	current = (int)((i + cameras.size()) % cameras.size());
	unlocked = false;
	emit changed();
}

// Manual movement means the camera is no longer sitting on its last preset
static void moved(Camera *c, bool moving)
{
	if (!moving || !c->lastPreset)
		return;
	c->lastPreset = 0;
	emit drone->changed();
}

void Drone::move(double p, double t)
{
	if (Camera *c = cam(); c && (!locked(c) || (!p && !t))) {
		c->move(p, t);
		moved(c, p || t);
	}
}

void Drone::zoom(double v)
{
	if (Camera *c = cam(); c && (!locked(c) || !v)) {
		c->zoom(v);
		moved(c, v);
	}
}

void Drone::focus(double v)
{
	if (Camera *c = cam(); c && (!locked(c) || !v))
		c->focus(v);
}

void Drone::preset(int n, bool save, Camera *c)
{
	c = c ? c : cam();
	if (!c || (!save && locked(c)))
		return;
	c->preset(n, save);
	c->lastPreset = n;
	emit changed();
}

void Drone::run(const QJsonObject &a, bool down)
{
	const QString t = a["type"].toString(), text = a["text"].toString();
	const int n = a["num"].toInt(1), mode = a["mode"].toInt();
	Camera *c = cam();
	auto want = [&](bool now) { // the state a toggle / on / off action asks for
		return mode ? mode == 1 : !now;
	};
	auto dir = [&](double &axis, double v) {
		axis = down ? v : 0;
		move(pan * speed, tilt * speed);
	};
	auto setSpeed = [&](double d) {
		speed = std::clamp(speed + d, 0.1, 1.0);
		emit changed();
	};

	if (t == "pan_left")
		dir(pan, -1);
	else if (t == "pan_right")
		dir(pan, 1);
	else if (t == "tilt_up")
		dir(tilt, 1);
	else if (t == "tilt_down")
		dir(tilt, -1);
	else if (t == "zoom_in" || t == "zoom_out")
		zoom(down ? (t == "zoom_in" ? zoomSpeed : -zoomSpeed) : 0);
	else if (t == "focus_far" || t == "focus_near")
		focus(down ? (t == "focus_far" ? zoomSpeed : -zoomSpeed) : 0);
	else if (t == "obs_hotkey" || t == "source_hotkey") {
		// A source's hotkeys are named alike for every source, so those also match on their owner
		OBSSourceAutoRelease s = t == "source_hotkey" ? obs_get_source_by_name(qUtf8Printable(text)) : nullptr;
		struct Ctx {
			QByteArray name;
			obs_source_t *owner;
			bool down;
		} ctx{(s ? a["key"].toString() : text).toUtf8(), s, down};
		if (t == "source_hotkey" && !s)
			return;
		obs_enum_hotkeys(
			[](void *data, obs_hotkey_id id, obs_hotkey_t *key) {
				auto *x = static_cast<Ctx *>(data);
				auto *by = static_cast<obs_weak_source_t *>(obs_hotkey_get_registerer(key));
				if (x->name != obs_hotkey_get_name(key) ||
				    (x->owner && (obs_hotkey_get_registerer_type(key) != OBS_HOTKEY_REGISTERER_SOURCE ||
						  !obs_weak_source_references_source(by, x->owner))))
					return true;
				obs_hotkey_trigger_routed_callback(id, x->down);
				return false;
			},
			&ctx);
	} else if (!down)
		return;
	else if (t == "preset_recall" || t == "preset_save")
		preset(n, t == "preset_save", cameras.value(a["cam"].toInt() - 1));
	else if (t == "camera_next" || t == "camera_prev")
		select(current + (t == "camera_next" ? 1 : -1));
	else if (t == "camera_select" && n >= 1 && n <= cameras.size())
		select(n - 1);
	else if (t == "speed_up")
		setSpeed(0.1);
	else if (t == "speed_down")
		setSpeed(-0.1);
	else if (t == "transition")
		obs_frontend_preview_program_trigger_transition();
	else if (t == "stream")
		obs_frontend_streaming_active() ? obs_frontend_streaming_stop() : obs_frontend_streaming_start();
	else if (t == "record")
		obs_frontend_recording_active() ? obs_frontend_recording_stop() : obs_frontend_recording_start();
	else if (t == "record_pause")
		obs_frontend_recording_pause(!obs_frontend_recording_paused());
	else if (t == "vcam")
		obs_frontend_virtualcam_active() ? obs_frontend_stop_virtualcam() : obs_frontend_start_virtualcam();
	else if (t == "studio")
		obs_frontend_set_preview_program_mode(!obs_frontend_preview_program_mode_active());
	else if (t == "replay_save")
		obs_frontend_replay_buffer_save();
	else if (sourceActions.contains(t)) {
		OBSSourceAutoRelease s = obs_get_source_by_name(qUtf8Printable(text));
		if (!s)
			return;
		if (t == "source_mute")
			obs_source_set_muted(s, want(obs_source_muted(s)));
		else if (t == "source_media" && mode)
			mode == 1 ? obs_source_media_restart(s) : obs_source_media_stop(s);
		else if (t == "source_media")
			obs_source_media_play_pause(s, obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING);
		else if (t == "filter") {
			OBSSourceAutoRelease f =
				obs_source_get_filter_by_name(s, qUtf8Printable(a["filter"].toString()));
			if (f)
				obs_source_set_enabled(f, want(obs_source_enabled(f)));
		} else { // visibility, in the scene being worked on
			OBSSourceAutoRelease scene = obs_frontend_preview_program_mode_active()
							     ? obs_frontend_get_current_preview_scene()
							     : obs_frontend_get_current_scene();
			obs_sceneitem_t *item =
				obs_scene_find_source_recursive(obs_scene_from_source(scene), obs_source_get_name(s));
			if (item)
				obs_sceneitem_set_visible(item, want(obs_sceneitem_visible(item)));
		}
	} else if (t == "scene") {
		OBSSourceAutoRelease s = obs_get_source_by_name(qUtf8Printable(text));
		if (s && obs_frontend_preview_program_mode_active())
			obs_frontend_set_current_preview_scene(s);
		else if (s)
			obs_frontend_set_current_scene(s);
	} else if (!c)
		return;
	else if (t == "af_toggle") {
		c->autoFocus(c->af = !c->af);
		emit changed();
	} else if (t == "one_push")
		c->onePushFocus();
	else if (t == "home" && !locked(c))
		c->home();
}

// Called when the preview (studio mode) or program scene changes
void Drone::sceneEvent(bool preview)
{
	const bool studio = obs_frontend_preview_program_mode_active();
	for (Camera *c : cameras) { // a camera that just went live must not keep moving
		if (!locked(c))
			continue;
		c->move(0, 0);
		c->zoom(0);
		c->focus(0);
	}
	OBSSourceAutoRelease scene = preview ? obs_frontend_get_current_preview_scene()
					     : obs_frontend_get_current_scene();
	if (preview == studio && scene) {
		const QString sceneName = obs_source_get_name(scene);
		for (const QJsonValue v : std::as_const(scenePresets))
			for (Camera *c : cameras)
				if (v["scene"] == sceneName && v["camera"] == c->name() && !(studio && locked(c)))
					c->preset(c->lastPreset = v["preset"].toInt(), false);
		for (int i = 0; i < cameras.size(); i++) {
			const QString src = cameras[i]->source();
			if (!src.isEmpty() && cameras[i]->cfg["follow"].toBool(true) &&
			    obs_scene_find_source_recursive(obs_scene_from_source(scene), qUtf8Printable(src))) {
				select(i);
				break;
			}
		}
	}
	emit changed();
}

static QString configFile()
{
	return QString::fromUtf8(BPtr<char>(obs_module_config_path("drone.json")).Get());
}

void Drone::load()
{
	QFile f(configFile());
	if (!f.open(QIODevice::ReadOnly))
		return;
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	current = o["current"].toInt();
	speed = o["speed"].toDouble(0.5);
	zoomSpeed = o["zoomSpeed"].toDouble(0.5);
	controller = o["controller"].toObject();
	joystick->configure(controller);
	scenePresets = o["scenePresets"].toArray();
	setCameras(o["cameras"].toArray());

	OBSDataAutoRelease keys =
		obs_data_create_from_json(QJsonDocument(o["hotkeys"].toObject()).toJson().constData());
	for (auto &h : hotkeys) {
		OBSDataArrayAutoRelease binding = obs_data_get_array(keys, h.name);
		obs_hotkey_load(h.id, binding);
	}
}

void Drone::save()
{
	OBSDataAutoRelease keys = obs_data_create();
	for (auto &h : hotkeys) {
		OBSDataArrayAutoRelease binding = obs_hotkey_save(h.id);
		obs_data_set_array(keys, h.name, binding);
	}
	const QJsonObject o{
		{"cameras", cameraConfigs()},
		{"current", current},
		{"speed", speed},
		{"zoomSpeed", zoomSpeed},
		{"controller", controller},
		{"scenePresets", scenePresets},
		{"hotkeys", QJsonDocument::fromJson(obs_data_get_json(keys)).object()},
	};
	QDir().mkpath(QFileInfo(configFile()).path());
	// OBS asks plugins to save often; only touch the disk when something changed
	static QByteArray written;
	const QByteArray json = QJsonDocument(o).toJson();
	QFile f(configFile());
	if (json != written && f.open(QIODevice::WriteOnly) && f.write(json) == json.size())
		written = json;
}

// A source goes on or off preview/program for many reasons besides a scene switch (startup, a finished
// transition, item visibility), and on any thread
static const char *const tallySignals[] = {"source_activate", "source_deactivate", "source_show", "source_hide"};
static void tallyChanged(void *, calldata_t *)
{
	QMetaObject::invokeMethod(drone, &Drone::changed, Qt::QueuedConnection);
}

bool obs_module_load(void)
{
	drone = new Drone;
	drone->load();
	for (const char *sig : tallySignals)
		signal_handler_connect(obs_get_signal_handler(), sig, tallyChanged, nullptr);
	obs_frontend_add_dock_by_id("drone-ptz-dock", obs_module_text("Dock.Title"),
				    createDock(static_cast<QWidget *>(obs_frontend_get_main_window())));
	obs_frontend_add_save_callback(
		[](obs_data_t *, bool saving, void *) {
			if (saving)
				drone->save();
		},
		nullptr);
	obs_frontend_add_event_callback(
		[](enum obs_frontend_event event, void *) {
			if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED ||
			    event == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED)
				drone->sceneEvent(event == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED);
			else if (event == OBS_FRONTEND_EVENT_EXIT)
				drone->save();
		},
		nullptr);
	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	for (const char *sig : tallySignals)
		signal_handler_disconnect(obs_get_signal_handler(), sig, tallyChanged, nullptr);
	delete drone;
	drone = nullptr;
}
