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
