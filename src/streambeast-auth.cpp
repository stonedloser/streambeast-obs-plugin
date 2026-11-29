/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "streambeast-auth.hpp"
#include "obs-remote-core.hpp"
#include "switcher-core.hpp"

#include <plugin-support.h>

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <memory>

namespace streambeast {

namespace {

constexpr int kAuthTimeoutMs = 5 * 60 * 1000; // 5 minutes
constexpr int kMaxHttpRequestBytes = 8192;

QByteArray generateRandomBytes(int count)
{
	QByteArray out(count, Qt::Uninitialized);
	auto *rng = QRandomGenerator::system();
	for (int i = 0; i < count; ++i) {
		out[i] = static_cast<char>(rng->bounded(256));
	}
	return out;
}

QString htmlEscape(const QString &in)
{
	QString out = in;
	out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
	out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
	out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
	out.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
	out.replace(QLatin1Char('\''), QStringLiteral("&#39;"));
	return out;
}

} // namespace

StreamBeastAuthClient::StreamBeastAuthClient(QObject *parent)
	: QObject(parent),
	  nam_(new QNetworkAccessManager(this)),
	  timeoutTimer_(new QTimer(this))
{
	timeoutTimer_->setSingleShot(true);
	timeoutTimer_->setInterval(kAuthTimeoutMs);
	connect(timeoutTimer_, &QTimer::timeout, this, &StreamBeastAuthClient::onTimeout);
}

StreamBeastAuthClient::~StreamBeastAuthClient()
{
	cancel();
}

void StreamBeastAuthClient::stopServer()
{
	if (server_) {
		server_->disconnect(this);
		if (server_->isListening()) {
			server_->close();
		}
		server_->deleteLater();
		server_ = nullptr;
	}
}

void StreamBeastAuthClient::abortExchangeReply()
{
	if (exchangeReply_) {
		exchangeReply_->disconnect(this);
		exchangeReply_->abort();
		exchangeReply_->deleteLater();
		exchangeReply_ = nullptr;
	}
}

void StreamBeastAuthClient::cancel()
{
	const bool wasInProgress = inProgress_;
	inProgress_ = false;
	if (timeoutTimer_->isActive()) {
		timeoutTimer_->stop();
	}
	stopServer();
	abortExchangeReply();
	redirectUri_.clear();
	expectedState_.clear();
	codeVerifier_.clear();

	if (wasInProgress) {
		emit statusChanged(QStringLiteral("Sign-in cancelled"));
	}
}

void StreamBeastAuthClient::startLogin(const QString &baseUrl)
{
	cancel();

	baseUrl_ = QString::fromStdString(normalizeApiBaseUrl(baseUrl.toStdString()));

	server_ = new QTcpServer(this);
	connect(server_, &QTcpServer::newConnection, this, &StreamBeastAuthClient::onNewConnection);

	if (!server_->listen(QHostAddress::LocalHost, 0)) {
		const QString err = server_->errorString();
		stopServer();
		emit loginFailed(QStringLiteral("Could not start local callback server: %1").arg(err));
		return;
	}

	const quint16 port = server_->serverPort();
	redirectUri_ = QStringLiteral("http://127.0.0.1:%1/callback").arg(port);
	expectedState_ = QString::fromLatin1(generateRandomBytes(16).toHex());
	codeVerifier_ = QString::fromLatin1(
		generateRandomBytes(32).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));

	const QString codeChallenge =
		QString::fromLatin1(QCryptographicHash::hash(codeVerifier_.toUtf8(), QCryptographicHash::Sha256)
					    .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));

	QUrl authUrl(baseUrl_ + QStringLiteral("/auth/obs-plugin"));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("redirect_uri"), redirectUri_);
	query.addQueryItem(QStringLiteral("state"), expectedState_);
	query.addQueryItem(QStringLiteral("code_challenge"), codeChallenge);
	query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
	authUrl.setQuery(query);

	if (!authUrl.isValid() || authUrl.scheme().isEmpty()) {
		stopServer();
		emit loginFailed(QStringLiteral("Invalid StreamBeast API URL."));
		return;
	}

	if (!QDesktopServices::openUrl(authUrl)) {
		stopServer();
		emit loginFailed(QStringLiteral("Failed to open default web browser."));
		return;
	}

	inProgress_ = true;
	timeoutTimer_->start();
	emit statusChanged(QStringLiteral("Waiting for StreamBeast sign-in in your browser..."));
}

