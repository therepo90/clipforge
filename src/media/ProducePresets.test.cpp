#include "media/ProducePresets.h"

#include <QTest>

using namespace clipforge;

class ProducePresetsTest : public QObject {
    Q_OBJECT

private slots:
    void makesAVerticalShortFromAWideProject() {
        const ExportSettings settings = ProducePresets::settings(ProducePreset::YouTubeShort, QSize(1920, 1080), QStringLiteral("a.mp4"));

        QCOMPARE(settings.size, QSize(1080, 1920));
        // The wide canvas as wide as the frame, its height in proportion; the fill covers the rest.
        QCOMPARE(settings.canvasSize, QSize(1080, 608));
        QCOMPARE(settings.videoBitRate, ProducePresets::kYouTubeBitRate);
        QCOMPARE(settings.path, QStringLiteral("a.mp4"));
    }

    void fillsTheYouTubeVideoFrameWithAMatchingCanvas() {
        const ExportSettings settings = ProducePresets::settings(ProducePreset::YouTubeVideo, QSize(1280, 720), {});

        QCOMPARE(settings.size, QSize(1920, 1080));
        QCOMPARE(settings.canvasSize, QSize(1920, 1080));
    }

    void keepsTheCanvasShapeForMp4Only() {
        const ExportSettings settings = ProducePresets::settings(ProducePreset::Mp4Up720, QSize(1080, 1920), {});

        QCOMPARE(settings.size, QSize(720, 1280));
        QVERIFY(settings.canvasSize.isEmpty());
        QCOMPARE(settings.videoBitRate, std::int64_t{0});
    }

    void producesTheEditingDimensionsUncapped() {
        const ExportSettings settings = ProducePresets::settings(ProducePreset::EditingDimensions, QSize(3840, 2160), {});

        QCOMPARE(settings.size, QSize(3840, 2160));
        QVERIFY(settings.canvasSize.isEmpty());
    }

    void fitsTheCanvasInACustomFrame() {
        const ExportSettings settings = ProducePresets::settings(ProducePreset::Custom, QSize(1920, 1080), {}, QSize(1001, 1001));

        QCOMPARE(settings.size, QSize(1002, 1002));
        QCOMPARE(settings.canvasSize, QSize(1002, 564));
    }

    void namesEveryPresetBothWays() {
        for (const ProducePreset preset : ProducePresets::all()) {
            QVERIFY(!ProducePresets::name(preset).isEmpty());
            QCOMPARE(ProducePresets::fromId(ProducePresets::id(preset)), std::optional<ProducePreset>(preset));
        }
        QVERIFY(!ProducePresets::fromId(QStringLiteral("tiktok")).has_value());
    }
};

QTEST_GUILESS_MAIN(ProducePresetsTest)
#include "ProducePresets.test.moc"
