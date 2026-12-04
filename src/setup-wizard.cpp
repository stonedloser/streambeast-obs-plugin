/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "setup-wizard.hpp"

#include "brand-theme.hpp"
#include "qr-code-widget.hpp"
#include "switcher-core.hpp"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace streambeast {

namespace {

enum SrtQrMode {
	QrServerUrl = 0,
	QrStreamId = 1,
	QrFullUrl = 2,
};

struct StepInfo {
	const char *navLabel;
	const char *title;
	const char *subtitle;
};

constexpr StepInfo kSteps[] = {
	{"Sign in", "Sign in to StreamBeast", "Links OBS Remote and fetches your SRT Bridge stream key automatically."},
	{"SRT location", "Choose your SRT location",
	 "Pick the StreamBeast server closest to where you'll be streaming from."},
	{"Phone setup", "Set up your phone",
	 "Scan the QR codes with your phone camera to fill in your camera app and open OBS "
	 "Remote."},
	{"BRB scene", "Fallback / BRB scene", "What viewers see while your mobile connection is down."},
	{"WebSocket", "OBS WebSocket Server",
	 "Activate OBS's built-in WebSocket server and configure its port and password."},
	{"Review", "Review & apply", "Check what will be created in OBS, then click Finish."},
};

QLabel *makeHintLabel(const QString &text, QWidget *parent)
{
	auto *label = new QLabel(text, parent);
	label->setWordWrap(true);
	label->setTextFormat(Qt::RichText);
	label->setStyleSheet(QStringLiteral("QLabel { color: #a1a1aa; font-size: 11px; }"));
	return label;
}

QLabel *makeWarningLabel(const QString &text, QWidget *parent)
{
	auto *label = new QLabel(text, parent);
	label->setWordWrap(true);
	label->setTextFormat(Qt::RichText);
	label->setOpenExternalLinks(true);
	label->setStyleSheet(QStringLiteral("QLabel { color: #facc15; font-size: 11px; }"));
	return label;
}

} // namespace

SetupWizardDialog::SetupWizardDialog(StreamBeastAuthClient *authClient, const QString &apiBaseUrl,
				     const QString &accountUsername, const QString &obsRemoteToken,
				     const QString &existingStreamKey, const QString &existingRegionId,
				     const QString &existingClipDir, const ObsWebSocketConfig &existingWebSocket,
				     QWidget *parent)
	: QDialog(parent),
	  authClient_(authClient),
	  apiBaseUrl_(QString::fromStdString(normalizeApiBaseUrl(apiBaseUrl.toStdString()))),
	  accountUsername_(accountUsername.trimmed()),
	  obsRemoteToken_(obsRemoteToken.trimmed()),
	  streamKey_(existingStreamKey.trimmed()),
	  initialRegionId_(existingRegionId.trimmed()),
	  clipDirectory_(existingClipDir.trimmed()),
	  initialWebSocket_(existingWebSocket)
{
	setObjectName(QStringLiteral("streambeastWizard"));
	setWindowTitle(QStringLiteral("StreamBeast IRL — Setup Wizard"));
	setWindowIcon(brandAppIcon());
	setStyleSheet(brandStylesheet());
	setMinimumSize(820, 580);
	setModal(true);

	buildUi();

	if (authClient_) {
		connect(authClient_, &StreamBeastAuthClient::statusChanged, this,
			&SetupWizardDialog::onAuthStatusChanged);
		connect(authClient_, &StreamBeastAuthClient::loginSucceeded, this,
			&SetupWizardDialog::onAuthLoginSucceeded);
		connect(authClient_, &StreamBeastAuthClient::loginFailed, this, &SetupWizardDialog::onAuthLoginFailed);
	}

	refreshAccountStepUi();
	refreshSrtInfoUi();
	refreshFallbackWarnings();

	// Returning users who are already signed in jump straight to the SRT step.
	goToStep(isSignedIn() ? StepSrtLocation : StepSignIn);
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void SetupWizardDialog::buildUi()
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	auto *body = new QHBoxLayout();
	body->setContentsMargins(0, 0, 0, 0);
	body->setSpacing(0);

	// Left: brand header + clickable step list
	auto *sidebar = new QFrame(this);
	sidebar->setFixedWidth(196);
	sidebar->setStyleSheet(
		QStringLiteral("QFrame { background-color: #18181B; border-right: 1px solid #27272A; }"));
	auto *sidebarLayout = new QVBoxLayout(sidebar);
	sidebarLayout->setContentsMargins(10, 14, 10, 12);
	sidebarLayout->setSpacing(10);

	auto *brandRow = new QHBoxLayout();
	brandRow->setContentsMargins(4, 0, 4, 4);
	brandRow->setSpacing(8);
	brandRow->addWidget(makeBrandLogoLabel(28, sidebar));
	auto *brandLabel = new QLabel(brandWordmarkHtml(), sidebar);
	brandLabel->setTextFormat(Qt::RichText);
	brandLabel->setStyleSheet(QStringLiteral("QLabel { font-size: 14px; border: none; }"));
	brandRow->addWidget(brandLabel, 1);
	sidebarLayout->addLayout(brandRow);

	stepList_ = new QListWidget(sidebar);
	stepList_->setFrameShape(QFrame::NoFrame);
	stepList_->setFocusPolicy(Qt::NoFocus);
	stepList_->setStyleSheet(
		QStringLiteral("QListWidget { background: transparent; border: none; padding: 2px 0; }"
			       "QListWidget::item { padding: 9px 10px; border-radius: 6px; margin-bottom: 3px; "
			       "color: #A1A1AA; font-weight: 600; }"
			       "QListWidget::item:hover { background: #27272A; color: #FAFAFA; }"
			       "QListWidget::item:selected { background: #FF5E1A; color: #FAFAFA; font-weight: 700; }"
			       "QListWidget::item:disabled { color: #52525B; }"));
	for (int i = 0; i < StepCount; ++i) {
		stepList_->addItem(QString::fromUtf8(kSteps[i].navLabel));
	}
	connect(stepList_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row >= 0 && stack_ && row != stack_->currentIndex()) {
			goToStep(row);
		}
	});
	sidebarLayout->addWidget(stepList_, 1);
	body->addWidget(sidebar);

	// Right: title + page content
	auto *content = new QVBoxLayout();
	content->setContentsMargins(20, 18, 20, 12);
	content->setSpacing(4);

	stepTitleLabel_ = new QLabel(this);
	stepTitleLabel_->setStyleSheet(QStringLiteral("QLabel { font-size: 17px; font-weight: 700; }"));
	content->addWidget(stepTitleLabel_);

	stepSubtitleLabel_ = new QLabel(this);
	stepSubtitleLabel_->setWordWrap(true);
	stepSubtitleLabel_->setStyleSheet(QStringLiteral("QLabel { color: #a1a1aa; }"));
	content->addWidget(stepSubtitleLabel_);
	content->addSpacing(10);

	stack_ = new QStackedWidget(this);
	stack_->addWidget(buildSignInPage());
	stack_->addWidget(buildSrtLocationPage());
	stack_->addWidget(buildPhoneSetupPage());
	stack_->addWidget(buildFallbackPage());
	stack_->addWidget(buildWebSocketPage());
	stack_->addWidget(buildReviewPage());
	content->addWidget(stack_, 1);

	body->addLayout(content, 1);
	root->addLayout(body, 1);

	auto *divider = new QFrame(this);
	divider->setFrameShape(QFrame::HLine);
	divider->setFrameShadow(QFrame::Sunken);
	root->addWidget(divider);

	auto *navRow = new QHBoxLayout();
	navRow->setContentsMargins(16, 10, 16, 12);
	cancelBtn_ = new QPushButton(QStringLiteral("Cancel"), this);
	backBtn_ = new QPushButton(QStringLiteral("Back"), this);
	nextBtn_ = new QPushButton(QStringLiteral("Next"), this);
	nextBtn_->setProperty("brandRole", QStringLiteral("primary"));
	nextBtn_->setDefault(true);
	nextBtn_->setMinimumWidth(150);

	connect(cancelBtn_, &QPushButton::clicked, this, [this]() {
		if (authClient_ && authClient_->isInProgress()) {
			authClient_->cancel();
		}
		reject();
	});
	connect(backBtn_, &QPushButton::clicked, this, &SetupWizardDialog::onBackClicked);
	connect(nextBtn_, &QPushButton::clicked, this, &SetupWizardDialog::onNextClicked);

	navRow->addWidget(cancelBtn_);
	navRow->addStretch(1);
	navRow->addWidget(backBtn_);
	navRow->addWidget(nextBtn_);
	root->addLayout(navRow);
}