void StreamBeastAuthClient::onTimeout()
{
	if (!inProgress_)
		return;
	inProgress_ = false;
	stopServer();
	abortExchangeReply();
	emit loginFailed(QStringLiteral("Sign-in timed out. Please try again."));
}

void StreamBeastAuthClient::onNewConnection()
{
	if (!server_)
		return;

	while (server_->hasPendingConnections()) {
		QTcpSocket *socket = server_->nextPendingConnection();
		if (!socket)
			continue;

		auto buffer = std::make_shared<QByteArray>();
		auto handled = std::make_shared<bool>(false);

		connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled]() {
			if (*handled)
				return;
			buffer->append(socket->read(kMaxHttpRequestBytes - buffer->size()));
			if (buffer->contains("\r\n\r\n") || buffer->contains("\n\n") ||
			    buffer->size() >= kMaxHttpRequestBytes) {
				*handled = true;
				handleCallbackRequest(socket, *buffer);
			}
		});

		connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
	}
}

void StreamBeastAuthClient::sendHttpHtml(QTcpSocket *socket, int statusCode, const QString &statusText,
					 const QString &title, const QString &message, bool isSuccess)
{
	const QString accent = isSuccess ? QStringLiteral("#53fc18") : QStringLiteral("#ef4444");
	const QString html =
		QStringLiteral("<!doctype html><html><head><meta charset=\"utf-8\">"
			       "<title>%1 - StreamBeast</title>"
			       "<style>"
			       "body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
			       "background:#0C0C0E;color:#FAFAFA;font-family:system-ui,-apple-system,sans-serif;}"
			       ".card{max-width:420px;padding:32px;border-radius:20px;background:#18181B;"
			       "border:1px solid rgba(255,255,255,0.1);text-align:center;"
			       "box-shadow:0 20px 50px rgba(0,0,0,0.5);}"
			       ".dot{width:14px;height:14px;border-radius:50%;background:%2;display:inline-block;"
			       "margin-bottom:12px;}"
			       "h1{margin:0 0 10px;font-size:20px;}"
			       "p{margin:0;color:#A1A1AA;font-size:14px;line-height:1.5;}"
			       "</style></head><body><div class=\"card\">"
			       "<div class=\"dot\"></div><h1>%1</h1><p>%3</p>"
			       "</div></body></html>")
			.arg(htmlEscape(title), accent, htmlEscape(message));

	const QByteArray body = html.toUtf8();
	const QByteArray response = QStringLiteral("HTTP/1.1 %1 %2\r\n"
						   "Content-Type: text/html; charset=utf-8\r\n"
						   "Content-Length: %3\r\n"
						   "Cache-Control: no-store\r\n"
						   "Connection: close\r\n\r\n")
					    .arg(statusCode)
					    .arg(statusText)
					    .arg(body.size())
					    .toUtf8() +
				    body;

	socket->write(response);
	socket->flush();
	socket->disconnectFromHost();
}

