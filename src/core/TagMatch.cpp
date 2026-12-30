#include "core/TagMatch.h"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace duplicity {
namespace {

/* Decodes one UTF-8 code point. */
char32_t next(const std::string& s, size_t& i)
{
    const auto c = static_cast<unsigned char>(s[i++]);
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    char32_t value = extra == 0 ? c : static_cast<char32_t>(c & (0x3F >> extra));
    while (extra-- > 0 && i < s.size()) value = (value << 6) | (static_cast<unsigned char>(s[i++]) & 0x3F);
    return value;
}

void append(std::string& out, char32_t c)
{
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

/* Latin-1 letters without their accents. Returns 0 for a separator. */
char32_t fold(char32_t c)
{
    if (c < 0x80) return std::isalnum(static_cast<int>(c)) ? static_cast<char32_t>(std::tolower(static_cast<int>(c))) : 0;
    if ((c >= 0xC0 && c <= 0xC5) || (c >= 0xE0 && c <= 0xE5)) return 'a';
    if (c == 0xC7 || c == 0xE7) return 'c';
    if ((c >= 0xC8 && c <= 0xCB) || (c >= 0xE8 && c <= 0xEB)) return 'e';
    if ((c >= 0xCC && c <= 0xCF) || (c >= 0xEC && c <= 0xEF)) return 'i';
    if (c == 0xD1 || c == 0xF1) return 'n';
    if ((c >= 0xD2 && c <= 0xD6) || c == 0xD8 || (c >= 0xF2 && c <= 0xF6) || c == 0xF8) return 'o';
    if ((c >= 0xD9 && c <= 0xDC) || (c >= 0xF9 && c <= 0xFC)) return 'u';
    if (c == 0xDD || c == 0xFD || c == 0xFF) return 'y';
    if (c < 0xC0 || (c >= 0x2000 && c <= 0x206F) || (c >= 0x3000 && c <= 0x303F)) return 0;  // punctuation
    return c;
}

std::vector<std::string> split(const std::string& s)
{
    std::istringstream in(s);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back(w);
    return words;
}

double jaroWinkler(const std::string& a, const std::string& b)
{
    if (a == b) return 1.0;
    const int n = static_cast<int>(a.size()), m = static_cast<int>(b.size());
    if (!n || !m) return 0.0;
    const int range = std::max(0, std::max(n, m) / 2 - 1);
    std::vector<bool> usedA(static_cast<size_t>(n)), usedB(static_cast<size_t>(m));
    int matches = 0;
    for (int i = 0; i < n; ++i)
        for (int j = std::max(0, i - range); j <= std::min(m - 1, i + range); ++j)
            if (!usedB[static_cast<size_t>(j)] && a[static_cast<size_t>(i)] == b[static_cast<size_t>(j)]) {
                usedA[static_cast<size_t>(i)] = usedB[static_cast<size_t>(j)] = true;
                ++matches;
                break;
            }
    if (!matches) return 0.0;
    int transpositions = 0;
    for (int i = 0, j = 0; i < n; ++i) {
        if (!usedA[static_cast<size_t>(i)]) continue;
        while (!usedB[static_cast<size_t>(j)]) ++j;
        if (a[static_cast<size_t>(i)] != b[static_cast<size_t>(j)]) ++transpositions;
        ++j;
    }
    const double jaro = (static_cast<double>(matches) / n + static_cast<double>(matches) / m
                         + (matches - transpositions / 2.0) / matches) / 3.0;
    int prefix = 0;
    while (prefix < 4 && prefix < n && prefix < m && a[static_cast<size_t>(prefix)] == b[static_cast<size_t>(prefix)]) ++prefix;
    return jaro + prefix * 0.1 * (1.0 - jaro);
}

/* Word order does not matter. */
double textSimilarity(const std::string& a, const std::string& b)
{
    auto x = split(a), y = split(b);
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    const auto join = [](const std::vector<std::string>& v) {
        std::string s;
        for (const auto& w : v) { if (!s.empty()) s += ' '; s += w; }
        return s;
    };
    return jaroWinkler(join(x), join(y));
}

/* Different words must not look alike just because they share letters. */
double strictSimilarity(const std::string& a, const std::string& b)
{
    const double s = textSimilarity(a, b);
    return s >= 0.9 ? s : s * 0.6;
}

} // namespace

std::string fileStem(const std::string& path)
{
    const auto slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const auto dot = name.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

std::string normalise(const std::string& text)
{
    std::string folded;
    for (size_t i = 0; i < text.size();) {
        const char32_t c = fold(next(text, i));
        if (c) append(folded, c);
        else folded += ' ';
    }
    auto words = split(folded);
    // Leading track number ("01 - Artist - Title").
    if (words.size() > 1 && words[0].size() <= 3 && std::all_of(words[0].begin(), words[0].end(), [](unsigned char c) { return std::isdigit(c); }))
        words.erase(words.begin());
    std::string out;
    for (size_t i = 0; i < words.size(); ++i) {
        if (words[i] == "original" && i + 1 < words.size() && (words[i + 1] == "mix" || words[i + 1] == "version")) { ++i; continue; }
        if (!out.empty()) out += ' ';
        out += words[i];
    }
    return out;
}

float tagScore(const Track& a, const Track& b)
{
    const std::string titleA = normalise(a.tags.title), titleB = normalise(b.tags.title);
    const std::string artistA = normalise(a.tags.artist), artistB = normalise(b.tags.artist);
    const std::string nameA = normalise(fileStem(a.path)), nameB = normalise(fileStem(b.path));
    const double names = strictSimilarity(nameA, nameB);

    if (titleA.empty() || titleB.empty()) {
        // One side has no title: compare "artist title" with the file name.
        const std::string left = titleA.empty() ? nameA : normalise(a.tags.artist + " " + a.tags.title);
        const std::string right = titleB.empty() ? nameB : normalise(b.tags.artist + " " + b.tags.title);
        return static_cast<float>(100.0 * std::max(names, strictSimilarity(left, right)));
    }

    const double title = strictSimilarity(titleA, titleB);
    double score = title * 0.6, weight = 0.6;
    if (!artistA.empty() && !artistB.empty()) {
        score += strictSimilarity(artistA, artistB) * 0.32;
        weight += 0.32;
    }
    const std::string albumA = normalise(a.tags.album), albumB = normalise(b.tags.album);
    if (!albumA.empty() && !albumB.empty()) {
        const double album = strictSimilarity(albumA, albumB);
        // An album differing (single against compilation) costs little.
        score += std::max(album, 0.6) * 0.08;
        weight += 0.08;
    }
    score /= weight;
    if (title < 0.9) score = std::min(score, 0.65);   // different title: not a duplicate by tags
    return static_cast<float>(100.0 * score);
}

std::vector<std::string> titleWords(const Track& t)
{
    const std::string source = t.tags.title.empty() ? fileStem(t.path) : t.tags.title;
    std::vector<std::string> words;
    for (auto& w : split(normalise(source)))
        if (w.size() > 2) words.push_back(w);
    return words;
}

} // namespace duplicity