// ---------------------------------------------------------------------------
// Step 1: Sign in
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildSignInPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	auto *card = new QGroupBox(QStringLiteral("StreamBeast Account"), page);
	auto *cardLayout = new QVBoxLayout(card);
	cardLayout->setSpacing(8);

	authStatusLabel_ = new QLabel(card);
	authStatusLabel_->setWordWrap(true);
	cardLayout->addWidget(authStatusLabel_);

	authDetailLabel_ = new QLabel(card);
	authDetailLabel_->setWordWrap(true);
	authDetailLabel_->setStyleSheet(QStringLiteral("QLabel { font-size: 11px; color: #a1a1aa; }"));
	cardLayout->addWidget(authDetailLabel_);

	authSignInBtn_ = new QPushButton(QStringLiteral("Sign in with StreamBeast"), card);
	authSignInBtn_->setProperty("brandRole", QStringLiteral("primary"));
	authSignInBtn_->setMinimumHeight(36);
	connect(authSignInBtn_, &QPushButton::clicked, this, &SetupWizardDialog::onSignInButtonClicked);
	cardLayout->addWidget(authSignInBtn_);

	layout->addWidget(card);
	layout->addWidget(
		makeHintLabel(QStringLiteral("Your browser will open streambeast.app. After signing in, come back "
					     "here — the wizard continues automatically."),
			      page));
	layout->addStretch(1);
	return page;
}

