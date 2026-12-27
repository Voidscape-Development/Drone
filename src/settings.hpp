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

#include "ui.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <obs-frontend-api.h>
#include <obs.hpp>

// Natural order: "Camera 2" before "Camera 10", whatever the case
inline const QCollator &naturalOrder()
{
	static const QCollator order = [] {
		QCollator c(QLocale::English); // the "C" locale would compare plain code points
		c.setNumericMode(true);
		c.setCaseSensitivity(Qt::CaseInsensitive);
		return c;
	}();
	return order;
}

inline QStringList natural(QStringList names)
{
	std::sort(names.begin(), names.end(), naturalOrder());
	return names;
}

inline QStringList sourceNames()
{
	QStringList names;
	obs_enum_sources(
		[](void *data, obs_source_t *s) {
			if (obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO)
				static_cast<QStringList *>(data)->append(obs_source_get_name(s));
			return true;
		},
		&names);
	return natural(names);
}

// Everything a button can act on: inputs of any kind, then scenes
inline QStringList allSources()
{
	QStringList names;
	auto add = [](void *data, obs_source_t *s) {
		static_cast<QStringList *>(data)->append(obs_source_get_name(s));
		return true;
	};
	obs_enum_sources(add, &names);
	obs_enum_scenes(add, &names);
	return natural(names);
}

inline QStringList sceneNames()
{
	QStringList names;
	char **list = obs_frontend_get_scene_names();
	for (char **p = list; p && *p; p++)
		names << *p;
	bfree(list);
	return names;
}

// Hotkey name -> description: OBS's own and plugins' hotkeys, or the ones registered on a source,
// which include those of its filters and, for a scene, of its items. A source's are named alike for
// every source, so they are told apart by their owner.
inline QMap<QString, QString> hotkeys(obs_source_t *owner = nullptr)
{
	struct Ctx {
		obs_source_t *owner;
		QMap<QString, QString> keys;
	} ctx{owner, {}};
	obs_enum_hotkeys(
		[](void *data, obs_hotkey_id, obs_hotkey_t *key) {
			auto *x = static_cast<Ctx *>(data);
			auto *by = static_cast<obs_weak_source_t *>(obs_hotkey_get_registerer(key));
			const bool source = obs_hotkey_get_registerer_type(key) == OBS_HOTKEY_REGISTERER_SOURCE;
			if (x->owner ? source && obs_weak_source_references_source(by, x->owner)
				     : obs_hotkey_get_registerer_type(key) == OBS_HOTKEY_REGISTERER_FRONTEND)
				x->keys.insert(obs_hotkey_get_name(key), obs_hotkey_get_description(key));
			return true;
		},
		&ctx);
	return ctx.keys;
}

using SceneMoves = QPair<QString, QJsonArray>;
inline const char *const resultColors[] = {"#9aa1b2", "#8fe3b1", "#f0b46a"};
inline const char *const hatArrows[] = {"\u2191", "\u2192", "\u2193", "\u2190"};
inline const char *const statusDots[] = {"#6b7283", "#5fd38d", "#e0a050"};

// Switch with a title and an explanatory second line
struct Toggle : QCheckBox {
	QString sub;
	Toggle(const QString &text, const QString &subText) : QCheckBox(text), sub(subText) { setFixedHeight(40); }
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

// Sized by the layout's stretch alone, so long item text cannot widen the window
template<class W> W *fluid(W *w)
{
	w->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	return w;
}

inline QComboBox *combo(const QStringList &ids, const QString &prefix, const QString &current)
{
	auto *c = new QComboBox;
	for (const QString &id : ids)
		c->addItem(T(prefix + id), id);
	c->setCurrentIndex(std::max(0, (int)ids.indexOf(current)));
	return c;
}

// Labelled form field
inline QWidget *field(const QString &text, QWidget *w)
{
	auto *box = new QWidget;
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(4);
	v->addWidget(label(text, "muted"));
	v->addWidget(fluid(w));
	return box;
}

inline void clear(QLayout *layout)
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

inline QWidget *scrolled(QLayout *content)
{
	auto *area = new QScrollArea;
	auto *inner = new QWidget;
	inner->setLayout(content);
	area->setWidget(inner);
	area->setWidgetResizable(true);
	area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	return area;
}

inline QString presetLabel(const QJsonObject &cam, int n)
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

// Each page builds itself, then calls the next; scenesPage() runs the dialog
void camerasPage(Dialog &s);
void controllerPage(Dialog &s);
void scenesPage(Dialog &s);
