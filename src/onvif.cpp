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
#include <QAuthenticator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <cmath>

class Onvif : public Camera {
	QNetworkAccessManager net;
	QString device, media, ptz, imaging, profile, video, lastMove, lastFocus;
	double pan = 0, tilt = 0, zm = 0;
	bool busy = false;

	void post(const QString &url, const QString &body, std::function<void(const QString &)> done = nullptr)
	{
		const QString user = cfg["user"].toString().toHtmlEscaped();
		QString security;
		if (!user.isEmpty()) { // WS-Security UsernameToken digest
			QByteArray nonce(16, 0);
			QRandomGenerator::global()->fillRange((quint32 *)nonce.data(), 4);
			const QByteArray created = QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8();
			const QByteArray digest = QCryptographicHash::hash(
				nonce + created + cfg["pass"].toString().toUtf8(), QCryptographicHash::Sha1);
			const QString wss = "http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-";
			security =
				QString("<s:Header><Security xmlns=\"%1wssecurity-secext-1.0.xsd\"><UsernameToken>"
					"<Username>%2</Username>"
					"<Password Type=\"%1username-token-profile-1.0#PasswordDigest\">%3</Password>"
					"<Nonce EncodingType=\"%1soap-message-security-1.0#Base64Binary\">%4</Nonce>"
					"<Created xmlns=\"%1wssecurity-utility-1.0.xsd\">%5</Created>"
					"</UsernameToken></Security></s:Header>")
					.arg(wss, user, digest.toBase64(), nonce.toBase64(), created);
		}
		const QString xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
				    "<s:Envelope xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\""
				    " xmlns:tt=\"http://www.onvif.org/ver10/schema\""
				    " xmlns:tds=\"http://www.onvif.org/ver10/device/wsdl\""
				    " xmlns:trt=\"http://www.onvif.org/ver10/media/wsdl\""
				    " xmlns:tptz=\"http://www.onvif.org/ver20/ptz/wsdl\""
				    " xmlns:timg=\"http://www.onvif.org/ver20/imaging/wsdl\">" +
				    security + "<s:Body>" + body + "</s:Body></s:Envelope>";
		QNetworkRequest req{QUrl(url)};
		req.setHeader(QNetworkRequest::ContentTypeHeader, "application/soap+xml; charset=utf-8");
		req.setTransferTimeout(5000);
		QNetworkReply *reply = net.post(req, xml.toUtf8());
		connect(reply, &QNetworkReply::finished, this, [=] {
			reply->deleteLater();
			if (reply->error() != QNetworkReply::NoError)
				blog(LOG_WARNING, "[drone] ONVIF '%s': %s", qUtf8Printable(name()),
				     qUtf8Printable(reply->errorString()));
			if (done)
				done(QString::fromUtf8(reply->readAll()));
		});
	}

	// Quantise to 0.1 steps to limit the request rate (+ 0.0 turns -0 into 0)
	static double step(double v) { return std::round(v * 10) / 10 + 0.0; }

	static QString find(const QString &xml, const QString &pattern)
	{
		return QRegularExpression(pattern, QRegularExpression::DotMatchesEverythingOption)
			.match(xml)
			.captured(1)
			.trimmed();
	}

	// Discover service URLs, then the first media profile and its video source
	void init()
	{
		if (busy)
			return;
		busy = true;
		post(device, "<tds:GetCapabilities><tds:Category>All</tds:Category></tds:GetCapabilities>",
		     [this](const QString &caps) {
			     if (caps.isEmpty()) { // unreachable; retried on the next command
				     busy = false;
				     return;
			     }
			     auto addr = [&](const QString &svc) {
				     const QString a = find(caps, "<[^>/]*" + svc + ">.*?XAddr>([^<]+)<");
				     return a.isEmpty() ? device : a;
			     };
			     media = addr("Media");
			     ptz = addr("PTZ");
			     imaging = addr("Imaging");
			     post(media, "<trt:GetProfiles/>", [this](const QString &p) {
				     profile = find(p, "Profiles[^>]*token=\"([^\"]+)\"");
				     video = find(p, "SourceToken>([^<]+)<");
				     busy = false;
				     if (profile.isEmpty())
					     blog(LOG_WARNING, "[drone] ONVIF '%s': no media profile found",
						  qUtf8Printable(name()));
			     });
		     });
	}

