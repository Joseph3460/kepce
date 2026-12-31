#include <QTest>
#include <random>
#include <set>

#include "segments.h"
using namespace kepce;
static constexpr int64_t M = 1 << 20;

class TestSegments : public QObject {
  Q_OBJECT
 private slots:
  void splitsInHalf() {
    SegmentMap m(8 * M);
    const int a = *m.claim();
    QVERIFY((m.at(a) == Segment{0, 8 * M, 0}));
    const int b = *m.claim();
    QVERIFY((m.at(a) == Segment{0, 4 * M, 0}));
    QVERIFY((m.at(b) == Segment{4 * M, 8 * M, 4 * M}));
  }
  void splitsRemainingPart() {
    SegmentMap m(8 * M);
    const int a = *m.claim();
    QCOMPARE(m.advance(a, 2 * M), 2 * M);
    QCOMPARE(m.at(*m.claim()).begin, 5 * M);
    QCOMPARE(m.at(a).end, 5 * M);
  }
  void watchingClaimsNearby() {
    const int64_t W = SegmentMap::kWatchChunk;
    SegmentMap m(100 * M);
    const int a = *m.claim();
    m.advance(a, M);
    // Aynı yer: süren bağlantının önü 4'er MB'lık parçalarla doldurulur.
    QVERIFY((m.at(*m.claimNear(0)) == Segment{M + W, M + 2 * W, M + W}));
    QVERIFY((m.at(*m.claimNear(0)) == Segment{M + 2 * W, M + 3 * W, M + 2 * W}));
    // Uzağa atlandı: tam istenen yerden başlar.
    QCOMPARE(m.at(*m.claimNear(70 * M)).pos, 70 * M);
    QCOMPARE(m.at(*m.claimNear(70 * M)).pos, 70 * M + W);
  }
  void watchingStillFinishesEverything() {
    std::mt19937 random(7);
    for (int round = 0; round < 200; ++round) {
      const int64_t size = static_cast<int64_t>(random() % (64 * M)) + 1;
      SegmentMap m(size);
      std::vector<int> owned;
      int steps = 0;
      while (!m.complete()) {
        QVERIFY(++steps < 100000);
        if (owned.size() < 4)
          if (const auto id = m.claimNear(static_cast<int64_t>(random()) % size)) owned.push_back(*id);
        QVERIFY(!owned.empty());
        const size_t i = random() % owned.size();
        m.advance(owned[i], static_cast<int64_t>(random() % (3 * M)));
        const bool done = m.at(owned[i]).pos == m.at(owned[i]).end;
        if (done || random() % 8 == 0) m.release(owned[i]), owned.erase(owned.begin() + static_cast<long>(i));
      }
      int64_t expected = 0;  // boşluk ve çakışma yok
      for (const Segment& s : m.snapshot()) {
        QCOMPARE(s.begin, expected);
        expected = s.end;
      }
      QCOMPARE(expected, size);
    }
  }
  void respectsMinimumSplit() {
    SegmentMap small(M - 1);
    QVERIFY(small.claim());
    QVERIFY(!small.claim());
    SegmentMap exact(M);
    QVERIFY(exact.claim());
    QVERIFY(exact.claim());
    QVERIFY(!exact.claim());
  }
  void releasedSegmentIsReused() {
    SegmentMap m(8 * M);
    const int a = *m.claim();
    m.advance(a, 100);
    m.release(a);
    const int b = *m.claim();
    QCOMPARE(m.at(b).pos, 100);
    QCOMPARE(m.at(b).end, 8 * M);
  }
  void advanceStopsAtEnd() {
    SegmentMap m(10);
    const int a = *m.claim();
    QCOMPARE(m.advance(a, 50), 10);
    QVERIFY(m.complete());
    QVERIFY(!m.claim());
  }
  void emptyAndUnknownSize() {
    QVERIFY(SegmentMap(0).complete());
    SegmentMap m(-1);
    const int a = *m.claim();
    QVERIFY(!m.claim());
    m.advance(a, 5 * M);
    QVERIFY(!m.complete());
    m.markEof(a);
    QVERIFY(m.complete());
    QCOMPARE(m.downloaded(), 5 * M);
  }
  void restoresSnapshot() {
    SegmentMap m(8 * M);
    m.advance(*m.claim(), 7);
    m.claim();
    SegmentMap r(m.snapshot());
    QCOMPARE(r.downloaded(), 7);
    QCOMPARE(r.at(*r.claim()).pos, 7);
    QCOMPARE(r.at(*r.claim()).pos, 4 * M + 3);
  }
  void staysConsistentUnderRandomUse() {
    std::mt19937 rng(42);
    constexpr int64_t size = 64 * M;
    SegmentMap m(size);
    std::set<int> owned;
    int64_t total = 0;
    for (int i = 0; i < 10000; ++i) {
      const auto pick = [&] { auto it = owned.begin(); std::advance(it, rng() % owned.size()); return *it; };
      switch (rng() % 3) {
        case 0:
          if (auto id = m.claim()) QVERIFY(owned.insert(*id).second);
          break;
        case 1:
          if (!owned.empty()) total += m.advance(pick(), rng() % 50000);
          break;
        case 2:
          if (!owned.empty()) { const int id = pick(); m.release(id); owned.erase(id); }
      }
      int64_t at = 0;
      for (const Segment& s : m.snapshot()) {
        QCOMPARE(s.begin, at);
        QVERIFY(s.begin <= s.pos && s.pos <= s.end && s.begin < s.end);
        at = s.end;
      }
      QCOMPARE(at, size);
      QCOMPARE(m.downloaded(), total);
    }
  }
};
QTEST_APPLESS_MAIN(TestSegments)
#include "test_segments.moc"
