#include "icon_renderer.hpp"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QStringList>
#include <QtMath>
#include <cmath>

namespace lw::icons {

void drawIconShape(QPainter& p, Icon icon, const QColor& c) {
    QPen pen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (icon) {
        case Icon::Chat: {
            QPainterPath path;
            path.moveTo(7.4, 4.2);
            path.lineTo(16.6, 4.2);
            path.quadTo(20.6, 4.2, 20.6, 8.2);
            path.lineTo(20.6, 13.4);
            path.quadTo(20.6, 17.4, 16.6, 17.4);
            path.lineTo(11.3, 17.4);
            path.lineTo(7.3, 20.4);
            path.quadTo(6.6, 20.8, 6.7, 19.7);
            path.lineTo(7.0, 17.4);
            path.quadTo(3.4, 17.2, 3.4, 13.4);
            path.lineTo(3.4, 8.2);
            path.quadTo(3.4, 4.2, 7.4, 4.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::ChatFilled: {
            QPainterPath path;
            path.moveTo(7.4, 4.0);
            path.lineTo(16.6, 4.0);
            path.quadTo(20.8, 4.0, 20.8, 8.2);
            path.lineTo(20.8, 13.4);
            path.quadTo(20.8, 17.6, 16.6, 17.6);
            path.lineTo(11.3, 17.6);
            path.lineTo(7.2, 20.6);
            path.quadTo(6.4, 21.0, 6.5, 19.8);
            path.lineTo(6.8, 17.6);
            path.quadTo(3.2, 17.4, 3.2, 13.4);
            path.lineTo(3.2, 8.2);
            path.quadTo(3.2, 4.0, 7.4, 4.0);
            path.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(path);
            break;
        }
        case Icon::Contacts: {
            p.drawEllipse(QPointF(9.5, 8.0), 3.1, 3.1);
            QPainterPath body;
            body.moveTo(3.6, 19.5);
            body.cubicTo(3.6, 14.8, 15.4, 14.8, 15.4, 19.5);
            p.drawPath(body);
            p.drawEllipse(QPointF(16.4, 9.2), 2.3, 2.3);
            QPainterPath b2;
            b2.moveTo(15.2, 14.4);
            b2.cubicTo(18.8, 14.4, 20.8, 16.5, 20.8, 19.5);
            p.drawPath(b2);
            break;
        }
        case Icon::ContactsFilled: {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(9.5, 8.0), 3.3, 3.3);
            QPainterPath body;
            body.moveTo(3.4, 19.6);
            body.cubicTo(3.4, 14.4, 15.6, 14.4, 15.6, 19.6);
            body.closeSubpath();
            p.drawPath(body);
            p.drawEllipse(QPointF(16.6, 9.2), 2.4, 2.4);
            QPainterPath b2;
            b2.moveTo(15.0, 14.3);
            b2.cubicTo(18.8, 14.1, 21.0, 16.3, 21.0, 19.6);
            b2.lineTo(15.8, 19.6);
            b2.cubicTo(15.8, 17.3, 15.4, 15.6, 15.0, 14.3);
            b2.closeSubpath();
            p.drawPath(b2);
            break;
        }
        case Icon::Folder: {
            QPainterPath path;
            path.moveTo(3.2, 6.8);
            path.quadTo(3.2, 5.2, 4.8, 5.2);
            path.lineTo(9.2, 5.2);
            path.quadTo(10.1, 5.2, 10.7, 6.0);
            path.lineTo(11.8, 7.5);
            path.lineTo(19.2, 7.5);
            path.quadTo(20.8, 7.5, 20.8, 9.1);
            path.lineTo(20.8, 17.6);
            path.quadTo(20.8, 19.2, 19.2, 19.2);
            path.lineTo(4.8, 19.2);
            path.quadTo(3.2, 19.2, 3.2, 17.6);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::FolderFilled: {
            QPainterPath path;
            path.moveTo(3.0, 6.8);
            path.quadTo(3.0, 5.0, 4.8, 5.0);
            path.lineTo(9.3, 5.0);
            path.quadTo(10.2, 5.0, 10.9, 5.9);
            path.lineTo(12.0, 7.4);
            path.lineTo(19.2, 7.4);
            path.quadTo(21.0, 7.4, 21.0, 9.2);
            path.lineTo(21.0, 17.6);
            path.quadTo(21.0, 19.4, 19.2, 19.4);
            path.lineTo(4.8, 19.4);
            path.quadTo(3.0, 19.4, 3.0, 17.6);
            path.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(path);
            break;
        }
        case Icon::Settings: {
            p.drawEllipse(QPointF(12.0, 12.0), 2.9, 2.9);
            QPainterPath gear;
            const int teeth = 8;
            const double rOut = 8.9;
            const double rIn = 6.9;
            const double step = (2.0 * M_PI) / teeth;
            for (int i = 0; i < teeth; ++i) {
                const double a0 = i * step - 0.19;
                const double a1 = i * step + 0.19;
                const double a2 = (i + 0.5) * step - 0.18;
                const double a3 = (i + 0.5) * step + 0.18;
                const QPointF p0(12 + std::cos(a0) * rOut, 12 + std::sin(a0) * rOut);
                const QPointF p1(12 + std::cos(a1) * rOut, 12 + std::sin(a1) * rOut);
                const QPointF p2(12 + std::cos(a2) * rIn, 12 + std::sin(a2) * rIn);
                const QPointF p3(12 + std::cos(a3) * rIn, 12 + std::sin(a3) * rIn);
                if (i == 0) gear.moveTo(p0);
                else gear.lineTo(p0);
                gear.lineTo(p1);
                gear.lineTo(p2);
                gear.lineTo(p3);
            }
            gear.closeSubpath();
            p.drawPath(gear);
            break;
        }
        case Icon::SettingsFilled: {
            QPainterPath gear;
            const int teeth = 8;
            const double rOut = 9.2;
            const double rIn = 6.8;
            const double step = (2.0 * M_PI) / teeth;
            for (int i = 0; i < teeth; ++i) {
                const double a0 = i * step - 0.21;
                const double a1 = i * step + 0.21;
                const double a2 = (i + 0.5) * step - 0.18;
                const double a3 = (i + 0.5) * step + 0.18;
                const QPointF p0(12 + std::cos(a0) * rOut, 12 + std::sin(a0) * rOut);
                const QPointF p1(12 + std::cos(a1) * rOut, 12 + std::sin(a1) * rOut);
                const QPointF p2(12 + std::cos(a2) * rIn, 12 + std::sin(a2) * rIn);
                const QPointF p3(12 + std::cos(a3) * rIn, 12 + std::sin(a3) * rIn);
                if (i == 0) gear.moveTo(p0);
                else gear.lineTo(p0);
                gear.lineTo(p1);
                gear.lineTo(p2);
                gear.lineTo(p3);
            }
            gear.closeSubpath();
            QPainterPath hole;
            hole.addEllipse(QPointF(12.0, 12.0), 3.0, 3.0);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(gear.subtracted(hole));
            break;
        }
        case Icon::Search: {
            p.drawEllipse(QPointF(10.6, 10.6), 5.9, 5.9);
            p.drawLine(QPointF(15.0, 15.0), QPointF(19.8, 19.8));
            break;
        }
        case Icon::Plus:
            p.drawLine(QPointF(12, 5.0), QPointF(12, 19.0));
            p.drawLine(QPointF(5.0, 12), QPointF(19.0, 12));
            break;
        case Icon::Minus:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(5.5, 12), QPointF(18.5, 12));
            break;
        case Icon::Close:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(6.2, 6.2), QPointF(17.8, 17.8));
            p.drawLine(QPointF(17.8, 6.2), QPointF(6.2, 17.8));
            break;
        case Icon::Maximize:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawRoundedRect(QRectF(6.0, 6.0, 12.0, 12.0), 1.6, 1.6);
            break;
        case Icon::Restore:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawRoundedRect(QRectF(5.6, 8.6, 9.6, 9.6), 1.4, 1.4);
            p.drawLine(QPointF(8.6, 8.4), QPointF(8.6, 5.8));
            p.drawLine(QPointF(8.6, 5.8), QPointF(18.2, 5.8));
            p.drawLine(QPointF(18.2, 5.8), QPointF(18.2, 15.4));
            p.drawLine(QPointF(15.4, 15.4), QPointF(18.2, 15.4));
            break;
        case Icon::Emoji: {
            p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(9.1, 9.8), 1.05, 1.05);
            p.drawEllipse(QPointF(14.9, 9.8), 1.05, 1.05);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(7.9, 9.9, 8.2, 7.0), 205 * 16, 130 * 16);
            break;
        }
        case Icon::Scissors: {
            p.drawEllipse(QPointF(7.2, 17.6), 2.3, 2.3);
            p.drawEllipse(QPointF(16.8, 17.6), 2.3, 2.3);
            p.drawLine(QPointF(8.7, 15.6), QPointF(17.6, 4.8));
            p.drawLine(QPointF(15.3, 15.6), QPointF(6.4, 4.8));
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12.0, 11.6), 0.95, 0.95);
            break;
        }
        case Icon::FileSend: {
            QPainterPath path;
            path.moveTo(6.6, 3.6);
            path.lineTo(14.0, 3.6);
            path.lineTo(19.0, 8.6);
            path.lineTo(19.0, 18.8);
            path.quadTo(19.0, 20.4, 17.4, 20.4);
            path.lineTo(6.6, 20.4);
            path.quadTo(5.0, 20.4, 5.0, 18.8);
            path.lineTo(5.0, 5.2);
            path.quadTo(5.0, 3.6, 6.6, 3.6);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14.0, 3.6), QPointF(14.0, 8.6));
            p.drawLine(QPointF(14.0, 8.6), QPointF(19.0, 8.6));
            p.drawLine(QPointF(8.2, 13.8), QPointF(15.6, 13.8));
            p.drawLine(QPointF(8.2, 16.9), QPointF(13.4, 16.9));
            break;
        }
        case Icon::More:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(6.4 + i * 5.6, 12), 1.45, 1.45);
            break;
        case Icon::Back:
            p.drawLine(QPointF(14.5, 5.2), QPointF(7.8, 12));
            p.drawLine(QPointF(7.8, 12), QPointF(14.5, 18.8));
            break;
        case Icon::Send: {
            QPainterPath path;
            path.moveTo(3.8, 11.6);
            path.lineTo(20.2, 4.2);
            path.lineTo(14.6, 19.8);
            path.lineTo(11.3, 13.1);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(11.3, 13.1), QPointF(20.2, 4.2));
            break;
        }
        case Icon::Image: {
            p.drawRoundedRect(QRectF(3.6, 4.6, 16.8, 14.8), 2.8, 2.8);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(8.6, 9.2), 1.35, 1.35);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            QPainterPath path;
            path.moveTo(5.2, 17.6);
            path.lineTo(10.0, 12.6);
            path.lineTo(13.4, 15.8);
            path.lineTo(16.2, 13.0);
            path.lineTo(18.9, 16.8);
            p.drawPath(path);
            break;
        }
        case Icon::File: {
            QPainterPath path;
            path.moveTo(7.0, 3.6);
            path.lineTo(14.2, 3.6);
            path.lineTo(18.8, 8.2);
            path.lineTo(18.8, 18.8);
            path.quadTo(18.8, 20.4, 17.2, 20.4);
            path.lineTo(7.0, 20.4);
            path.quadTo(5.4, 20.4, 5.4, 18.8);
            path.lineTo(5.4, 5.2);
            path.quadTo(5.4, 3.6, 7.0, 3.6);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14.2, 3.6), QPointF(14.2, 8.2));
            p.drawLine(QPointF(14.2, 8.2), QPointF(18.8, 8.2));
            break;
        }
        case Icon::Download:
            p.drawLine(QPointF(12, 4.2), QPointF(12, 15.0));
            p.drawLine(QPointF(7.6, 10.8), QPointF(12, 15.2));
            p.drawLine(QPointF(16.4, 10.8), QPointF(12, 15.2));
            p.drawLine(QPointF(4.8, 19.4), QPointF(19.2, 19.4));
            break;
        case Icon::Pause:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(7.2, 5.2, 3.1, 13.6), 1.3, 1.3);
            p.drawRoundedRect(QRectF(13.7, 5.2, 3.1, 13.6), 1.3, 1.3);
            break;
        case Icon::Play: {
            QPainterPath path;
            path.moveTo(7.8, 4.8);
            path.lineTo(18.8, 12.0);
            path.lineTo(7.8, 19.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Retry: {
            p.drawArc(QRectF(4.6, 4.6, 14.8, 14.8), 40 * 16, 280 * 16);
            QPainterPath path;
            path.moveTo(18.4, 4.2);
            path.lineTo(19.4, 9.6);
            path.lineTo(14.0, 9.0);
            p.drawPath(path);
            break;
        }
        case Icon::Trash:
            p.drawLine(QPointF(4.4, 6.6), QPointF(19.6, 6.6));
            p.drawLine(QPointF(9.2, 6.6), QPointF(9.2, 4.4));
            p.drawLine(QPointF(9.2, 4.4), QPointF(14.8, 4.4));
            p.drawLine(QPointF(14.8, 4.4), QPointF(14.8, 6.6));
            p.drawRoundedRect(QRectF(6.2, 6.6, 11.6, 13.6), 2.0, 2.0);
            p.drawLine(QPointF(10.0, 10.2), QPointF(10.0, 16.8));
            p.drawLine(QPointF(14.0, 10.2), QPointF(14.0, 16.8));
            break;
        case Icon::Reply: {
            QPainterPath path;
            path.moveTo(9, 5);
            path.lineTo(3.5, 10.2);
            path.lineTo(9, 15.4);
            p.drawPath(path);
            QPainterPath path2;
            path2.moveTo(3.5, 10.2);
            path2.cubicTo(14, 10.2, 19.5, 13, 20, 20);
            p.drawPath(path2);
            break;
        }
        case Icon::Pin: {
            p.save();
            p.translate(12, 12);
            p.rotate(42.0);
            p.translate(-12, -12);
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(8.6, 5.2), QPointF(15.4, 5.2));
            p.drawLine(QPointF(10.0, 5.2), QPointF(9.2, 10.2));
            p.drawLine(QPointF(14.0, 5.2), QPointF(14.8, 10.2));
            p.drawLine(QPointF(7.2, 13.0), QPointF(16.8, 13.0));
            p.drawLine(QPointF(9.2, 10.2), QPointF(7.2, 13.0));
            p.drawLine(QPointF(14.8, 10.2), QPointF(16.8, 13.0));
            p.drawLine(QPointF(12.0, 13.0), QPointF(12.0, 19.2));
            p.restore();
            break;
        }
        case Icon::PinFilled: {
            p.save();
            p.translate(12, 12);
            p.rotate(42.0);
            p.translate(-12, -12);
            QPainterPath head;
            head.moveTo(8.6, 5.0);
            head.lineTo(15.4, 5.0);
            head.lineTo(14.7, 10.0);
            head.lineTo(17.0, 13.2);
            head.lineTo(7.0, 13.2);
            head.lineTo(9.3, 10.0);
            head.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(head);
            p.setPen(QPen(c, 1.7, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(12.0, 13.0), QPointF(12.0, 19.4));
            p.restore();
            break;
        }
        case Icon::Mute: {
            QPainterPath path;
            path.moveTo(4, 9.5);
            path.lineTo(7.5, 9.5);
            path.lineTo(12, 5.5);
            path.lineTo(12, 18.5);
            path.lineTo(7.5, 14.5);
            path.lineTo(4, 14.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(15.5, 9), QPointF(20, 15));
            p.drawLine(QPointF(20, 9), QPointF(15.5, 15));
            break;
        }
        case Icon::Check:
            p.drawLine(QPointF(4.8, 12.4), QPointF(9.6, 17.2));
            p.drawLine(QPointF(9.6, 17.2), QPointF(19.2, 6.8));
            break;
        case Icon::Shield: {
            QPainterPath path;
            path.moveTo(12, 3.2);
            path.cubicTo(15, 4.8, 18, 5.5, 19.8, 5.8);
            path.lineTo(19.8, 11.5);
            path.cubicTo(19.8, 16.4, 16.5, 19.6, 12, 21.2);
            path.cubicTo(7.5, 19.6, 4.2, 16.4, 4.2, 11.5);
            path.lineTo(4.2, 5.8);
            path.cubicTo(6, 5.5, 9, 4.8, 12, 3.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Camera: {
            p.drawRoundedRect(QRectF(3.6, 7, 16.8, 12.4), 2.5, 2.5);
            p.drawEllipse(QPointF(12, 13.2), 3.4, 3.4);
            p.drawLine(QPointF(8.6, 7), QPointF(9.8, 4.6));
            p.drawLine(QPointF(9.8, 4.6), QPointF(14.2, 4.6));
            p.drawLine(QPointF(14.2, 4.6), QPointF(15.4, 7));
            break;
        }
        case Icon::Video: {
            p.drawRoundedRect(QRectF(3.2, 6.2, 12.4, 11.6), 2.4, 2.4);
            QPainterPath path;
            path.moveTo(15.6, 10);
            path.lineTo(20.8, 7.2);
            path.lineTo(20.8, 16.8);
            path.lineTo(15.6, 14);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Phone: {
            QPainterPath path;
            path.moveTo(6.5, 3.5);
            path.cubicTo(5, 3.5, 3.5, 5, 3.5, 6.5);
            path.cubicTo(3.5, 14.5, 9.5, 20.5, 17.5, 20.5);
            path.cubicTo(19, 20.5, 20.5, 19, 20.5, 17.5);
            path.lineTo(20.5, 15.5);
            path.lineTo(15.8, 14.2);
            path.lineTo(14.2, 16.2);
            path.cubicTo(11.2, 15, 9, 12.8, 7.8, 9.8);
            path.lineTo(9.8, 8.2);
            path.lineTo(8.5, 3.5);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Wifi: {
            p.drawArc(QRectF(3.5, 3.5, 17, 17), 45 * 16, 90 * 16);
            p.drawArc(QRectF(7, 7, 10, 10), 45 * 16, 90 * 16);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 17), 1.35, 1.35);
            break;
        }
        case Icon::WifiOff: {
            p.drawArc(QRectF(3.5, 3.5, 17, 17), 45 * 16, 90 * 16);
            p.drawArc(QRectF(7, 7, 10, 10), 45 * 16, 90 * 16);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 17), 1.35, 1.35);
            p.setPen(pen);
            p.drawLine(QPointF(4, 4), QPointF(20, 20));
            break;
        }
        case Icon::ArrowDown:
            p.drawLine(QPointF(12, 4.4), QPointF(12, 18.6));
            p.drawLine(QPointF(6.4, 13.2), QPointF(12, 18.8));
            p.drawLine(QPointF(17.6, 13.2), QPointF(12, 18.8));
            break;
        case Icon::Edit:
            p.drawLine(QPointF(4.4, 19.6), QPointF(5.6, 15.0));
            p.drawLine(QPointF(5.6, 15.0), QPointF(16.0, 4.6));
            p.drawLine(QPointF(16.0, 4.6), QPointF(19.4, 8.0));
            p.drawLine(QPointF(19.4, 8.0), QPointF(9.0, 18.4));
            p.drawLine(QPointF(9.0, 18.4), QPointF(4.4, 19.6));
            break;
        case Icon::Bell: {
            QPainterPath path;
            path.moveTo(6, 16.5);
            path.cubicTo(7.2, 15, 7.2, 12, 7.2, 10);
            path.cubicTo(7.2, 6.8, 9, 4.2, 12, 4.2);
            path.cubicTo(15, 4.2, 16.8, 6.8, 16.8, 10);
            path.cubicTo(16.8, 12, 16.8, 15, 18, 16.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawArc(QRectF(9.6, 16.4, 4.8, 4.6), 0, -180 * 16);
            break;
        }
        case Icon::BellOff: {
            QPainterPath path;
            path.moveTo(6, 16.5);
            path.cubicTo(7.2, 15, 7.2, 12, 7.2, 10);
            path.cubicTo(7.2, 6.8, 9, 4.2, 12, 4.2);
            path.cubicTo(15, 4.2, 16.8, 6.8, 16.8, 10);
            path.cubicTo(16.8, 12, 16.8, 15, 18, 16.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawArc(QRectF(9.6, 16.4, 4.8, 4.6), 0, -180 * 16);
            p.drawLine(QPointF(4, 4), QPointF(20, 20));
            break;
        }
        case Icon::Logout: {
            p.drawLine(QPointF(10, 4.5), QPointF(5, 4.5));
            p.drawLine(QPointF(5, 4.5), QPointF(5, 19.5));
            p.drawLine(QPointF(5, 19.5), QPointF(10, 19.5));
            p.drawLine(QPointF(10, 12), QPointF(20, 12));
            p.drawLine(QPointF(16, 8), QPointF(20, 12));
            p.drawLine(QPointF(16, 16), QPointF(20, 12));
            break;
        }
        case Icon::Key: {
            p.drawEllipse(QPointF(8, 9), 4, 4);
            p.drawLine(QPointF(11, 12), QPointF(20, 21));
            p.drawLine(QPointF(16, 17), QPointF(18, 15));
            p.drawLine(QPointF(18.5, 19.5), QPointF(20.5, 17.5));
            break;
        }
        case Icon::Info: {
            p.drawEllipse(QPointF(12, 12), 8.4, 8.4);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 8), 1.05, 1.05);
            p.setPen(pen);
            p.drawLine(QPointF(12, 11), QPointF(12, 17));
            break;
        }
        case Icon::Copy:
            p.drawRoundedRect(QRectF(8.2, 8.2, 10.6, 11.6), 2.0, 2.0);
            p.drawLine(QPointF(8.2, 15.8), QPointF(5.5, 15.8));
            p.drawLine(QPointF(5.5, 15.8), QPointF(5.5, 4.8));
            p.drawLine(QPointF(5.5, 4.8), QPointF(15, 4.8));
            p.drawLine(QPointF(15, 4.8), QPointF(15, 7.2));
            break;
        case Icon::Eye: {
            QPainterPath path;
            path.moveTo(3, 12);
            path.cubicTo(6, 6.5, 18, 6.5, 21, 12);
            path.cubicTo(18, 17.5, 6, 17.5, 3, 12);
            p.drawPath(path);
            p.drawEllipse(QPointF(12, 12), 2.8, 2.8);
            break;
        }
        case Icon::Sun: {
            p.drawEllipse(QPointF(12, 12), 4.1, 4.1);
            p.drawLine(QPointF(12, 2.6), QPointF(12, 4.9));
            p.drawLine(QPointF(12, 19.1), QPointF(12, 21.4));
            p.drawLine(QPointF(2.6, 12), QPointF(4.9, 12));
            p.drawLine(QPointF(19.1, 12), QPointF(21.4, 12));
            p.drawLine(QPointF(5.4, 5.4), QPointF(7.0, 7.0));
            p.drawLine(QPointF(17.0, 17.0), QPointF(18.6, 18.6));
            p.drawLine(QPointF(18.6, 5.4), QPointF(17.0, 7.0));
            p.drawLine(QPointF(7.0, 17.0), QPointF(5.4, 18.6));
            break;
        }
        case Icon::Moon: {
            QPainterPath moon;
            moon.addEllipse(QRectF(3.0, 3.4, 16.8, 16.8));
            QPainterPath cut;
            cut.addEllipse(QRectF(8.8, 1.2, 15.6, 15.6));
            moon = moon.subtracted(cut);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(moon);
            break;
        }
        case Icon::Ocr: {
            // Corner brackets + three text lines
            p.drawLine(QPointF(3.8, 8.2), QPointF(3.8, 5.2));
            p.drawLine(QPointF(3.8, 5.2), QPointF(7.2, 5.2));
            p.drawLine(QPointF(16.8, 5.2), QPointF(20.2, 5.2));
            p.drawLine(QPointF(20.2, 5.2), QPointF(20.2, 8.2));
            p.drawLine(QPointF(3.8, 15.8), QPointF(3.8, 18.8));
            p.drawLine(QPointF(3.8, 18.8), QPointF(7.2, 18.8));
            p.drawLine(QPointF(16.8, 18.8), QPointF(20.2, 18.8));
            p.drawLine(QPointF(20.2, 18.8), QPointF(20.2, 15.8));
            p.drawLine(QPointF(7.5, 9.2), QPointF(16.5, 9.2));
            p.drawLine(QPointF(7.5, 12.2), QPointF(16.5, 12.2));
            p.drawLine(QPointF(7.5, 15.2), QPointF(13.0, 15.2));
            break;
        }
    }
}

