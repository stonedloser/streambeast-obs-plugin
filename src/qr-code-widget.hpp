/*
StreamBeast IRL
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QString>
#include <QWidget>
#include <vector>

namespace streambeast {

/**
 * Renders a QR code for a text payload entirely offline (Nayuki qrcodegen).
 * Can be "concealed" so private values (e.g. stream keys) are not visible on
 * screen until the user clicks to reveal them.
 */
class QrCodeWidget : public QWidget {
	Q_OBJECT

public:
	explicit QrCodeWidget(QWidget *parent = nullptr);

	void setPayload(const QString &text);
	QString payload() const { return payload_; }

	void setConcealed(bool concealed);
	bool isConcealed() const { return concealed_; }

	void setPlaceholderText(const QString &text);
	void setConcealedText(const QString &text);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override { return width; }

signals:
	/** Emitted when the user clicks a concealed QR code. */
	void revealRequested();

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	void regenerate();

	QString payload_;
	QString placeholderText_;
	QString concealedText_;
	bool concealed_ = false;
	int moduleCount_ = 0;
	std::vector<bool> modules_;
};

} // namespace streambeast
