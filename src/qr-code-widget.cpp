/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "qr-code-widget.hpp"

#include "third_party/qrcodegen/qrcodegen.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <exception>

namespace streambeast {

namespace {

constexpr int kQuietZoneModules = 3;

} // namespace

QrCodeWidget::QrCodeWidget(QWidget *parent)
	: QWidget(parent),
	  placeholderText_(QStringLiteral("QR code unavailable")),
	  concealedText_(QStringLiteral("Click to show QR code"))
{
	QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
}

void QrCodeWidget::setPayload(const QString &text)
{
	if (text == payload_)
		return;
	payload_ = text;
	regenerate();
	update();
}

void QrCodeWidget::setConcealed(bool concealed)
{
	if (concealed_ == concealed)
		return;
	concealed_ = concealed;
	setCursor(concealed_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
	update();
}

void QrCodeWidget::setPlaceholderText(const QString &text)
{
	placeholderText_ = text;
	update();
}

void QrCodeWidget::setConcealedText(const QString &text)
{
	concealedText_ = text;
	update();
}

QSize QrCodeWidget::sizeHint() const
{
	return QSize(196, 196);
}

QSize QrCodeWidget::minimumSizeHint() const
{
	return QSize(150, 150);
}

void QrCodeWidget::regenerate()
{
	modules_.clear();
	moduleCount_ = 0;
	if (payload_.isEmpty())
		return;

	try {
		const QByteArray utf8 = payload_.toUtf8();
		const qrcodegen::QrCode qr =
			qrcodegen::QrCode::encodeText(utf8.constData(), qrcodegen::QrCode::Ecc::MEDIUM);
		moduleCount_ = qr.getSize();
		modules_.resize(static_cast<size_t>(moduleCount_) * static_cast<size_t>(moduleCount_));
		for (int y = 0; y < moduleCount_; ++y) {
			for (int x = 0; x < moduleCount_; ++x) {
				modules_[static_cast<size_t>(y) * static_cast<size_t>(moduleCount_) +
					 static_cast<size_t>(x)] = qr.getModule(x, y);
			}
		}
	} catch (const std::exception &) {
		modules_.clear();
		moduleCount_ = 0;
	}
}

void QrCodeWidget::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const int side = std::min(width(), height());
	const QRectF box((width() - side) / 2.0, (height() - side) / 2.0, side, side);

	QPainterPath clip;
	clip.addRoundedRect(box, 8, 8);

	const bool hasCode = moduleCount_ > 0;
	if (!hasCode || concealed_) {
		painter.fillPath(clip, palette().color(QPalette::AlternateBase));
		painter.setPen(QPen(palette().color(QPalette::Mid), 1, Qt::DashLine));
		painter.drawPath(clip);

		painter.setPen(palette().color(QPalette::Text));
		QFont font = painter.font();
		font.setBold(concealed_ && hasCode);
		painter.setFont(font);
		painter.drawText(box.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
				 hasCode ? concealedText_ : placeholderText_);
		return;
	}

	painter.fillPath(clip, Qt::white);

	const int totalModules = moduleCount_ + kQuietZoneModules * 2;
	const double moduleSize = side / static_cast<double>(totalModules);
	const double origin = kQuietZoneModules * moduleSize;

	painter.setRenderHint(QPainter::Antialiasing, false);
	painter.setPen(Qt::NoPen);
	painter.setBrush(Qt::black);
	for (int y = 0; y < moduleCount_; ++y) {
		for (int x = 0; x < moduleCount_; ++x) {
			if (!modules_[static_cast<size_t>(y) * static_cast<size_t>(moduleCount_) +
				      static_cast<size_t>(x)])
				continue;
			// Slight overlap avoids hairline gaps between modules at fractional scales.
			painter.drawRect(QRectF(box.left() + origin + x * moduleSize,
						box.top() + origin + y * moduleSize, moduleSize + 0.5,
						moduleSize + 0.5));
		}
	}
}

void QrCodeWidget::mousePressEvent(QMouseEvent *event)
{
	if (concealed_ && moduleCount_ > 0 && event->button() == Qt::LeftButton) {
		emit revealRequested();
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

} // namespace streambeast
