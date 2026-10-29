#include "media/AudioDecoder.h"

#include <QTest>

#include <cmath>
#include <vector>

using clipforge::AudioDecoder;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

double rms(const std::vector<float>& samples) {
    double sum = 0;
    for (const float s : samples) {
        sum += static_cast<double>(s) * s;
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

// 10 ms of stereo audio.
constexpr int kFrames = AudioDecoder::kSampleRate / 100;

} // namespace

class AudioDecoderTest : public QObject {
    Q_OBJECT

private slots:
    void decodesTheToneInTheMiddleOfTheFile() {
        AudioDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        std::vector<float> samples(kFrames * AudioDecoder::kChannels);

        const int frames = decoder.read(AudioDecoder::sampleAt(1'000'000), samples.data(), kFrames);

        QCOMPARE(frames, kFrames);
        // The fixture's sine has an amplitude of 1/8, so an RMS of about 0.088.
        QVERIFY2(rms(samples) > 0.05 && rms(samples) < 0.13, qPrintable(QString::number(rms(samples))));
    }

    void givesSilencePastTheEnd() {
        AudioDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        std::vector<float> samples(kFrames * AudioDecoder::kChannels, 1.0f);

        const int frames = decoder.read(AudioDecoder::sampleAt(5'000'000), samples.data(), kFrames);

        QCOMPARE(frames, 0);
        QCOMPARE(rms(samples), 0.0);
    }

    void readsTheSameAudioAfterJumpingBack() {
        AudioDecoder fresh;
        AudioDecoder jumping;
        QVERIFY(fresh.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        QVERIFY(jumping.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        std::vector<float> expected(kFrames * AudioDecoder::kChannels);
        std::vector<float> actual(kFrames * AudioDecoder::kChannels);
        const std::int64_t at = AudioDecoder::sampleAt(500'000);
        fresh.read(at, expected.data(), kFrames);

        jumping.read(AudioDecoder::sampleAt(1'500'000), actual.data(), kFrames);
        jumping.read(at, actual.data(), kFrames);

        double difference = 0;
        for (std::size_t i = 0; i < actual.size(); ++i) {
            difference = std::max(difference, static_cast<double>(std::abs(actual[i] - expected[i])));
        }
        QVERIFY2(difference < 0.01, qPrintable(QString::number(difference)));
    }

    void continuesSeamlesslyAcrossReads() {
        AudioDecoder whole;
        AudioDecoder pieces;
        QVERIFY(whole.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        QVERIFY(pieces.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        std::vector<float> expected(2 * kFrames * AudioDecoder::kChannels);
        std::vector<float> actual(2 * kFrames * AudioDecoder::kChannels);
        whole.read(1000, expected.data(), 2 * kFrames);

        pieces.read(1000, actual.data(), kFrames);
        pieces.read(1000 + kFrames, actual.data() + kFrames * AudioDecoder::kChannels, kFrames);

        QVERIFY(actual == expected);
    }

    void failsOnAFileWithoutAudio() {
        AudioDecoder decoder;

        QVERIFY(!decoder.open(fixture("not-a-video.mp4")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(AudioDecoderTest)
#include "AudioDecoder.test.moc"
