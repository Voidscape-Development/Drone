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

#include "drone.hpp"
#include <QBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QStyle>

// Shared widget helpers; the look comes from styleSheet() keyed on the "kind" property
namespace icons {
inline const char *settings = "<path d='M4 6h10M18 6h2M4 12h2M10 12h10M4 18h8M16 18h4'/><circle cx='16' cy='6' r='2'/>"
			      "<circle cx='8' cy='12' r='2'/><circle cx='14' cy='18' r='2'/>";
inline const char *lock = "<rect x='5' y='11' width='14' height='9' rx='2'/><path d='M8 11V8a4 4 0 0 1 8 0v3'/>";
inline const char *home = "<path d='M4 11l8-7 8 7M6 10v9h12v-9'/>";
inline const char *up = "<path d='M6 15l6-6 6 6'/>";
inline const char *down = "<path d='M6 9l6 6 6-6'/>";
inline const char *left = "<path d='M15 6l-6 6 6 6'/>";
inline const char *right = "<path d='M9 6l6 6-6 6'/>";
inline const char *upLeft = "<path d='M7 17V7h10'/>";
inline const char *upRight = "<path d='M7 7h10v10'/>";
inline const char *downLeft = "<path d='M17 17H7V7'/>";
inline const char *downRight = "<path d='M17 7v10H7'/>";
inline const char *plus = "<path d='M12 5v14M5 12h14'/>";
inline const char *cross = "<path d='M6 6l12 12M18 6L6 18'/>";
inline const char *arrow = "<path d='M5 12h14M13 6l6 6-6 6'/>";
} // namespace icons

inline void setProp(QWidget *w, const char *name, const QVariant &value)
{
	if (w->property(name) == value)
		return;
	w->setProperty(name, value);
	w->style()->unpolish(w);
	w->style()->polish(w);
}

inline QLabel *label(const QString &text, const char *kind = "")
{
	auto *l = new QLabel(text);
	l->setProperty("kind", kind);
	return l;
}

inline QFrame *frame(const char *kind)
{
	auto *f = new QFrame;
	f->setProperty("kind", kind);
	return f;
}

inline QFrame *line(bool vertical = false)
{
	auto *f = frame("line");
	vertical ? f->setFixedWidth(1) : f->setFixedHeight(1);
	return f;
}

inline QPushButton *iconButton(const char *icon, const char *kind, const QString &tip, int size, int iconSize = 18,
			       const QString &color = "#e8eaf0")
{
	auto *b = new QPushButton;
	b->setProperty("kind", kind);
	b->setIcon(svgIcon(icon, color, iconSize, iconSize < 16 ? 2.5 : 2));
	b->setIconSize(QSize(iconSize, iconSize));
	b->setStyleSheet(
		QString("padding: 0; min-width: %1px; max-width: %1px; min-height: %1px; max-height: %1px;").arg(size));
	b->setToolTip(tip);
	b->setAccessibleName(tip);
	return b;
}

// setStyleSheet() re-parses and re-polishes even when nothing changed
inline void setStyle(QWidget *w, const QString &style)
{
	if (w->styleSheet() != style)
		w->setStyleSheet(style);
}

// Tile button built from rows of child labels. Each label is centred on its own metrics, which
// mixed-size rich text is not.
inline QPushButton *tileButton(int height)
{
	auto *b = new QPushButton;
	auto *lay = new QVBoxLayout(b);
	b->setProperty("kind", "tile");
	// Sizes go through the style sheet: re-polishing would reset setFixedHeight().
	// The selector keeps the rule off the child labels.
	b->setStyleSheet(QString("QPushButton { min-height: %1px; max-height: %1px; }").arg(height));
	lay->setContentsMargins(10, 0, 10, 0);
	lay->setSpacing(2);
	lay->addStretch();
	lay->addStretch();
	return b;
}

inline QHBoxLayout *tileRow(QPushButton *b)
{
	auto *row = new QHBoxLayout;
	auto *lay = static_cast<QVBoxLayout *>(b->layout());
	row->setSpacing(7);
	lay->insertLayout(lay->count() - 1, row);
	return row;
}

// fill: take the remaining width and clip instead of widening the tile
inline QLabel *part(QHBoxLayout *row, const QString &text, const QString &style, bool fill = false)
{
	auto *l = new QLabel(text);
	l->setTextFormat(Qt::PlainText);
	l->setStyleSheet(style);
	l->setAttribute(Qt::WA_TransparentForMouseEvents);
	if (fill)
		l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	row->addWidget(l, fill, fill ? Qt::Alignment() : Qt::AlignVCenter);
	return l;
}

inline QString dotStyle(const QString &color)
{
	return QString("background: %1; border-radius: 4px;").arg(color);
}

inline QLabel *dot(QHBoxLayout *row, const QString &color)
{
	auto *l = part(row, "", dotStyle(color));
	l->setFixedSize(8, 8);
	return l;
}
