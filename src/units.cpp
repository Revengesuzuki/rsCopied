// SPDX-License-Identifier: GPL-3.0-or-later
#include "units.hpp"

#include <algorithm>
#include <stdexcept>

namespace rsc {
namespace {

constexpr std::uint64_t kSeed = 0xcbf29ce484222325ull;
constexpr std::uint64_t kPrime = 0x100000001b3ull;
constexpr std::size_t kMostUnits = 1u << 24;  // upstream's biggest file has far fewer than a million
constexpr int kMostOpen = 64;                 // raw strings without an end before it is clear that these are none

std::uint64_t mix(std::uint64_t h) {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ull;
    return h ^ (h >> 33);
}

bool blank(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool word(char c) {
    return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
           static_cast<unsigned char>(c) >= 0x80;
}

// Checking a file out of RCS, CVS or Subversion turns "$Id$" into "$Id: a.c,v 1.2 ... $",
// and the import into Git or an export may turn it back. If text goes on with such a
// keyword at i, returns where its colon is and sets end to the last dollar sign.
std::size_t filled_in(std::string_view text, std::size_t i, std::size_t& end) {
    static constexpr std::string_view kWords[] = {
        "Author", "Date", "Header", "Id", "Locker", "Log", "Name", "RCSfile", "Revision", "Source", "State",
        "HeadURL", "LastChangedBy", "LastChangedDate", "LastChangedRevision", "Rev", "URL",
        "DragonFly", "FreeBSD", "NetBSD", "OpenBSD"};
    if (text[i] != '$') return 0;
    std::size_t colon = i + 1;
    while (colon < text.size() && word(text[colon])) ++colon;
    if (colon == text.size() || text[colon] != ':') return 0;
    end = text.find_first_of("$\"\n", colon);
    if (end == std::string_view::npos || text[end] != '$') return 0;
    for (std::string_view w : kWords)
        if (w == text.substr(i + 1, colon - i - 1)) return colon;
    return 0;
}

class Splitter {
public:
    explicit Splitter(std::string_view s) : s_(s) {}

    Source run() {
        if (s_.substr(0, 3) == "\xef\xbb\xbf") p_ = 3;
        std::uint64_t text = kSeed;
        for (std::size_t i = p_; i < s_.size(); ++i) {
            char c = s_[i];
            if (!blank(c)) text = (text ^ static_cast<unsigned char>(c)) * kPrime;
            std::size_t end = 0;
            if (std::size_t colon = c == '$' ? filled_in(s_, i, end) : 0) {
                for (++i; i < colon; ++i) text = (text ^ static_cast<unsigned char>(s_[i])) * kPrime;
                i = end - 1;
            }
        }
        out_.text = mix(text);

        while (p_ < s_.size()) step();
        flush();

        std::uint64_t code = kSeed;
        for (const Unit& u : out_.units) code = mix(code ^ u.hash) * kPrime;
        out_.code = mix(code);
        return std::move(out_);
    }

private:
    char at(std::size_t i) const { return i < s_.size() ? s_[i] : '\0'; }

    // Length of a backslash-newline at i, or 0.
    std::size_t splice(std::size_t i) const {
        if (at(i) != '\\') return 0;
        if (at(i + 1) == '\n') return 2;
        return at(i + 1) == '\r' && at(i + 2) == '\n' ? 3 : 0;
    }

    void put(char c) {
        if (unit_.empty()) first_ = line_;
        // Keep "int a" apart from "inta" and "- -a" from "--a".
        if (gap_ && !unit_.empty()) {
            char l = unit_.back();
            bool sticks = l == c && (c == '+' || c == '-' || c == '&');
            if ((word(l) && word(c)) || sticks || name_gap()) unit_ += ' ';
        }
        gap_ = string_ = false;
        unit_ += c;
        end_ = line_;
    }

    // "#define A (x)" and "#define A(x)" mean different things.
    bool name_gap() {
        if (named_ || !directive_ || unit_.compare(0, 8, "#define ") != 0) return false;
        named_ = true;
        return unit_.find_first_of(" (", 8) == std::string::npos;
    }

    void flush() {
        gap_ = string_ = false;
        if (unit_.empty()) return;
        if (cut_) join_keywords();
        if (out_.units.size() == kMostUnits) throw std::runtime_error("too many statements");
        Unit u;
        u.hash = hash_bytes(unit_) & ((1ull << kUnitBits) - 1);
        u.line = first_;
        u.last = end_;
        u.size = static_cast<std::uint32_t>(unit_.size());
        u.include = unit_.compare(0, 8, "#include") == 0;
        u.words = words_;
        words_ = asm_ = named_ = cut_ = false;
        out_.units.push_back(u);
        unit_.clear();
    }

    // A formatter may cut "$Id: a.c 7 joe $" in two as well.
    void join_keywords() {
        std::string out;
        std::size_t from = 0, end = 0;
        for (std::size_t i = 0; (i = unit_.find('$', i)) != std::string::npos; ++i)
            if (std::size_t colon = filled_in(unit_, i, end)) {
                out.append(unit_, from, colon - from);
                from = i = end;
            }
        if (from) unit_ = out.append(unit_, from);
    }

    void newline() {
        ++line_;
        ++p_;
        gap_ = true;
        if (directive_) {
            flush();
            directive_ = false;
        }
        bol_ = true;
    }

    void comment_line() {
        while (p_ < s_.size() && s_[p_] != '\n') {
            if (std::size_t n = splice(p_)) {
                p_ += n;
                ++line_;
            } else {
                ++p_;
            }
        }
        gap_ = true;
    }

    void comment_block() {
        p_ += 2;
        while (p_ < s_.size() && !(s_[p_] == '*' && at(p_ + 1) == '/')) {
            if (s_[p_] == '\n') ++line_;
            ++p_;
        }
        p_ = p_ < s_.size() ? p_ + 2 : p_;
        gap_ = true;
    }

    void literal(char q) {
        words_ = true;
        // "a" "b" is "ab". Formatters cut long strings like that.
        const bool joined = q == '"' && string_ && !unit_.empty() && !in_escape(at(p_ + 1));
        if (joined) {
            unit_.pop_back();
            gap_ = false;
            cut_ = true;
        } else {
            put(q);
            prefix_ = prefix_end_ == p_ ? next_prefix_ : std::string_view();
        }
        // An empty part leaves the escape sequence before it as open as it was.
        if (!joined || at(p_ + 1) != q) part_ = unit_.size();
        ++p_;
        bool closed = false;
        while (p_ < s_.size() && s_[p_] != '\n') {
            if (std::size_t n = splice(p_)) {
                p_ += n;
                ++line_;
                continue;
            }
            std::size_t end = 0;
            if (std::size_t colon = filled_in(s_, p_, end)) {
                unit_ += s_.substr(p_, colon - p_);
                unit_ += '$';
                p_ = end + 1;
                continue;
            }
            if (asm_ && asm_blanks()) continue;
            char c = s_[p_++];
            if (c == '\r' && at(p_) == '\n') break;
            unit_ += c;
            if (c == q) {
                closed = true;
                break;
            }
            if (c == '\\' && p_ < s_.size() && s_[p_] != '\n') unit_ += s_[p_++];
        }
        string_ = closed && q == '"';
        end_ = line_;
    }

    // Whether the string that has just ended would swallow c as part of its last
    // escape sequence: "\x1" "2" is not "\x12".
    bool in_escape(char c) const {
        auto hex = [](char d) { return digit(d) || (d >= 'a' && d <= 'f') || (d >= 'A' && d <= 'F'); };
        if (!hex(c)) return false;
        std::size_t i = unit_.size() - 1;
        while (i > part_ && (hex(unit_[i - 1]) || unit_[i - 1] == 'x')) --i;
        if (i == part_) return false;  // the part before was closed off when this one was joined
        std::size_t slashes = 0;
        while (slashes < i && unit_[i - 1 - slashes] == '\\') ++slashes;
        return slashes % 2 == 1;
    }

    // An assembler does not care how much space there is, and none is needed around
    // the end of a line. Formatters turn the tabs in such strings into blanks.
    bool asm_blanks() {
        auto tab = [&](std::size_t i) { return at(i) == '\\' && at(i + 1) == 't'; };
        std::size_t i = p_;
        while (at(i) == ' ' || at(i) == '\t' || tab(i)) i += at(i) == '\\' ? 2 : 1;
        bool before = at(i) == '\\' && at(i + 1) == 'n';
        // The blanks may go on from the string before this one.
        if (before && unit_.back() == ' ') unit_.pop_back();
        if (i == p_) return false;
        p_ = i;
        bool after = unit_.size() > 1 && unit_.compare(unit_.size() - 2, 2, "\\n") == 0;
        if (!before && !after && unit_.back() != ' ') unit_ += ' ';
        return true;
    }

    // Called with p_ on the quote of R"delim(...)delim".
    bool raw_literal() {
        std::size_t open = s_.substr(p_, 18).find('(');
        if (open == std::string_view::npos || open_ > kMostOpen) return false;
        open += p_;
        std::string close = ")" + std::string(s_.substr(p_ + 1, open - p_ - 1)) + "\"";
        std::size_t e = s_.find(close, open);
        if (e == std::string_view::npos) {
            ++open_;
            return false;
        }
        e += close.size();
        for (; p_ < e; ++p_) {
            if (s_[p_] == '\n') ++line_;
            if (s_[p_] != '\r') unit_ += s_[p_];
        }
        end_ = line_;
        return true;
    }

    void word_run() {
        const std::size_t from = p_;
        bool number = digit(s_[p_]);
        words_ |= !number;
        put(s_[p_++]);
        while (p_ < s_.size()) {
            char c = s_[p_];
            if (word(c) || (number && (c == '.' || (c == '\'' && word(at(p_ + 1)))))) {
                unit_ += c;
                ++p_;
            } else {
                break;
            }
        }
        std::string_view w = s_.substr(from, p_ - from);
        asm_ |= w == "asm" || w == "__asm" || w == "__asm__" || w == "__ASM";
        if (at(p_) == '"' && unit_.back() == 'R') raw_literal();
        if (w == "L" || w == "u" || w == "U" || w == "u8") next_prefix_ = w, prefix_end_ = p_;
    }

    void step() {
        char c = s_[p_];
        if (c == '\n') return newline();
        if (blank(c)) {
            gap_ = true;
            ++p_;
            return;
        }
        if (std::size_t n = splice(p_)) {
            p_ += n;
            ++line_;
            gap_ = true;
            return;
        }
        if (c == '/' && at(p_ + 1) == '/') return comment_line();
        if (c == '/' && at(p_ + 1) == '*') return comment_block();
        if (c == '#' && bol_ && !directive_) {
            flush();
            directive_ = true;
        }
        bol_ = false;
        if (c == '"' || c == '\'') return literal(c);
        // L"a" L"b" is L"ab".
        if (const std::size_t n = prefix_.size(); string_ && n && s_.substr(p_, n) == prefix_ && at(p_ + n) == '"' && !in_escape(at(p_ + n + 1))) {
            p_ += n;
            return literal('"');
        }
        if (word(c)) return word_run();
        put(c);
        ++p_;
        if (directive_) return;
        if (c == ';' || c == '{' || c == '}' || (c == ',' && unit_.size() >= 48)) flush();
    }

    std::string_view s_;
    std::size_t p_ = 0;
    std::uint32_t line_ = 1, first_ = 1, end_ = 1;
    std::string unit_;
    bool gap_ = false, bol_ = true, directive_ = false, words_ = false, asm_ = false;
    bool string_ = false;  // the unit ends with a plain string
    bool named_ = false;   // the unit is past the name of a macro
    bool cut_ = false;     // the unit has a string that was written in parts
    std::string_view prefix_, next_prefix_; // of that string and of the one that may start at prefix_end_
    std::size_t prefix_end_ = 0;
    std::size_t part_ = 0; // where the last part of that string starts in the unit
    int open_ = 0;         // raw strings without an end so far
    Source out_;
};

} // namespace

std::uint64_t hash_bytes(std::string_view s) {
    std::uint64_t h = kSeed;
    for (char c : s) h = (h ^ static_cast<unsigned char>(c)) * kPrime;
    return mix(h);
}

Source split_units(std::string_view text) {
    if (!old_mac(text)) return Splitter(text).run();
    std::string lines(text);
    std::replace(lines.begin(), lines.end(), '\r', '\n');
    return Splitter(lines).run();
}

bool old_mac(std::string_view text) {
    return text.find('\n') == std::string_view::npos && text.find('\r') != std::string_view::npos;
}

} // namespace rsc
