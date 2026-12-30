#include "core/Grouping.h"
#include "core/TagMatch.h"
#include <catch2/catch_test_macros.hpp>

using namespace duplicity;

namespace {

Track tagged(const std::string& path, const std::string& artist, const std::string& title)
{
    Track t;
    t.path = path;
    t.tags.artist = artist;
    t.tags.title = title;
    return t;
}

std::shared_ptr<const Track> file(const std::string& format, int bitrate, bool lossless, int rate = 44100)
{
    auto t = std::make_shared<Track>();
    t->info = { 200.0, rate, 2, 16, bitrate, format, lossless };
    return t;
}

/* Ids of the marked files for a base (id 1) and members 2, 3, ... */
std::vector<int> marked(std::vector<std::shared_ptr<const Track>> files, float content = 98.0f, bool extraCopies = true)
{
    TrackMap map;
    Group group { 1, {} };
    for (size_t i = 0; i < files.size(); ++i) {
        const int id = static_cast<int>(i) + 1;
        map[id] = files[i];
        if (id > 1) group.members.push_back({ id, content, -1 });
    }
    return lowerQualityCopies(group, map, 95.0f, extraCopies);
}

} // namespace

TEST_CASE("REQ-AUD-001 tags: same song written differently")
{
    const auto a = tagged("/m/01 - Artist - Title.mp3", "Artist", "Title");
    const auto b = tagged("/m/title - ARTIST (Original Mix).flac", "ARTIST", "Title (Original Mix)");
    CHECK(tagScore(a, b) >= 90.0f);
}

TEST_CASE("REQ-AUD-001 tags: different titles by one artist")
{
    const auto a = tagged("/m/a.mp3", "Solar Drift", "Glass Horizon");
    const auto b = tagged("/m/b.mp3", "Solar Drift", "Quiet Meridian");
    CHECK(tagScore(a, b) < 70.0f);
}

TEST_CASE("REQ-AUD-001 tags: accents and word order")
{
    const auto a = tagged("/m/a.mp3", "Éloïse", "Été indien");
    const auto b = tagged("/m/b.mp3", "eloise", "indien ete");
    CHECK(tagScore(a, b) >= 90.0f);
}

TEST_CASE("REQ-AUD-004 every enabled method must reach its threshold")
{
    // Nearly identical titles, completely different audio.
    const auto song = [](const std::string& title, std::uint32_t seed) {
        auto t = std::make_shared<Track>(tagged("/m/" + title + ".flac", "Solar Drift", title));
        t->info.duration = 40;
        for (int i = 0; i < 400; ++i) {
            seed = seed * 1664525u + 1013904223u;
            t->features.fingerprint.push_back(seed);
            for (int b = 0; b < kBands; ++b) t->features.bands.push_back(static_cast<std::uint8_t>((seed >> (b % 24)) & 0xff));
        }
        t->features.lastFrame = 400;
        return std::shared_ptr<const Track>(t);
    };
    const auto a = song("Glass Horizon Rain", 1), b = song("Glass Horizon Solace", 987654);
    REQUIRE(tagScore(*a, *b) >= 75.0f);

    const auto found = [&](bool tagsOn, bool contentOn, std::shared_ptr<const Track> x, std::shared_ptr<const Track> y) {
        MatchOptions options;
        options.tagsOn = tagsOn;
        options.contentOn = contentOn;
        options.content = 95;
        options.exhaustive = true;
        Matcher matcher(options);
        matcher.add(1, x);
        return !matcher.add(2, y).empty();
    };
    CHECK_FALSE(found(true, true, a, b));    // tags pass, content does not
    CHECK(found(true, false, a, b));         // tags alone
    CHECK_FALSE(found(false, true, a, b));   // content alone
    const auto renamed = song("Something Else Entirely", 1);
    CHECK(found(false, true, a, renamed));        // same audio
    CHECK_FALSE(found(true, true, a, renamed));   // same audio, tags do not pass
}

TEST_CASE("REQ-MARK-004 pre-selection")
{
    const auto flac = file("FLAC", 940, true);
    const auto wav = file("WAV", 1411, true);
    const auto alac = file("ALAC", 900, true);
    const auto mp3 = file("MP3", 320, false);
    const auto mp3Low = file("MP3", 128, false);
    const auto aac = file("AAC", 256, false);

    CHECK(marked({ flac, mp3 }) == std::vector<int> { 2 });
    CHECK(marked({ flac, aac }) == std::vector<int> { 2 });
    CHECK(marked({ flac, wav }).empty());
    CHECK(marked({ flac, alac }).empty());
    CHECK(marked({ flac, wav, mp3Low }) == std::vector<int> { 3 });
    CHECK(marked({ mp3Low, mp3 }) == std::vector<int> { 1 });
    CHECK(marked({ flac, flac }) == std::vector<int> { 2 });
    CHECK(marked({ flac, mp3 }, 80.0f).empty());
    CHECK(marked({ flac, file("FLAC", 2000, true, 96000) }) == std::vector<int> { 1 });
}

TEST_CASE("REQ-RES-004 Mark all lower quality leaves the extra copies of a format alone")
{
    const auto flac = file("FLAC", 940, true);
    const auto wav = file("WAV", 1411, true);
    const auto mp3 = file("MP3", 320, false);
    const auto mp3Low = file("MP3", 128, false);
    CHECK(marked({ flac, flac, flac, flac }, 98.0f, false).empty());          // four FLAC: none is lower quality
    CHECK(marked({ flac, flac, mp3 }, 98.0f, false) == std::vector<int> { 3 });   // only the MP3
    CHECK(marked({ wav, flac, mp3, mp3Low }, 98.0f, false) == std::vector<int> { 3, 4 });
    CHECK(marked({ mp3, mp3 }, 98.0f, false).empty());
    CHECK(marked({ flac, mp3 }, 80.0f, false).empty());                       // not confirmed as the same recording
    CHECK(marked({ flac, flac }) == std::vector<int> { 2 });                  // the pre-selection still removes the extra copy
}

TEST_CASE("REQ-RES-003 a group never presents an unrelated file as duplicate of its base")
{
    TrackMap map { { 1, file("FLAC", 900, true) }, { 2, file("MP3", 320, false) }, { 3, file("MP3", 128, false) } };
    const auto groups = buildGroups(map, { { 1, 2, 99, -1 }, { 2, 3, 99, -1 } });
    for (const auto& g : groups)
        for (const auto& m : g.members) CHECK_FALSE((g.base == 1 && m.id == 3));
    size_t listed = 0;
    for (const auto& g : groups) listed += g.members.size();
    CHECK(listed >= 2);
}