// ---------------------------------------------------------------------------
// Step 2: SRT location
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildSrtLocationPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	auto *regionBox = new QGroupBox(QStringLiteral("SRT Server Location"), page);
	auto *regionLayout = new QVBoxLayout(regionBox);
	regionLayout->setSpacing(8);

	regionGroup_ = new QButtonGroup(this);
	const SrtIngestRegion initial = findSrtIngestRegion(initialRegionId_.toStdString());
	const auto &regions = srtIngestRegions();
	for (int i = 0; i < static_cast<int>(regions.size()); ++i) {
		const auto &region = regions[static_cast<size_t>(i)];
		auto *radio = new QRadioButton(
			QStringLiteral("%1  —  %2").arg(QString::fromUtf8(region.label), QString::fromUtf8(region.host)),
			regionBox);
		radio->setChecked(QString::fromUtf8(region.id) == QString::fromUtf8(initial.id));
		regionGroup_->addButton(radio, i);
		regionLayout->addWidget(radio);
	}
	connect(regionGroup_, &QButtonGroup::idToggled, this, [this](int, bool checked) {
		if (checked) {
			refreshSrtInfoUi();
		}
	});
	regionLayout->addWidget(
		makeHintLabel(QStringLiteral("Your phone and OBS must use the <b>same</b> location. Pick the one "
					     "closest to where you'll be streaming from for the lowest latency."),
			      regionBox));
	layout->addWidget(regionBox);

	auto *obsBox = new QGroupBox(QStringLiteral("OBS Scene"), page);
	auto *obsLayout = new QVBoxLayout(obsBox);
	obsLayout->setSpacing(8);

	installSrtCheck_ = new QCheckBox(QStringLiteral("Create the IRL scene and SRT Media Source for me"), obsBox);
	installSrtCheck_->setChecked(true);
	connect(installSrtCheck_, &QCheckBox::toggled, this, [this](bool) { refreshSrtInfoUi(); });
	obsLayout->addWidget(installSrtCheck_);

	srtSourceSummaryLabel_ = makeHintLabel(QString(), obsBox);
	obsLayout->addWidget(srtSourceSummaryLabel_);
	layout->addWidget(obsBox);

	missingKeyWarningLabel_ =
		makeWarningLabel(QStringLiteral("No SRT Bridge stream key was found on your StreamBeast account yet. "
						"Generate one at <a href=\"https://streambeast.app/tools/irl-obs\" "
						"style=\"color:#facc15;\">streambeast.app/tools/irl-obs</a>, then go "
						"back to <b>Sign in</b> and sign in again."),
				 page);
	missingKeyWarningLabel_->setVisible(false);
	layout->addWidget(missingKeyWarningLabel_);

	layout->addStretch(1);
	return page;
}

// ---------------------------------------------------------------------------
// Step 3: Phone setup (SRT camera app + OBS Remote)
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildPhoneSetupPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QHBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(12);

	layout->addWidget(buildSrtPhoneCard(page), 3);
	layout->addWidget(buildObsRemotePhoneCard(page), 2);
	return page;
}

QWidget *SetupWizardDialog::buildSrtPhoneCard(QWidget *parent)
{
	auto *box = new QGroupBox(QStringLiteral("1. Camera app (IRL Pro, Larix, Moblin)"), parent);
	auto *layout = new QVBoxLayout(box);
	layout->setSpacing(8);

	phoneRegionLabel_ = makeHintLabel(QString(), box);
	layout->addWidget(phoneRegionLabel_);

	// QR content selector (segmented buttons)
	auto *modeRow = new QHBoxLayout();
	modeRow->setSpacing(4);
	qrModeGroup_ = new QButtonGroup(this);
	qrModeGroup_->setExclusive(true);
	const struct {
		int id;
		const char *label;
		const char *tip;
	} modes[] = {
		{QrServerUrl, "Server URL", "Paste into the URL field (IRL Pro)"},
		{QrStreamId, "Stream ID", "Paste into the streamid field (IRL Pro)"},
		{QrFullUrl, "Full URL", "Single URL incl. stream ID (Larix, Moblin)"},
	};
	for (const auto &mode : modes) {
		auto *btn = new QPushButton(QString::fromUtf8(mode.label), box);
		btn->setCheckable(true);
		btn->setToolTip(QString::fromUtf8(mode.tip));
		btn->setChecked(mode.id == QrServerUrl);
		qrModeGroup_->addButton(btn, mode.id);
		modeRow->addWidget(btn, 1);
	}
	connect(qrModeGroup_, &QButtonGroup::idToggled, this, [this](int, bool checked) {
		if (checked) {
			if (showSrtQrBtn_) {
				showSrtQrBtn_->setChecked(false);
			}
			refreshSrtQrUi();
		}
	});
	layout->addLayout(modeRow);

	auto *qrRow = new QHBoxLayout();
	qrRow->addStretch(1);
	srtQr_ = new QrCodeWidget(box);
	srtQr_->setFixedSize(190, 190);
	srtQr_->setConcealedText(QStringLiteral("Contains your private stream key.\n\nClick to show QR code"));
	srtQr_->setPlaceholderText(QStringLiteral("No stream key yet"));
	qrRow->addWidget(srtQr_);
	qrRow->addStretch(1);
	layout->addLayout(qrRow);

	srtQrCaptionLabel_ = new QLabel(box);
	srtQrCaptionLabel_->setAlignment(Qt::AlignCenter);
	srtQrCaptionLabel_->setWordWrap(true);
	srtQrCaptionLabel_->setStyleSheet(QStringLiteral("QLabel { font-size: 11px; }"));
	layout->addWidget(srtQrCaptionLabel_);

	showSrtQrBtn_ = new QPushButton(QStringLiteral("Show QR code"), box);
	showSrtQrBtn_->setCheckable(true);
	connect(showSrtQrBtn_, &QPushButton::toggled, this, [this](bool) { refreshSrtQrUi(); });
	connect(srtQr_, &QrCodeWidget::revealRequested, this, [this]() { showSrtQrBtn_->setChecked(true); });
	layout->addWidget(showSrtQrBtn_, 0, Qt::AlignHCenter);

	// Manual copy fallback
	auto *credsForm = new QFormLayout();
	credsForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
	credsForm->setSpacing(6);

	auto *srtRow = new QHBoxLayout();
	srtUrlEdit_ = new QLineEdit(box);
	srtUrlEdit_->setReadOnly(true);
	copySrtUrlBtn_ = new QPushButton(QStringLiteral("Copy"), box);
	connect(copySrtUrlBtn_, &QPushButton::clicked, this,
		[this]() { copyToClipboardWithFeedback(srtUrlEdit_->text(), copySrtUrlBtn_); });
	srtRow->addWidget(srtUrlEdit_, 1);
	srtRow->addWidget(copySrtUrlBtn_);
	credsForm->addRow(QStringLiteral("URL:"), srtRow);

	auto *idRow = new QHBoxLayout();
	streamIdEdit_ = new QLineEdit(box);
	streamIdEdit_->setReadOnly(true);
	streamIdEdit_->setEchoMode(QLineEdit::Password);
	streamIdEdit_->setPlaceholderText(QStringLiteral("publish:<your-stream-key>"));
	showStreamIdBtn_ = new QPushButton(QStringLiteral("Show"), box);
	showStreamIdBtn_->setCheckable(true);
	connect(showStreamIdBtn_, &QPushButton::toggled, this, [this](bool shown) {
		streamIdEdit_->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
		showStreamIdBtn_->setText(shown ? QStringLiteral("Hide") : QStringLiteral("Show"));
	});
	copyStreamIdBtn_ = new QPushButton(QStringLiteral("Copy"), box);
	connect(copyStreamIdBtn_, &QPushButton::clicked, this, [this]() {
		if (!streamIdEdit_->text().isEmpty()) {
			copyToClipboardWithFeedback(streamIdEdit_->text(), copyStreamIdBtn_);
		}
	});
	idRow->addWidget(streamIdEdit_, 1);
	idRow->addWidget(showStreamIdBtn_);
	idRow->addWidget(copyStreamIdBtn_);
	credsForm->addRow(QStringLiteral("streamid:"), idRow);
	layout->addLayout(credsForm);

	layout->addWidget(
		makeHintLabel(QStringLiteral("<b>IRL Pro:</b> Settings &rarr; Connections &rarr; New Connection, "
					     "name it <i>StreamBeast IRL</i>. Scan <b>Server URL</b> into "
					     "<i>URL</i>, then <b>Stream ID</b> into <i>streamid</i>.<br>"
					     "<b>Larix / Moblin:</b> scan <b>Full URL</b> into the connection URL."),
			      box));
	layout->addStretch(1);
	return box;
}