void StreamBeastAuthClient::handleCallbackRequest(QTcpSocket *socket, const QByteArray &rawRequest)
{
	const OAuthCallbackParams params = parseOAuthCallbackHttpRequest(rawRequest.toStdString());

	if (!params.isCallbackPath) {
		// Ignore browser secondary requests like /favicon.ico without aborting the flow
		const QByteArray notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
		socket->write(notFound);
		socket->flush();
		socket->disconnectFromHost();
		return;
	}

	const QString state = QString::fromStdString(params.state);
	const QString code = QString::fromStdString(params.code);
	const QString err = QString::fromStdString(params.error);
	const QString errDesc = QString::fromStdString(params.errorDescription);

	if (state.isEmpty() || state != expectedState_) {
		sendHttpHtml(socket, 400, QStringLiteral("Bad Request"), QStringLiteral("Sign-in Failed"),
			     QStringLiteral("State mismatch. Please start sign-in again from OBS."), false);
		inProgress_ = false;
		timeoutTimer_->stop();
		stopServer();
		emit loginFailed(QStringLiteral("OAuth state mismatch. Please try again."));
		return;
	}

	if (!err.isEmpty()) {
		const QString msg = errDesc.isEmpty() ? err : errDesc;
		sendHttpHtml(socket, 200, QStringLiteral("OK"), QStringLiteral("Sign-in Cancelled"),
			     QStringLiteral("You can close this tab and return to OBS Studio."), false);
		inProgress_ = false;
		timeoutTimer_->stop();
		stopServer();
		emit loginFailed(msg);
		return;
	}

	if (code.isEmpty()) {
		sendHttpHtml(socket, 400, QStringLiteral("Bad Request"), QStringLiteral("Sign-in Failed"),
			     QStringLiteral("Missing authorization code. Please try again."), false);
		inProgress_ = false;
		timeoutTimer_->stop();
		stopServer();
		emit loginFailed(QStringLiteral("Missing authorization code from StreamBeast."));
		return;
	}

	sendHttpHtml(socket, 200, QStringLiteral("OK"), QStringLiteral("Connected to OBS Studio!"),
		     QStringLiteral("Your StreamBeast account is linked. You can close this tab "
				    "and return to OBS Studio."),
		     true);

	stopServer();
	emit statusChanged(QStringLiteral("Completing StreamBeast sign-in..."));
	exchangeCode(code);
}

void StreamBeastAuthClient::exchangeCode(const QString &code)
{
	abortExchangeReply();

	const QUrl url(baseUrl_ + QStringLiteral("/api/obs-remote/plugin-auth/exchange"));
	if (!url.isValid() || url.scheme().isEmpty()) {
		inProgress_ = false;
		timeoutTimer_->stop();
		emit loginFailed(QStringLiteral("Invalid StreamBeast API URL."));
		return;
	}

	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	req.setHeader(QNetworkRequest::UserAgentHeader,
		      QStringLiteral("StreamBeast-IRL/%1").arg(QString::fromUtf8(PLUGIN_VERSION)));
	req.setTransferTimeout(10000);

	QJsonObject body;
	body.insert(QStringLiteral("code"), code);
	body.insert(QStringLiteral("redirectUri"), redirectUri_);
	body.insert(QStringLiteral("codeVerifier"), codeVerifier_);

	const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
	QNetworkReply *reply = nam_->post(req, payload);
	exchangeReply_ = reply;

	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		if (exchangeReply_ == reply) {
			exchangeReply_ = nullptr;
		}

		inProgress_ = false;
		timeoutTimer_->stop();

		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QNetworkReply::NetworkError netErr = reply->error();
		const QString netErrStr = reply->errorString();
		const QByteArray raw = reply->readAll();
		reply->deleteLater();

		QJsonParseError parseErr{};
		const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
		const QJsonObject obj = (parseErr.error == QJsonParseError::NoError && doc.isObject()) ? doc.object()
												       : QJsonObject();

		if (netErr != QNetworkReply::NoError || status != 200) {
			const QString serverErr = obj.value(QStringLiteral("error")).toString();
			const QString msg = !serverErr.isEmpty()
						    ? serverErr
						    : QStringLiteral("Sign-in exchange failed (HTTP %1: %2)")
							      .arg(status)
							      .arg(netErrStr);
			emit loginFailed(msg);
			return;
		}

		StreamBeastAuthResult res;
		res.obsRemoteToken = obj.value(QStringLiteral("obsRemoteToken")).toString().trimmed();
		res.streamKey = obj.value(QStringLiteral("streamKey")).toString().trimmed();
		res.username = obj.value(QStringLiteral("username")).toString().trimmed();
		res.uid = obj.value(QStringLiteral("uid")).toString().trimmed();

		if (res.obsRemoteToken.isEmpty()) {
			emit loginFailed(QStringLiteral("StreamBeast did not return an OBS Remote token."));
			return;
		}

		if (res.username.isEmpty()) {
			res.username = QStringLiteral("StreamBeast User");
		}

		emit loginSucceeded(res);
	});
}

} // namespace streambeast
