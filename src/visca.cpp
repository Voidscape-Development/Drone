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
#include <QElapsedTimer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtEndian>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

// Minimal write-only serial port (8N1)
struct Serial {
#ifdef _WIN32
	HANDLE h = INVALID_HANDLE_VALUE;
	bool open(const QString &port, int baud)
	{
		h = CreateFileW((const wchar_t *)("\\\\.\\" + port).utf16(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
				OPEN_EXISTING, 0, nullptr);
		DCB dcb = {};
		dcb.DCBlength = sizeof(dcb);
		if (h == INVALID_HANDLE_VALUE || !GetCommState(h, &dcb))
			return false;
		dcb.BaudRate = baud;
		dcb.ByteSize = 8;
		dcb.Parity = NOPARITY;
		dcb.StopBits = ONESTOPBIT;
		return SetCommState(h, &dcb);
	}
	void write(const QByteArray &d)
	{
		DWORD n;
		WriteFile(h, d.constData(), (DWORD)d.size(), &n, nullptr);
	}
	~Serial() { CloseHandle(h); }
#else
	int fd = -1;
	bool open(const QString &port, int baud)
	{
		fd = ::open(port.toUtf8().constData(), O_WRONLY | O_NOCTTY | O_NONBLOCK);
		termios t;
		if (fd < 0 || tcgetattr(fd, &t) < 0)
			return false;
		cfmakeraw(&t);
		t.c_cflag |= CLOCAL;
		cfsetspeed(&t, baud == 115200 ? B115200 : baud == 38400 ? B38400 : baud == 19200 ? B19200 : B9600);
		return tcsetattr(fd, TCSANOW, &t) == 0;
	}
	void write(const QByteArray &d)
	{
		if (::write(fd, d.constData(), d.size()) < 0)
			blog(LOG_WARNING, "[drone] serial write failed");
	}
	~Serial()
	{
		if (fd >= 0)
			::close(fd);
	}
#endif
};

class Visca : public Camera {
	QAbstractSocket *sock = nullptr;
	Serial serial;
	bool sony;
	quint32 seq = 0;
	char addr = '\x81';
	QByteArray lastMove, lastZoom, lastFocus;
	std::function<void()> onReply;
	bool serialOpen = false;

	// Sony VISCA over IP framing: payload type, payload length, sequence number
	QByteArray frame(quint16 type, const QByteArray &payload)
	{
		QByteArray h(8, 0);
		qToBigEndian<quint16>(type, h.data());
		qToBigEndian<quint16>((quint16)payload.size(), h.data() + 2);
		qToBigEndian<quint32>(seq++, h.data() + 4);
		return h + payload;
	}

	void send(const QByteArray &body)
	{
		QByteArray p = addr + body + '\xff';
		if (!sock) {
			if (serialOpen)
				serial.write(p);
			return;
		}
		if (sock->state() == QAbstractSocket::UnconnectedState) {
			sock->connectToHost(cfg["host"].toString(), (quint16)cfg["port"].toInt());
			seq = 0;
			if (sony)
				sock->write(frame(0x0200, QByteArray(1, 1))); // reset sequence number
		}
		sock->write(sony ? frame(0x0100, p) : p);
	}

	void sendIf(QByteArray &last, const QByteArray &body)
	{
		if (body != last)
			send(last = body);
	}

	static char spd(double v, int max) { return (char)std::clamp((int)std::ceil(std::abs(v) * max), 1, max); }
	static QByteArray cmd(std::initializer_list<int> b)
	{
		QByteArray a;
		for (int c : b)
			a.append((char)c);
		return a;
	}
	// Variable-speed zoom/focus byte: 0 = stop, 0x2p = tele/far, 0x3p = wide/near
	static int vari(double v) { return v == 0 ? 0 : (v > 0 ? 0x20 : 0x30) | (spd(v, 8) - 1); }

public:
	Visca(const QJsonObject &c, QObject *parent) : Camera(c, parent), sony(c["type"] == "visca-udp")
	{
		if (c["type"] == "visca-serial") {
			addr = (char)(0x80 + std::clamp(c["address"].toInt(1), 1, 7));
			if (!(serialOpen = serial.open(c["serial"].toString(), c["baud"].toInt(9600))))
				blog(LOG_WARNING, "[drone] could not open serial port '%s'",
				     qUtf8Printable(c["serial"].toString()));
			return;
		}
		if (c["type"] == "visca-tcp")
			sock = new QTcpSocket(this);
		else
			sock = new QUdpSocket(this);
		connect(sock, &QIODevice::readyRead, this, [this] {
			sock->readAll();
			if (auto reply = std::exchange(onReply, nullptr))
				reply();
		});
	}

	void move(double p, double t) override
	{
		sendIf(lastMove, cmd({1, 6, 1, spd(p, 0x18), spd(t, 0x14),
				      p < 0   ? 1
				      : p > 0 ? 2
					      : 3,
				      t > 0   ? 1
				      : t < 0 ? 2
					      : 3}));
	}
	void zoom(double v) override { sendIf(lastZoom, cmd({1, 4, 7, vari(v)})); }
	void focus(double v) override { sendIf(lastFocus, cmd({1, 4, 8, vari(v)})); }
	void autoFocus(bool on) override { send(cmd({1, 4, 0x38, on ? 2 : 3})); }
	void onePushFocus() override { send(cmd({1, 4, 0x18, 1})); }
	void preset(int n, bool save) override { send(cmd({1, 4, 0x3f, save ? 1 : 2, n & 0x7f})); }
	void home() override { send(cmd({1, 6, 4})); }
	void probe(std::function<void(bool, int)> done) override
	{
		if (!sock)
			return done(serialOpen, 0); // serial is write-only: report whether the port opened
		auto *clock = new QElapsedTimer;
		clock->start();
		onReply = [=] {
			done(true, (int)clock->elapsed());
			delete clock;
		};
		QTimer::singleShot(1500, this, [=] {
			if (!std::exchange(onReply, nullptr))
				return;
			done(false, 0);
			delete clock;
		});
		send(QByteArray("\x09\x00\x02", 3)); // CAM_VersionInq
	}
};

Camera *createVisca(const QJsonObject &cfg, QObject *parent)
{
	return new Visca(cfg, parent);
}