QWidget *SetupWizardDialog::buildObsRemotePhoneCard(QWidget *parent)
{
	auto *box = new QGroupBox(QStringLiteral("2. OBS Remote"), parent);
	auto *layout = new QVBoxLayout(box);
	layout->setSpacing(8);

	layout->addWidget(
		makeHintLabel(QStringLiteral("Switch scenes, start/stop the stream and control audio from your "
					     "phone."),
			      box));

	auto *qrRow = new QHBoxLayout();
	qrRow->addStretch(1);
	remoteQr_ = new QrCodeWidget(box);
	remoteQr_->setFixedSize(170, 170);
	remoteQr_->setPayload(obsRemotePhoneUrl());
	qrRow->addWidget(remoteQr_);
	qrRow->addStretch(1);
	layout->addLayout(qrRow);

	auto *caption = new QLabel(QStringLiteral("Scan with your phone camera"), box);
	caption->setAlignment(Qt::AlignCenter);
	caption->setStyleSheet(QStringLiteral("QLabel { font-size: 11px; }"));
	layout->addWidget(caption);

	auto *urlRow = new QHBoxLayout();
	remoteUrlEdit_ = new QLineEdit(obsRemotePhoneUrl(), box);
	remoteUrlEdit_->setReadOnly(true);
	copyRemoteUrlBtn_ = new QPushButton(QStringLiteral("Copy"), box);
	connect(copyRemoteUrlBtn_, &QPushButton::clicked, this,
		[this]() { copyToClipboardWithFeedback(remoteUrlEdit_->text(), copyRemoteUrlBtn_); });
	auto *openBtn = new QPushButton(QStringLiteral("Open"), box);
	openBtn->setToolTip(QStringLiteral("Open OBS Remote in your browser"));
	connect(openBtn, &QPushButton::clicked, this,
		[this]() { QDesktopServices::openUrl(QUrl(obsRemotePhoneUrl())); });
	urlRow->addWidget(copyRemoteUrlBtn_, 1);
	urlRow->addWidget(openBtn, 1);
	layout->addWidget(remoteUrlEdit_);
	layout->addLayout(urlRow);

	layout->addWidget(
		makeHintLabel(QStringLiteral("Sign in on your phone with the same StreamBeast account. OBS Remote is "
					     "turned on in this plugin automatically after you finish."),
			      box));
	layout->addStretch(1);
	return box;
}

