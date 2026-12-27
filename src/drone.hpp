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

#pragma once

#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <obs-module.h>

inline QString T(const QString &key)
{
	return QString::fromUtf8(obs_module_text(qUtf8Printable(key)));
}

// Speeds are normalised to -1..1: +pan = right, +tilt = up, +zoom = tele, +focus = far
class Camera : public QObject {
public:
	QJsonObject cfg;
	bool af = true;
	int lastPreset = 0; // last recalled or saved preset, cleared by manual movement

	Camera(const QJsonObject &c, QObject *parent) : QObject(parent), cfg(c) {}
	QString name() const { return cfg["name"].toString(); }
	QString source() const { return cfg["source"].toString(); }

	virtual void move(double pan, double tilt) = 0;
	virtual void zoom(double v) = 0;
	virtual void focus(double v) = 0;
	virtual void autoFocus(bool on) = 0;
	virtual void onePushFocus() = 0;
	virtual void preset(int n, bool save) = 0;
	virtual void home() = 0;
	// Reports whether the camera answers and after how many milliseconds
	virtual void probe(std::function<void(bool, int)> done) = 0;
};

Camera *createVisca(const QJsonObject &cfg, QObject *parent);
Camera *createOnvif(const QJsonObject &cfg, QObject *parent);

inline const QStringList cameraTypes = {"visca-udp", "visca-udp-raw", "visca-tcp", "visca-serial", "onvif"};
// Button actions by category. PTZ ones after the first three take no argument and get an OBS hotkey.
// An action is {type, num, cam, text, filter, mode, key, label}; mode is 0 toggle, 1 on, 2 off. A
// source_hotkey is the hotkey named key (shown as label) that source text registered.
inline const QStringList ptzActions = {"preset_recall", "preset_save", "camera_select", "camera_next", "camera_prev",
				       "pan_left",      "pan_right",   "tilt_up",       "tilt_down",   "zoom_in",
				       "zoom_out",      "focus_near",  "focus_far",     "af_toggle",   "one_push",
				       "speed_up",      "speed_down",  "home"};
inline const QStringList obsActions = {"scene", "transition", "stream",      "record",    "record_pause",
				       "vcam",  "studio",     "replay_save", "obs_hotkey"};
inline const QStringList sourceActions = {"source_visible", "source_mute", "source_media", "filter", "source_hotkey"};
inline const QStringList axisFuncs = {"none", "pan", "tilt", "zoom", "focus"};

class Joystick : public QObject {
	struct SDL_Joystick *joy = nullptr;
	QTimer timer;
	QList<bool> down;
	double last[4] = {};
	// Controller settings, parsed once by configure() rather than on every poll
	struct Axis {
		int func;
		bool invert;
	};
	QString want;
	double deadzone = 0.15;
	QList<Axis> axisMap;
	QList<QJsonArray> actions;
	void poll();

public:
	std::function<void(int)> onButton;  // settings dialog hook
	QStringList buttonNames, axisNames; // per index, from the gamepad mapping; empty where it has none
	Joystick(QObject *parent);
	void configure(const QJsonObject &cfg);
	~Joystick();
	QStringList devices();
	int axes();
	int buttons(); // 4 extra virtual buttons per hat: up, right, down, left
	int plainButtons();
	QString name();
	double axis(int i); // raw position, -1..1
};

class Drone : public QObject {
	Q_OBJECT
	double pan = 0, tilt = 0; // held digital directions
	struct Hotkey {
		size_t id;
		QByteArray name;
		QJsonObject action;
	};
	QList<Hotkey> hotkeys;

public:
	QList<Camera *> cameras;
	int current = -1;
	double speed = 0.5, zoomSpeed = 0.5;
	bool unlocked = false;
	QJsonObject controller;  // {device, deadzone, axes: [{func, invert}], buttons: [[action]]}
	QJsonArray scenePresets; // [{scene, camera, preset}]
	Joystick *joystick;

	Drone();
	Camera *cam() const { return cameras.value(current); }
	int tally(Camera *c) const; // 0 idle, 1 preview, 2 program
	bool live(Camera *c) const { return tally(c) == 2; }
	bool locked(Camera *c) const { return c && c->cfg["lock"].toBool(true) && !unlocked && live(c); }
	void setCameras(const QJsonArray &list);
	QJsonArray cameraConfigs() const;
	void select(int i);
	void run(const QJsonObject &action, bool down);
	void move(double p, double t);
	void zoom(double v);
	void focus(double v);
	void preset(int n, bool save, Camera *c = nullptr); // the selected camera unless one is given
	void sceneEvent(bool preview);
	void load();
	void save();

signals:
	void changed();
};

extern Drone *drone;
QWidget *createDock(QWidget *parent);
QIcon svgIcon(const QString &path, const QString &color, int size = 18, double stroke = 2);
QString styleSheet();

const int maxPresets = 30;
// Presets shown for a camera in the dock and offered in settings
inline int presetCount(const QJsonObject &cfg)
{
	return qBound(1, cfg["presetCount"].toInt(9), maxPresets);
}
// A button's actions: a list, or a single object in configs written before multi-action support
inline QJsonArray actionsOf(const QJsonValue &v)
{
	return v.isArray() ? v.toArray() : v.isObject() ? QJsonArray{v} : QJsonArray();
}
void showSettings(QWidget *parent);
