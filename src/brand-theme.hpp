/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QString>
#include <QWidget>

namespace streambeast {

inline QIcon brandAppIcon()
{
	return QIcon(QStringLiteral(":/streambeast/logo.png"));
}

inline QLabel *makeBrandLogoLabel(int sizePx, QWidget *parent = nullptr)
{
	auto *label = new QLabel(parent);
	const QPixmap src(QStringLiteral(":/streambeast/logo.png"));
	if (!src.isNull()) {
		const qreal dpr = parent ? parent->devicePixelRatioF() : 1.0;
		const int scaledPx = qRound(sizePx * dpr);
		QPixmap scaled = src.scaled(scaledPx, scaledPx, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		scaled.setDevicePixelRatio(dpr);
		label->setPixmap(scaled);
	}
	label->setFixedSize(sizePx, sizePx);
	label->setAlignment(Qt::AlignCenter);
	return label;
}

inline QString brandWordmarkHtml()
{
	return QStringLiteral("<span style='color:#FF5E1A; font-weight:900; letter-spacing:0.5px;'>STREAM</span>"
			      "<span style='color:#FAFAFA; font-weight:900; letter-spacing:0.5px;'>BEAST</span>");
}

inline QString brandStylesheet()
{
	return QStringLiteral(R"(
		QWidget#streambeastDock,
		QDialog#streambeastWizard {
			background-color: #0C0C0E;
			color: #FAFAFA;
		}

		QScrollArea {
			background-color: #0C0C0E;
			border: none;
		}
		QScrollArea > QWidget > QWidget {
			background-color: #0C0C0E;
		}

		QFrame#brandHeaderCard,
		QFrame#welcomeCard {
			background-color: #18181B;
			border: 1px solid #27272A;
			border-top: 2px solid #FF5E1A;
			border-radius: 8px;
		}

		QGroupBox {
			background-color: #18181B;
			border: 1px solid #27272A;
			border-radius: 8px;
			margin-top: 10px;
			padding: 12px 8px 8px 8px;
			font-weight: 700;
			color: #FAFAFA;
		}
		QGroupBox::title {
			subcontrol-origin: margin;
			subcontrol-position: top left;
			left: 10px;
			padding: 0 5px;
			color: #FF5E1A;
			font-size: 11px;
			font-weight: 700;
		}

		QTabWidget::pane {
			background-color: #0C0C0E;
			border: 1px solid #27272A;
			border-radius: 8px;
			top: -1px;
		}
		QTabBar::tab {
			background-color: #18181B;
			color: #A1A1AA;
			border: 1px solid #27272A;
			border-bottom: none;
			border-top-left-radius: 6px;
			border-top-right-radius: 6px;
			padding: 6px 11px;
			margin-right: 3px;
			font-weight: 700;
		}
		QTabBar::tab:hover {
			color: #FAFAFA;
			background-color: #27272A;
		}
		QTabBar::tab:selected {
			background-color: #FF5E1A;
			color: #FAFAFA;
			border-color: #FF5E1A;
		}

		QLabel {
			color: #FAFAFA;
			background: transparent;
		}

		QPushButton {
			background-color: #27272A;
			color: #FAFAFA;
			border: 1px solid #3F3F46;
			border-radius: 6px;
			padding: 5px 10px;
			font-weight: 600;
		}
		QPushButton:hover {
			background-color: #323236;
			border-color: #FF5E1A;
		}
		QPushButton:pressed {
			background-color: #18181B;
		}
		QPushButton:disabled {
			background-color: #18181B;
			color: #71717A;
			border-color: #27272A;
		}

		QPushButton[brandRole="primary"] {
			background-color: #FF5E1A;
			color: #FAFAFA;
			border: 1px solid #FF5E1A;
			font-weight: 700;
		}
		QPushButton[brandRole="primary"]:hover {
			background-color: #FF7338;
			border-color: #FF7338;
		}
		QPushButton[brandRole="primary"]:pressed {
			background-color: #E04D0F;
			border-color: #E04D0F;
		}
		QPushButton[brandRole="primary"]:disabled {
			background-color: #3F2418;
			color: #A1A1AA;
			border-color: #523020;
		}

		QPushButton[brandRole="accentOutline"] {
			background-color: #18181B;
			color: #FF5E1A;
			border: 1px solid #FF5E1A;
			font-weight: 700;
		}
		QPushButton[brandRole="accentOutline"]:hover {
			background-color: #FF5E1A;
			color: #FAFAFA;
		}
		QPushButton[brandRole="accentOutline"]:pressed {
			background-color: #E04D0F;
			color: #FAFAFA;
		}

		QPushButton[brandRole="toggle"]:checked {
			background-color: #FF5E1A;
			color: #FAFAFA;
			border: 1px solid #FF5E1A;
			font-weight: 700;
		}
		QPushButton[brandRole="toggle"]:checked:hover {
			background-color: #FF7338;
			border-color: #FF7338;
		}

		QComboBox,
		QLineEdit,
		QSpinBox,
		QDoubleSpinBox {
			background-color: #121215;
			color: #FAFAFA;
			border: 1px solid #27272A;
			border-radius: 6px;
			padding: 4px 8px;
			selection-background-color: #FF5E1A;
			selection-color: #FAFAFA;
		}
		QComboBox:hover,
		QLineEdit:hover,
		QSpinBox:hover,
		QDoubleSpinBox:hover {
			border-color: #3F3F46;
		}
		QComboBox:focus,
		QLineEdit:focus,
		QSpinBox:focus,
		QDoubleSpinBox:focus {
			border-color: #FF5E1A;
		}
		QComboBox QAbstractItemView {
			background-color: #18181B;
			color: #FAFAFA;
			border: 1px solid #3F3F46;
			selection-background-color: #FF5E1A;
			selection-color: #FAFAFA;
		}

		QCheckBox,
		QRadioButton {
			color: #FAFAFA;
			spacing: 6px;
		}
		QCheckBox::indicator,
		QRadioButton::indicator {
			width: 15px;
			height: 15px;
			border: 1px solid #52525B;
			background-color: #121215;
		}
		QCheckBox::indicator {
			border-radius: 4px;
		}
		QRadioButton::indicator {
			border-radius: 8px;
		}
		QCheckBox::indicator:hover,
		QRadioButton::indicator:hover {
			border-color: #FF5E1A;
		}
		QCheckBox::indicator:checked,
		QRadioButton::indicator:checked {
			background-color: #FF5E1A;
			border-color: #FF5E1A;
		}

		QScrollBar:vertical {
			background: #0C0C0E;
			width: 8px;
			margin: 0;
		}
		QScrollBar::handle:vertical {
			background: #3F3F46;
			border-radius: 4px;
			min-height: 24px;
		}
		QScrollBar::handle:vertical:hover {
			background: #FF5E1A;
		}
		QScrollBar::add-line:vertical,
		QScrollBar::sub-line:vertical {
			height: 0;
		}
		QScrollBar:horizontal {
			background: #0C0C0E;
			height: 8px;
			margin: 0;
		}
		QScrollBar::handle:horizontal {
			background: #3F3F46;
			border-radius: 4px;
			min-width: 24px;
		}
		QScrollBar::handle:horizontal:hover {
			background: #FF5E1A;
		}
		QScrollBar::add-line:horizontal,
		QScrollBar::sub-line:horizontal {
			width: 0;
		}
	)");
}

} // namespace streambeast