	void ptzCmd(const QString &op, const QString &args = {})
	{
		if (profile.isEmpty())
			return init();
		post(ptz,
		     QString("<tptz:%1><tptz:ProfileToken>%2</tptz:ProfileToken>%3</tptz:%1>").arg(op, profile, args));
	}

	void imgCmd(const QString &op, const QString &args = {})
	{
		if (video.isEmpty())
			return init();
		post(imaging, QString("<timg:%1><timg:VideoSourceToken>%2</timg:VideoSourceToken>%3</timg:%1>")
				      .arg(op, video, args));
	}

	void drive()
	{
		const QString v =
			QString("<tptz:Velocity><tt:PanTilt x=\"%1\" y=\"%2\"/><tt:Zoom x=\"%3\"/></tptz:Velocity>")
				.arg(pan, 0, 'f', 1)
				.arg(tilt, 0, 'f', 1)
				.arg(zm, 0, 'f', 1);
		if (v == lastMove)
			return;
		lastMove = v;
		if (pan || tilt || zm)
			ptzCmd("ContinuousMove", v);
		else
			ptzCmd("Stop", "<tptz:PanTilt>true</tptz:PanTilt><tptz:Zoom>true</tptz:Zoom>");
	}

public:
	Onvif(const QJsonObject &c, QObject *parent) : Camera(c, parent)
	{
		device =
			QString("http://%1:%2/onvif/device_service").arg(c["host"].toString()).arg(c["port"].toInt(80));
		connect(&net, &QNetworkAccessManager::authenticationRequired, this,
			[this](QNetworkReply *, QAuthenticator *a) {
				a->setUser(cfg["user"].toString());
				a->setPassword(cfg["pass"].toString());
			});
		init();
	}

	void move(double p, double t) override
	{
		pan = step(p);
		tilt = step(t);
		drive();
	}
	void zoom(double v) override
	{
		zm = step(v);
		drive();
	}
	void focus(double v) override
	{
		const QString s = QString::number(v = step(v), 'f', 1);
		if (s == lastFocus)
			return;
		lastFocus = s;
		if (v)
			imgCmd("Move", "<timg:Focus><tt:Continuous><tt:Speed>" + s +
					       "</tt:Speed></tt:Continuous></timg:Focus>");
		else
			imgCmd("Stop");
	}
	void autoFocus(bool on) override
	{
		imgCmd("SetImagingSettings",
		       QString("<timg:ImagingSettings><tt:Focus><tt:AutoFocusMode>%1</tt:AutoFocusMode></tt:Focus>"
			       "</timg:ImagingSettings>")
			       .arg(on ? "AUTO" : "MANUAL"));
	}
	void onePushFocus() override { autoFocus(true); } // ONVIF has no one-push operation
	void preset(int n, bool save) override
	{
		const QString token = QString("<tptz:PresetToken>%1</tptz:PresetToken>").arg(n);
		if (save)
			ptzCmd("SetPreset", QString("<tptz:PresetName>Preset %1</tptz:PresetName>").arg(n) + token);
		else
			ptzCmd("GotoPreset", token);
	}
	void home() override { ptzCmd("GotoHomePosition"); }
	void probe(std::function<void(bool, int)> done) override
	{
		auto *clock = new QElapsedTimer;
		clock->start();
		post(device, "<tds:GetCapabilities><tds:Category>All</tds:Category></tds:GetCapabilities>",
		     [=](const QString &reply) {
			     done(reply.contains("Capabilities"), (int)clock->elapsed());
			     delete clock;
		     });
	}
};

Camera *createOnvif(const QJsonObject &cfg, QObject *parent)
{
	return new Onvif(cfg, parent);
}