// ---------------------------------------------------------------------------
// Step 4: Fallback / BRB
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildFallbackPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	auto *box = new QGroupBox(QStringLiteral("Fallback / BRB"), page);
	auto *boxLayout = new QVBoxLayout(box);
	boxLayout->setSpacing(8);

	setupBrbCheck_ = new QCheckBox(QStringLiteral("Create a \"BRB\" scene and switch to it when "
						      "my connection drops"),
				       box);
	setupBrbCheck_->setChecked(true);
	connect(setupBrbCheck_, &QCheckBox::toggled, this, [this](bool checked) {
		brbOptionsContainer_->setEnabled(checked);
		refreshFallbackWarnings();
	});
	boxLayout->addWidget(setupBrbCheck_);

	brbOptionsContainer_ = new QWidget(box);
	auto *brbLayout = new QVBoxLayout(brbOptionsContainer_);
	brbLayout->setContentsMargins(22, 0, 0, 0);
	brbLayout->setSpacing(8);

	setupRandomClipsCheck_ =
		new QCheckBox(QStringLiteral("Play random video clips on the BRB scene"), brbOptionsContainer_);
	setupRandomClipsCheck_->setChecked(true);
	connect(setupRandomClipsCheck_, &QCheckBox::toggled, this, [this](bool checked) {
		clipFolderContainer_->setEnabled(checked);
		refreshFallbackWarnings();
	});
	brbLayout->addWidget(setupRandomClipsCheck_);

	clipFolderContainer_ = new QWidget(brbOptionsContainer_);
	auto *folderLayout = new QVBoxLayout(clipFolderContainer_);
	folderLayout->setContentsMargins(22, 0, 0, 0);
	folderLayout->setSpacing(6);

	auto *dirRow = new QHBoxLayout();
	clipDirEdit_ = new QLineEdit(clipDirectory_, clipFolderContainer_);
	clipDirEdit_->setPlaceholderText(QStringLiteral("Folder with your video clips"));
	connect(clipDirEdit_, &QLineEdit::textChanged, this, [this](const QString &) { refreshFallbackWarnings(); });
	browseClipDirBtn_ = new QPushButton(QStringLiteral("Browse..."), clipFolderContainer_);
	connect(browseClipDirBtn_, &QPushButton::clicked, this, &SetupWizardDialog::onBrowseClipDirClicked);
	dirRow->addWidget(clipDirEdit_, 1);
	dirRow->addWidget(browseClipDirBtn_);
	folderLayout->addLayout(dirRow);

	clipWarningLabel_ = makeWarningLabel(QString(), clipFolderContainer_);
	folderLayout->addWidget(clipWarningLabel_);

	folderLayout->addWidget(
		makeHintLabel(QStringLiteral("Supports .mp4, .mkv, .mov, .webm, .flv, .ts and more. Clips shuffle "
					     "without repeating."),
			      clipFolderContainer_));

	brbLayout->addWidget(clipFolderContainer_);
	boxLayout->addWidget(brbOptionsContainer_);
	layout->addWidget(box);
	layout->addStretch(1);
	return page;
}

// ---------------------------------------------------------------------------
// Step 5: OBS WebSocket Server
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildWebSocketPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	auto *box = new QGroupBox(QStringLiteral("OBS WebSocket Server"), page);
	auto *boxLayout = new QVBoxLayout(box);
	boxLayout->setSpacing(10);

	wsEnabledCheck_ = new QCheckBox(QStringLiteral("Enable WebSocket Server"), box);
	wsEnabledCheck_->setChecked(initialWebSocket_.enabled);
	boxLayout->addWidget(wsEnabledCheck_);

	wsOptionsContainer_ = new QWidget(box);
	auto *form = new QFormLayout(wsOptionsContainer_);
	form->setContentsMargins(20, 4, 0, 4);
	form->setSpacing(8);

	wsPortSpin_ = new QSpinBox(wsOptionsContainer_);
	wsPortSpin_->setRange(1, 65535);
	wsPortSpin_->setValue(initialWebSocket_.port > 0 ? initialWebSocket_.port : 4455);
	form->addRow(QStringLiteral("Server Port:"), wsPortSpin_);

	auto *passRow = new QHBoxLayout();
	passRow->setSpacing(6);
	wsPasswordEdit_ = new QLineEdit(wsOptionsContainer_);
	wsPasswordEdit_->setEchoMode(QLineEdit::Password);
	wsPasswordEdit_->setPlaceholderText(QStringLiteral("Enter server password (leave blank to disable auth)"));
	wsPasswordEdit_->setText(QString::fromStdString(initialWebSocket_.password));

	wsShowPassBtn_ = new QPushButton(QStringLiteral("Show"), wsOptionsContainer_);
	wsShowPassBtn_->setCheckable(true);
	connect(wsShowPassBtn_, &QPushButton::toggled, this, [this](bool shown) {
		wsPasswordEdit_->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
		wsShowPassBtn_->setText(shown ? QStringLiteral("Hide") : QStringLiteral("Show"));
	});

	wsGenPassBtn_ = new QPushButton(QStringLiteral("Generate"), wsOptionsContainer_);
	wsGenPassBtn_->setToolTip(QStringLiteral("Generate a random 16-character WebSocket password"));
	connect(wsGenPassBtn_, &QPushButton::clicked, this, [this]() {
		static const char kChars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
		constexpr int kLen = 16;
		QString generated;
		generated.reserve(kLen);
		auto *rng = QRandomGenerator::global();
		for (int i = 0; i < kLen; ++i) {
			generated.append(QChar::fromLatin1(kChars[rng->bounded(static_cast<int>(sizeof(kChars) - 1))]));
		}
		wsPasswordEdit_->setText(generated);
		wsShowPassBtn_->setChecked(true);
	});

	passRow->addWidget(wsPasswordEdit_, 1);
	passRow->addWidget(wsShowPassBtn_);
	passRow->addWidget(wsGenPassBtn_);
	form->addRow(QStringLiteral("Server Password:"), passRow);

	wsOptionsContainer_->setEnabled(wsEnabledCheck_->isChecked());
	connect(wsEnabledCheck_, &QCheckBox::toggled, wsOptionsContainer_, &QWidget::setEnabled);

	boxLayout->addWidget(wsOptionsContainer_);
	layout->addWidget(box);

	layout->addWidget(makeHintLabel(
		QStringLiteral("Saves to OBS's built-in WebSocket config (<b>obs-websocket/config.json</b>) and "
			       "automatically syncs your port &amp; encrypted password to your StreamBeast account. "
			       "Authentication is enabled automatically whenever a password is set."),
		page));

	layout->addWidget(makeWarningLabel(
		QStringLiteral("Note: Restart OBS Studio after finishing the wizard for WebSocket Server changes to "
			       "take effect. You can also view them anytime under <b>Tools &rarr; WebSocket Server "
			       "Settings</b>."),
		page));

	layout->addStretch(1);
	return page;
}

