// Writes the application icon (drawn in code by Icons::appIcon) to an .ico file, for the Windows resource that
// gives SillyClipforge.exe its icon in Explorer. Run after changing the icon:
//   sillyclipforge-icon-export <path/to/clipforge.ico>     (or <preview.png> for one 512 px picture)

#include "ui/Icons.h"

#include <QBuffer>
#include <QGuiApplication>
#include <QFile>
#include <QtEndian>

#include <cstdio>

namespace {

// An .ico holds several PNG images behind a small directory; Qt's ICO writer stores only one size.
QByteArray icoWithSizes(const QList<int>& sizes) {
    QList<QByteArray> images;
    for (const int size : sizes) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        clipforge::Icons::appIconImage(size).save(&buffer, "PNG");
        images.append(png);
    }
    QByteArray ico;
    const auto put16 = [&ico](quint16 value) { ico.append(reinterpret_cast<const char*>(&value), 2); };
    const auto put32 = [&ico](quint32 value) { ico.append(reinterpret_cast<const char*>(&value), 4); };
    put16(qToLittleEndian<quint16>(0));
    put16(qToLittleEndian<quint16>(1));
    put16(qToLittleEndian<quint16>(static_cast<quint16>(images.size())));
    quint32 offset = 6 + 16 * static_cast<quint32>(images.size());
    for (int i = 0; i < images.size(); ++i) {
        const int size = sizes.at(i);
        // 0 means 256 in the directory's one-byte size fields.
        ico.append(static_cast<char>(size >= 256 ? 0 : size));
        ico.append(static_cast<char>(size >= 256 ? 0 : size));
        ico.append('\0');
        ico.append('\0');
        put16(qToLittleEndian<quint16>(1));
        put16(qToLittleEndian<quint16>(32));
        put32(qToLittleEndian<quint32>(static_cast<quint32>(images.at(i).size())));
        put32(qToLittleEndian<quint32>(offset));
        offset += static_cast<quint32>(images.at(i).size());
    }
    for (const QByteArray& image : images) {
        ico.append(image);
    }
    return ico;
}

} // namespace

int main(int argc, char* argv[]) {
    // A QGuiApplication for the fonts of the "silly" lettering (ADR 0018). Run the Release build next to the
    // deployed Qt, and not on the offscreen platform, which has no fonts (the letters come out as boxes).
    QGuiApplication application(argc, argv);
    const QStringList arguments = QGuiApplication::arguments();
    if (arguments.size() != 2) {
        std::fprintf(stderr, "usage: sillyclipforge-icon-export <output.ico>\n");
        return 2;
    }
    // A .png path writes one large preview instead, to look at the design before replacing the icon.
    if (arguments.at(1).endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
        constexpr int kPreviewSize = 512;
        if (!clipforge::Icons::appIconImage(kPreviewSize).save(arguments.at(1))) {
            std::fprintf(stderr, "cannot write %s\n", qPrintable(arguments.at(1)));
            return 1;
        }
        return 0;
    }
    QFile file(arguments.at(1));
    if (!file.open(QIODevice::WriteOnly) || file.write(icoWithSizes({16, 24, 32, 48, 64, 128, 256})) < 0) {
        std::fprintf(stderr, "cannot write %s\n", qPrintable(arguments.at(1)));
        return 1;
    }
    return 0;
}
