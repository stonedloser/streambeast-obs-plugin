/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTcpSocket;
class QTimer;

namespace streambeast {

struct StreamBeastAuthResult {
	QString obsRemoteToken;
	QString streamKey;
	QString username;
	QString uid;
};

class StreamBeastAuthClient : public QObject {
	Q_OBJECT

public:
	explicit StreamBeastAuthClient(QObject *parent = nullptr);
	~StreamBeastAuthClient() override;

	void startLogin(const QString &baseUrl);
	void cancel();
	bool isInProgress() const { return inProgress_; }

signals:
	void statusChanged(const QString &statusText);
	void loginSucceeded(const StreamBeastAuthResult &result);
	void loginFailed(const QString &errorMessage);

private slots:
	void onNewConnection();
	void onTimeout();

private:
	void stopServer();
	void abortExchangeReply();
	void handleCallbackRequest(QTcpSocket *socket, const QByteArray &rawRequest);
	void sendHttpHtml(QTcpSocket *socket, int statusCode, const QString &statusText,
			  const QString &title, const QString &message, bool isSuccess);
	void exchangeCode(const QString &code);

	QNetworkAccessManager *nam_ = nullptr;
	QTcpServer *server_ = nullptr;
	QTimer *timeoutTimer_ = nullptr;
	QNetworkReply *exchangeReply_ = nullptr;

	bool inProgress_ = false;
	QString baseUrl_ = QStringLiteral("https://streambeast.app");
	QString redirectUri_;
	QString expectedState_;
	QString codeVerifier_;
};

} // namespace streambeast
