/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include "streambeast-auth.hpp"

#include <QDialog>
#include <QString>
#include <string>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QWidget;

namespace streambeast {

class QrCodeWidget;

struct ObsWebSocketConfig {
	bool configExists = false;
	bool enabled = false;
	int port = 4455;
	std::string password;
};

struct SetupWizardResult {
	bool installSrtSource = true;
	std::string streamKey;
	std::string srtRegionId;

	bool setupBrbScene = true;
	bool setupRandomClips = true;
	std::string clipDirectory;

	bool configureWebSocket = false;
	bool webSocketEnabled = false;
	int webSocketPort = 4455;
	std::string webSocketPassword;
};

class SetupWizardDialog : public QDialog {
	Q_OBJECT

public:
	explicit SetupWizardDialog(StreamBeastAuthClient *authClient, const QString &apiBaseUrl,
				   const QString &accountUsername, const QString &obsRemoteToken,
				   const QString &existingStreamKey, const QString &existingRegionId,
				   const QString &existingClipDir, const ObsWebSocketConfig &existingWebSocket,
				   QWidget *parent = nullptr);
	~SetupWizardDialog() override = default;

	SetupWizardResult resultData() const;

private slots:
	void onSignInButtonClicked();
	void onAuthStatusChanged(const QString &statusText);
	void onAuthLoginSucceeded(const StreamBeastAuthResult &result);
	void onAuthLoginFailed(const QString &errorMessage);
	void onBrowseClipDirClicked();
	void onBackClicked();
	void onNextClicked();
	void updateStepUi();

private:
	enum Step {
		StepSignIn = 0,
		StepSrtLocation,
		StepPhoneSetup,
		StepFallback,
		StepWebSocket,
		StepReview,
		StepCount,
	};

	void buildUi();
	QWidget *buildSignInPage();
	QWidget *buildSrtLocationPage();
	QWidget *buildPhoneSetupPage();
	QWidget *buildFallbackPage();
	QWidget *buildWebSocketPage();
	QWidget *buildReviewPage();
	QWidget *buildSrtPhoneCard(QWidget *parent);
	QWidget *buildObsRemotePhoneCard(QWidget *parent);

	void goToStep(int step);
	bool isSignedIn() const;
	QString selectedRegionId() const;
	QString obsRemotePhoneUrl() const;

	void refreshAccountStepUi(const QString &overrideStatus = QString(), bool isError = false);
	void refreshSrtInfoUi();
	void refreshSrtQrUi();
	void refreshFallbackWarnings();
	void refreshReviewUi();
	void copyToClipboardWithFeedback(const QString &text, QPushButton *btn);

	StreamBeastAuthClient *authClient_ = nullptr;
	QString apiBaseUrl_;
	QString accountUsername_;
	QString obsRemoteToken_;
	QString streamKey_;
	QString initialRegionId_;
	QString clipDirectory_;
	ObsWebSocketConfig initialWebSocket_;

	// Frame / navigation
	QListWidget *stepList_ = nullptr;
	QLabel *stepTitleLabel_ = nullptr;
	QLabel *stepSubtitleLabel_ = nullptr;
	QStackedWidget *stack_ = nullptr;
	QPushButton *backBtn_ = nullptr;
	QPushButton *nextBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;

	// Sign in
	QLabel *authStatusLabel_ = nullptr;
	QLabel *authDetailLabel_ = nullptr;
	QPushButton *authSignInBtn_ = nullptr;

	// SRT location
	QButtonGroup *regionGroup_ = nullptr;
	QCheckBox *installSrtCheck_ = nullptr;
	QLabel *srtSourceSummaryLabel_ = nullptr;
	QLabel *missingKeyWarningLabel_ = nullptr;

	// Phone setup — SRT camera app
	QButtonGroup *qrModeGroup_ = nullptr;
	QrCodeWidget *srtQr_ = nullptr;
	QPushButton *showSrtQrBtn_ = nullptr;
	QLabel *srtQrCaptionLabel_ = nullptr;
	QLineEdit *srtUrlEdit_ = nullptr;
	QPushButton *copySrtUrlBtn_ = nullptr;
	QLineEdit *streamIdEdit_ = nullptr;
	QPushButton *showStreamIdBtn_ = nullptr;
	QPushButton *copyStreamIdBtn_ = nullptr;
	QLabel *phoneRegionLabel_ = nullptr;

	// Phone setup — OBS Remote
	QrCodeWidget *remoteQr_ = nullptr;
	QLineEdit *remoteUrlEdit_ = nullptr;
	QPushButton *copyRemoteUrlBtn_ = nullptr;

	// Fallback / BRB & Random Clip Player
	QCheckBox *setupBrbCheck_ = nullptr;
	QWidget *brbOptionsContainer_ = nullptr;
	QCheckBox *setupRandomClipsCheck_ = nullptr;
	QWidget *clipFolderContainer_ = nullptr;
	QLineEdit *clipDirEdit_ = nullptr;
	QPushButton *browseClipDirBtn_ = nullptr;
	QLabel *clipWarningLabel_ = nullptr;

	// WebSocket Server
	QCheckBox *wsEnabledCheck_ = nullptr;
	QWidget *wsOptionsContainer_ = nullptr;
	QSpinBox *wsPortSpin_ = nullptr;
	QLineEdit *wsPasswordEdit_ = nullptr;
	QPushButton *wsShowPassBtn_ = nullptr;
	QPushButton *wsGenPassBtn_ = nullptr;

	// Review
	QLabel *reviewLabel_ = nullptr;
};

} // namespace streambeast