static bool iconFromName(const QString& name, Icon& out) {
    static const QHash<QString, Icon> map = {
        {"chat", Icon::Chat}, {"chat-filled", Icon::ChatFilled},
        {"contacts", Icon::Contacts}, {"contacts-filled", Icon::ContactsFilled},
        {"folder", Icon::Folder}, {"folder-filled", Icon::FolderFilled},
        {"settings", Icon::Settings}, {"settings-filled", Icon::SettingsFilled},
        {"search", Icon::Search}, {"plus", Icon::Plus}, {"minus", Icon::Minus},
        {"close", Icon::Close}, {"maximize", Icon::Maximize}, {"restore", Icon::Restore},
        {"emoji", Icon::Emoji}, {"scissors", Icon::Scissors}, {"file-send", Icon::FileSend},
        {"more", Icon::More}, {"back", Icon::Back}, {"send", Icon::Send},
        {"image", Icon::Image}, {"file", Icon::File}, {"download", Icon::Download},
        {"pause", Icon::Pause}, {"play", Icon::Play}, {"retry", Icon::Retry},
        {"trash", Icon::Trash}, {"reply", Icon::Reply}, {"pin", Icon::Pin},
        {"pin-filled", Icon::PinFilled}, {"mute", Icon::Mute}, {"check", Icon::Check},
        {"shield", Icon::Shield}, {"camera", Icon::Camera}, {"video", Icon::Video},
        {"phone", Icon::Phone}, {"wifi", Icon::Wifi}, {"wifi-off", Icon::WifiOff},
        {"arrow-down", Icon::ArrowDown}, {"edit", Icon::Edit}, {"bell", Icon::Bell},
        {"bell-off", Icon::BellOff}, {"logout", Icon::Logout}, {"key", Icon::Key},
        {"info", Icon::Info}, {"copy", Icon::Copy}, {"eye", Icon::Eye},
        {"sun", Icon::Sun}, {"moon", Icon::Moon}, {"ocr", Icon::Ocr},
    };
    const auto it = map.find(name);
    if (it == map.end()) return false;
    out = it.value();
    return true;
}

QStringList iconNames() {
    return {"chat","chat-filled","contacts","contacts-filled","folder","folder-filled",
            "settings","settings-filled","search","plus","minus","close","maximize","restore",
            "emoji","scissors","file-send","more","back","send","image","file","download",
            "pause","play","retry","trash","reply","pin","pin-filled","mute","check","shield",
            "camera","video","phone","wifi","wifi-off","arrow-down","edit","bell","bell-off",
            "logout","key","info","copy","eye","sun","moon","ocr"};
}

QImage renderIcon(const QString& name, const QColor& color, int pixelSize) {
    Icon ic;
    if (!iconFromName(name, ic)) return {};
    const int size = qBound(8, pixelSize, 256);
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    drawIconShape(p, ic, color);
    return img;
}

} // namespace lw::icons