// ---------------------------------------------------------------------------
// Step 6: Review
// ---------------------------------------------------------------------------

QWidget *SetupWizardDialog::buildReviewPage()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	auto *box = new QGroupBox(QStringLiteral("When you click Finish && Apply"), page);
	auto *boxLayout = new QVBoxLayout(box);
	reviewLabel_ = new QLabel(box);
	reviewLabel_->setWordWrap(true);
	reviewLabel_->setTextFormat(Qt::RichText);
	reviewLabel_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	boxLayout->addWidget(reviewLabel_);
	layout->addWidget(box);

	layout->addWidget(
		makeHintLabel(QStringLiteral("Click any step on the left to change it. Existing scenes and sources "
					     "with the same names are updated, not duplicated."),
			      page));
	layout->addStretch(1);
	return page;
}

// ---------------------------------------------------------------------------
// State helpers
// ---------------------------------------------------------------------------

bool SetupWizardDialog::isSignedIn() const
{
	return !accountUsername_.isEmpty() && !obsRemoteToken_.isEmpty();
}

QString SetupWizardDialog::selectedRegionId() const
{
	const auto &regions = srtIngestRegions();
	const int id = regionGroup_ ? regionGroup_->checkedId() : -1;
	if (id >= 0 && id < static_cast<int>(regions.size())) {
		return QString::fromUtf8(regions[static_cast<size_t>(id)].id);
	}
	return QString::fromUtf8(findSrtIngestRegion(initialRegionId_.toStdString()).id);
}

QString SetupWizardDialog::obsRemotePhoneUrl() const
{
	return apiBaseUrl_ + QStringLiteral("/tools/obs-remote");
}

void SetupWizardDialog::refreshAccountStepUi(const QString &overrideStatus, bool isError)
{
	const bool inProgress = authClient_ && authClient_->isInProgress();

	if (inProgress) {
		authStatusLabel_->setText(overrideStatus.isEmpty() ? QStringLiteral("Waiting for browser sign-in...")
								   : overrideStatus);
		authStatusLabel_->setStyleSheet(QStringLiteral("QLabel { color: #facc15; font-weight: 600; }"));
		authDetailLabel_->setText(
			QStringLiteral("Complete sign-in in your web browser, then return to OBS Studio."));
		authSignInBtn_->setText(QStringLiteral("Cancel Sign-In"));
		authSignInBtn_->setVisible(true);
	} else if (isSignedIn()) {
		authStatusLabel_->setText(QStringLiteral("✓ Signed in as %1").arg(accountUsername_));
		authStatusLabel_->setStyleSheet(QStringLiteral("QLabel { color: #4ade80; font-weight: 700; }"));
		authDetailLabel_->setText(
			streamKey_.isEmpty() ? QStringLiteral("OBS Remote is linked, but no SRT Bridge key was found.")
					     : QStringLiteral("OBS Remote and your SRT Bridge key are ready."));
		authSignInBtn_->setText(QStringLiteral("Sign in again"));
		authSignInBtn_->setVisible(true);
	} else {
		if (!overrideStatus.isEmpty()) {
			authStatusLabel_->setText(overrideStatus);
			authStatusLabel_->setStyleSheet(
				isError ? QStringLiteral("QLabel { color: #f87171; font-weight: 600; }") : QString());
		} else {
			authStatusLabel_->setText(QStringLiteral("Not signed in"));
			authStatusLabel_->setStyleSheet(QStringLiteral("QLabel { font-weight: 600; }"));
		}
		authDetailLabel_->setText(QStringLiteral("Sign in to unlock the rest of the setup steps."));
		authSignInBtn_->setText(QStringLiteral("Sign in with StreamBeast"));
		authSignInBtn_->setVisible(true);
	}

	updateStepUi();
}

void SetupWizardDialog::refreshSrtInfoUi()
{
	const bool hasKey = !streamKey_.isEmpty();
	const SrtIngestRegion region = findSrtIngestRegion(selectedRegionId().toStdString());

	srtUrlEdit_->setText(QString::fromStdString(buildSrtServerUrl(region)));
	if (hasKey) {
		streamIdEdit_->setText(QStringLiteral("publish:%1").arg(streamKey_));
	} else {
		streamIdEdit_->clear();
	}
	copyStreamIdBtn_->setEnabled(hasKey);
	showStreamIdBtn_->setEnabled(hasKey);
	missingKeyWarningLabel_->setVisible(!hasKey);

	phoneRegionLabel_->setText(QStringLiteral("Location: <b>%1</b> (change in the "
						  "<i>SRT location</i> step)")
					   .arg(QString::fromUtf8(region.label)));

	const bool install = installSrtCheck_ && installSrtCheck_->isChecked();
	srtSourceSummaryLabel_->setText(
		install ? QStringLiteral("Creates scene <b>IRL</b> with Media Source <b>IRL PRO</b> "
					 "reading from <b>%1</b>, and selects them in Auto Scene.")
				  .arg(QString::fromUtf8(region.host))
			: QStringLiteral("Your existing OBS scenes and sources are left as they are. "
					 "Make sure your SRT Media Source points at <b>%1</b>.")
				  .arg(QString::fromUtf8(region.host)));

	refreshSrtQrUi();
}

