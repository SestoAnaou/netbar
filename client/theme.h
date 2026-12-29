#pragma once
#include <QBuffer>
#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QString>

// 这批图标原图是「白色不透明底 + 深色线稿」。直接用 SourceIn 染色会把整个矩形染成实心色块，
// 丢失线稿细节。这里逐像素处理：把背景白色转成透明，线条按亮度反向映射成目标色的不同透明度，
// 深色描边不透明、浅色细节半透明，从而在深色背景上保留完整的线稿层次。
inline QPixmap tintedPixmap(const QString &path, const QColor &color, const QSize &size) {
    QPixmap source(path);
    if (source.isNull()) return {};
    QImage image = source.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        .toImage().convertToFormat(QImage::Format_ARGB32);
    const int width = image.width();
    const int height = image.height();
    for (int y = 0; y < height; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const QRgb pixel = line[x];
            const int luminance = qGray(qRed(pixel), qGreen(pixel), qBlue(pixel));
            // 白底 (255) → 全透明，深色线稿 → 不透明；保留原有 alpha 抗锯齿边缘。
            // 线稿多为深灰而非纯黑，加 2.2 倍增益把浅灰线条提亮到接近不透明，保证深色背景上的可读性。
            const int alpha = qMin(255, (255 - luminance) * 11 / 5) * qAlpha(pixel) / 255;
            line[x] = qRgba(color.red(), color.green(), color.blue(), alpha);
        }
    }
    return QPixmap::fromImage(image);
}

// 供 QLabel 富文本使用的染色图标（data URI 内嵌，无需改动资源文件）。
inline QString tintedIconDataUri(const QString &path, const QColor &color, int size) {
    const QPixmap pixmap = tintedPixmap(path, color, QSize(size, size));
    if (pixmap.isNull()) return {};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    pixmap.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}