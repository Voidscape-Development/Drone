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
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cmath>

// Poll rate with a controller open, and how often to look for one otherwise
static const int activeInterval = 33, idleInterval = 1000;

Joystick::Joystick(QObject *parent) : QObject(parent)
{
	SDL_SetMainReady();
	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_GAMEPAD)) {
		blog(LOG_WARNING, "[drone] SDL joystick init failed: %s", SDL_GetError());
		return;
	}
	connect(&timer, &QTimer::timeout, this, &Joystick::poll);
	timer.start(idleInterval);
}

void Joystick::configure(const QJsonObject &cfg)
{
	want = cfg["device"].toString();
	deadzone = cfg["deadzone"].toDouble(0.15);
	axisMap.clear();
	actions.clear();
	for (const QJsonValue a : cfg["axes"].toArray())
		axisMap.append({(int)axisFuncs.indexOf(a["func"].toString()), a["invert"].toBool()});
	for (const QJsonValue b : cfg["buttons"].toArray())
		actions << actionsOf(b);
}

Joystick::~Joystick()
{
	if (joy)
		SDL_CloseJoystick(joy);
	SDL_Quit();
}

// Names a controller's inputs (A, LB, Left X) after what SDL's gamepad mapping binds them to
static void nameInputs(SDL_Joystick *joy, QStringList &buttons, QStringList &axes)
{
	static const char *const face[] = {"", "A", "B", "X", "Y", "\u2715", "\u25cb", "\u25a1", "\u25b3"};
	static const QStringList button = {"",   "",   "",   "",       "Back",   "Guide",  "Start", "LS",
					   "RS", "LB", "RB", "\u2191", "\u2193", "\u2190", "\u2192"},
				 axis = {"Left X", "Left Y", "Right X", "Right Y", "LT", "RT"};
	const int plain = SDL_GetNumJoystickButtons(joy);
	buttons = QStringList(plain + 4 * SDL_GetNumJoystickHats(joy));
	axes = QStringList(SDL_GetNumJoystickAxes(joy));
	SDL_Gamepad *pad = SDL_OpenGamepad(SDL_GetJoystickID(joy));
	int n = 0;
	SDL_GamepadBinding **map = pad ? SDL_GetGamepadBindings(pad, &n) : nullptr;
	for (int i = 0; i < n; i++) {
		const SDL_GamepadBinding &b = *map[i];
		const bool isButton = b.output_type == SDL_GAMEPAD_BINDTYPE_BUTTON;
		const QString name = !isButton ? axis.value(b.output.axis.axis)
				     : b.output.button <= SDL_GAMEPAD_BUTTON_NORTH
					     ? QString::fromUtf8(face[SDL_GetGamepadButtonLabel(pad, b.output.button)])
					     : button.value(b.output.button);
		QStringList &list = b.input_type == SDL_GAMEPAD_BINDTYPE_AXIS ? axes : buttons;
		const int at = b.input_type == SDL_GAMEPAD_BINDTYPE_AXIS ? b.input.axis.axis
			       : b.input_type == SDL_GAMEPAD_BINDTYPE_BUTTON
				       ? b.input.button
				       : plain + 4 * b.input.hat.hat +
						 (int)qCountTrailingZeroBits((quint32)b.input.hat.hat_mask);
		if (at >= 0 && at < list.size())
			list[at] = name;
	}
	SDL_free(map);
	SDL_CloseGamepad(pad); // the joystick itself stays open
}

QStringList Joystick::devices()
{
	QStringList names;
	int n = 0;
	SDL_JoystickID *ids = SDL_GetJoysticks(&n);
	for (int i = 0; i < n; i++)
		names << SDL_GetJoystickNameForID(ids[i]);
	SDL_free(ids);
	return names;
}

QString Joystick::name()
{
	return joy ? SDL_GetJoystickName(joy) : QString();
}

double Joystick::axis(int i)
{
	return joy && i < axes() ? SDL_GetJoystickAxis(joy, i) / 32767.0 : 0;
}

int Joystick::axes()
{
	return joy ? SDL_GetNumJoystickAxes(joy) : 0;
}

int Joystick::plainButtons()
{
	return joy ? SDL_GetNumJoystickButtons(joy) : 0;
}

int Joystick::buttons()
{
	return joy ? plainButtons() + 4 * SDL_GetNumJoystickHats(joy) : 0;
}

void Joystick::poll()
{
	SDL_UpdateJoysticks();
	if (joy && (!SDL_JoystickConnected(joy) || (!want.isEmpty() && want != SDL_GetJoystickName(joy)))) {
		SDL_CloseJoystick(joy);
		joy = nullptr;
		timer.setInterval(idleInterval);
		emit drone->changed();
		drone->move(0, 0);
		drone->zoom(0);
		drone->focus(0);
	}
	if (!joy) {
		int n = 0;
		SDL_JoystickID *ids = SDL_GetJoysticks(&n);
		for (int i = 0; i < n && !joy; i++)
			if (want.isEmpty() || want == SDL_GetJoystickNameForID(ids[i]))
				joy = SDL_OpenJoystick(ids[i]);
		SDL_free(ids);
		down.clear();
		if (!joy)
			return;
		nameInputs(joy, buttonNames, axisNames);
		timer.setInterval(activeInterval);
		emit drone->changed();
	}

	// Axes: deadzone, then a squared curve for finer control around the centre
	const double dz = deadzone;
	double v[4] = {};
	for (int i = 0; i < axes() && i < axisMap.size(); i++) {
		const int f = axisMap[i].func;
		if (f <= 0)
			continue;
		const double x = SDL_GetJoystickAxis(joy, i) / 32767.0, m = (std::abs(x) - dz) / (1 - dz);
		if (m > 0)
			v[f - 1] += std::min(m * m, 1.0) * ((x < 0) != axisMap[i].invert ? -1 : 1);
	}
	if (v[0] != last[0] || v[1] != last[1])
		drone->move(v[0] * drone->speed, v[1] * drone->speed);
	if (v[2] != last[2])
		drone->zoom(v[2] * drone->zoomSpeed);
	if (v[3] != last[3])
		drone->focus(v[3] * drone->zoomSpeed);
	std::copy(v, v + 4, last);

	const int plain = plainButtons();
	down.resize(buttons());
	for (int i = 0; i < down.size(); i++) {
		const bool on = i < plain ? SDL_GetJoystickButton(joy, i)
					  : SDL_GetJoystickHat(joy, (i - plain) / 4) & (1 << (i - plain) % 4);
		if (on == down[i])
			continue;
		down[i] = on;
		if (on && onButton)
			onButton(i);
		for (const QJsonValue a : actions.value(i))
			drone->run(a.toObject(), on);
	}
}