void SetupWizardDialog::refreshSrtQrUi()
{
	if (!srtQr_ || !qrModeGroup_)
		return;

	const SrtIngestRegion region = findSrtIngestRegion(selectedRegionId().toStdString());
	const std::string key = streamKey_.toStdString();
	const int mode = qrModeGroup_->checkedId();

	QString payload;
	QString caption;
	bool secret = false;
	switch (mode) {
	case QrStreamId:
		payload = key.empty() ? QString() : QStringLiteral("publish:%1").arg(streamKey_);
		caption = QStringLiteral("Paste into <b>streamid</b>");
		secret = true;
		break;
	case QrFullUrl:
		payload = key.empty() ? QString() : QString::fromStdString(buildSrtPublishUrl(region, key));
		caption = QStringLiteral("Paste into the connection <b>URL</b> (Larix / Moblin)");
		secret = true;
		break;
	case QrServerUrl:
	default:
		payload = QString::fromStdString(buildSrtServerUrl(region));
		caption = QStringLiteral("Paste into <b>URL</b> (IRL Pro)");
		break;
	}

	const bool revealed = showSrtQrBtn_ && showSrtQrBtn_->isChecked();
	srtQr_->setPayload(payload);
	srtQr_->setConcealed(secret && !revealed);
	srtQrCaptionLabel_->setText(payload.isEmpty() ? QStringLiteral("Sign in with a StreamBeast account that "
								       "has an SRT Bridge key.")
						      : caption);

	if (showSrtQrBtn_) {
		showSrtQrBtn_->setVisible(secret && !payload.isEmpty());
		showSrtQrBtn_->setText(revealed ? QStringLiteral("Hide QR code") : QStringLiteral("Show QR code"));
	}
}

void SetupWizardDialog::refreshFallbackWarnings()
{
	if (!clipWarningLabel_)
		return;
	const bool needsFolder = setupBrbCheck_->isChecked() && setupRandomClipsCheck_->isChecked();
	const QString dir = clipDirEdit_->text().trimmed();
	QString warning;
	if (needsFolder && dir.isEmpty()) {
		warning = QStringLiteral("Choose a folder, or you can set it later in the Random Clips "
					 "tab.");
	} else if (needsFolder && !QDir(dir).exists()) {
		warning = QStringLiteral("This folder doesn't exist.");
	}
	clipWarningLabel_->setText(warning);
	clipWarningLabel_->setVisible(!warning.isEmpty());
}

void SetupWizardDialog::refreshReviewUi()
{
	if (!reviewLabel_)
		return;

	const SrtIngestRegion region = findSrtIngestRegion(selectedRegionId().toStdString());
	const QString ok = QStringLiteral("<span style=\"color:#4ade80;\">✓</span>");
	const QString skip = QStringLiteral("<span style=\"color:#a1a1aa;\">–</span>");
	const QString warn = QStringLiteral("<span style=\"color:#eab308;\"><b>⚠</b></span>");

	QStringList rows;
	rows << QStringLiteral("%1 Signed in as <b>%2</b>, OBS Remote enabled")
			.arg(ok, accountUsername_.toHtmlEscaped());

	rows << QStringLiteral("%1 SRT location: <b>%2</b> (%3)")
			.arg(ok, QString::fromUtf8(region.label), QString::fromUtf8(region.host));

	if (installSrtCheck_->isChecked()) {
		rows << QStringLiteral("%1 Scene <b>IRL</b> with SRT Media Source <b>IRL PRO</b>")
					.arg(streamKey_.isEmpty() ? warn : ok) +
				(streamKey_.isEmpty() ? QStringLiteral(" — <i>no stream key yet, add it later</i>")
						      : QString());
	} else {
		rows << QStringLiteral("%1 Keep my existing SRT scene / source").arg(skip);
	}

	if (setupBrbCheck_->isChecked()) {
		rows << QStringLiteral("%1 Scene <b>BRB</b> as Fallback").arg(ok);
		if (setupRandomClipsCheck_->isChecked()) {
			const QString dir = clipDirEdit_->text().trimmed();
			rows << (dir.isEmpty() ? QStringLiteral("%1 Random clip player — <i>no folder chosen "
								"yet</i>")
							 .arg(warn)
					       : QStringLiteral("%1 Random clip player from <b>%2</b>")
							 .arg(ok, dir.toHtmlEscaped()));
		}
	} else {
		rows << QStringLiteral("%1 No BRB scene").arg(skip);
	}

	const SetupWizardResult preview = resultData();
	if (preview.configureWebSocket) {
		if (preview.webSocketEnabled) {
			const QString authText = preview.webSocketPassword.empty()
							 ? QStringLiteral("no password")
							 : QStringLiteral("password set");
			rows << QStringLiteral("%1 OBS WebSocket Server: <b>Enabled</b> on port <b>%2</b> (%3) "
					       "— synced to StreamBeast, <i>restart OBS to apply</i>")
					.arg(ok)
					.arg(preview.webSocketPort)
					.arg(authText);
		} else {
			rows << QStringLiteral("%1 OBS WebSocket Server: <b>Disabled</b> — <i>restart OBS to apply</i>")
					.arg(skip);
		}
	} else {
		rows << QStringLiteral("%1 OBS WebSocket Server: Keep existing settings").arg(skip);
	}

	reviewLabel_->setText(rows.join(QStringLiteral("<br><br>")));
}

void SetupWizardDialog::copyToClipboardWithFeedback(const QString &text, QPushButton *btn)
{
	if (QClipboard *cb = QApplication::clipboard()) {
		cb->setText(text);
	}
	if (!btn)
		return;
	const QString orig = QStringLiteral("Copy");
	btn->setText(QStringLiteral("Copied!"));
	QTimer::singleShot(1500, btn, [btn, orig]() { btn->setText(orig); });
}

// ---------------------------------------------------------------------------
// Auth
// ---------------------------------------------------------------------------

void SetupWizardDialog::onSignInButtonClicked()
{
	if (!authClient_)
		return;

	if (authClient_->isInProgress()) {
		authClient_->cancel();
		refreshAccountStepUi();
		return;
	}

	authClient_->startLogin(apiBaseUrl_);
	refreshAccountStepUi();
}

void SetupWizardDialog::onAuthStatusChanged(const QString &statusText)
{
	refreshAccountStepUi(statusText, false);
}

void SetupWizardDialog::onAuthLoginSucceeded(const StreamBeastAuthResult &result)
{
	accountUsername_ = result.username.trimmed();
	obsRemoteToken_ = result.obsRemoteToken.trimmed();
	if (!result.streamKey.trimmed().isEmpty()) {
		streamKey_ = result.streamKey.trimmed();
	}
	refreshSrtInfoUi();
	refreshAccountStepUi();

	// Bring the wizard back to the front and continue automatically.
	raise();
	activateWindow();
	if (stack_->currentIndex() == StepSignIn && isSignedIn()) {
		goToStep(StepSrtLocation);
	}
}

void SetupWizardDialog::onAuthLoginFailed(const QString &errorMessage)
{
	refreshAccountStepUi(errorMessage, true);
}

void SetupWizardDialog::onBrowseClipDirClicked()
{
	const QString initialDir = clipDirEdit_->text().trimmed().isEmpty() ? QDir::homePath()
									    : clipDirEdit_->text().trimmed();
	const QString chosen =
		QFileDialog::getExistingDirectory(this, QStringLiteral("Select Random Clips Folder"), initialDir);
	if (!chosen.isEmpty()) {
		clipDirEdit_->setText(chosen);
	}
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------

void SetupWizardDialog::goToStep(int step)
{
	if (!stack_)
		return;
	if (step < 0 || step >= StepCount)
		return;
	// Everything after sign-in needs an account.
	if (step > StepSignIn && !isSignedIn()) {
		step = StepSignIn;
	}

	if (step == StepPhoneSetup && showSrtQrBtn_) {
		// Re-conceal private QR codes whenever the user comes back to this page.
		showSrtQrBtn_->setChecked(false);
	}
	if (step == StepReview) {
		refreshReviewUi();
	}

	stack_->setCurrentIndex(step);
	updateStepUi();
}

void SetupWizardDialog::onBackClicked()
{
	goToStep(stack_->currentIndex() - 1);
}

void SetupWizardDialog::onNextClicked()
{
	const int idx = stack_->currentIndex();
	if (idx < StepCount - 1) {
		goToStep(idx + 1);
		return;
	}
	accept();
}

void SetupWizardDialog::updateStepUi()
{
	if (!stack_ || !stepTitleLabel_ || !backBtn_ || !nextBtn_ || !stepList_)
		return;

	const int idx = stack_->currentIndex();
	const bool signedIn = isSignedIn();

	stepTitleLabel_->setText(QStringLiteral("Step %1 of %2 — %3")
					 .arg(idx + 1)
					 .arg(static_cast<int>(StepCount))
					 .arg(QString::fromUtf8(kSteps[idx].title)));
	stepSubtitleLabel_->setText(QString::fromUtf8(kSteps[idx].subtitle));

	{
		QSignalBlocker blocker(stepList_);
		for (int i = 0; i < StepCount; ++i) {
			QListWidgetItem *item = stepList_->item(i);
			const bool reachable = (i == StepSignIn) || signedIn;
			const bool done = (i == StepSignIn) ? signedIn : (reachable && i < idx);
			item->setText(QStringLiteral("%1  %2").arg(done ? QStringLiteral("✓") : QString::number(i + 1),
								   QString::fromUtf8(kSteps[i].navLabel)));
			Qt::ItemFlags flags = item->flags();
			flags.setFlag(Qt::ItemIsEnabled, reachable);
			flags.setFlag(Qt::ItemIsSelectable, reachable);
			item->setFlags(flags);
		}
		stepList_->setCurrentRow(idx);
	}

	backBtn_->setVisible(idx > 0);
	if (idx == StepCount - 1) {
		nextBtn_->setText(QStringLiteral("Finish && Apply"));
	} else {
		nextBtn_->setText(QStringLiteral("Next: %1  →").arg(QString::fromUtf8(kSteps[idx + 1].navLabel)));
	}
	nextBtn_->setEnabled(idx != StepSignIn || signedIn);
}

SetupWizardResult SetupWizardDialog::resultData() const
{
	SetupWizardResult res;
	res.installSrtSource = installSrtCheck_ && installSrtCheck_->isChecked();
	res.streamKey = streamKey_.toStdString();
	res.srtRegionId = selectedRegionId().toStdString();
	res.setupBrbScene = setupBrbCheck_ && setupBrbCheck_->isChecked();
	res.setupRandomClips = res.setupBrbScene && setupRandomClipsCheck_ && setupRandomClipsCheck_->isChecked();
	if (res.setupRandomClips && clipDirEdit_) {
		res.clipDirectory = clipDirEdit_->text().trimmed().toUtf8().toStdString();
	}
	if (wsEnabledCheck_ && wsPortSpin_ && wsPasswordEdit_) {
		res.webSocketEnabled = wsEnabledCheck_->isChecked();
		res.webSocketPort = wsPortSpin_->value();
		res.webSocketPassword = wsPasswordEdit_->text().toUtf8().toStdString();

		const bool changed = (res.webSocketEnabled != initialWebSocket_.enabled) ||
				     (res.webSocketPort != initialWebSocket_.port) ||
				     (res.webSocketPassword != initialWebSocket_.password);
		res.configureWebSocket = changed || (res.webSocketEnabled && !initialWebSocket_.configExists);
	}
	return res;
}

} // namespace streambeast
