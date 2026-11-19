// Fansub ASS files carry signs, song lyrics and karaoke next to the dialogue.
// None of it is speech, and against the sound of the film it can pull the
// answer away or make lapse give up. It is left out of the measuring the same
// way [door slams] are, and still moves with the lines around it.

#include "custom.h"
#include "../srt_parser.h"
#include "../log.h"

#include <cctype>
#include <filesystem>
#include <sstream>

static bool sign_style(const std::string& style) {
    static const char* words[] = {
        "sign", "signs", "title", "song", "lyrics", "kara", "karaoke", "romaji", "kanji", "insert",
        "eyecatch", "op", "ed", "opening", "ending", "ts", "typeset", "typesetting", "credit", "credits", "staff"
    };
    std::string word;
    for (size_t i = 0; i <= style.size(); i++) {
        unsigned char c = i < style.size() ? (unsigned char)style[i] : ' ';
        if (std::isalpha(c)) {
            word += (char)std::tolower(c);
            continue;
        }
        for (const char* w : words)
            if (word == w) return true;
        word.clear();
    }
    return false;
}

// \pos and \move place a line on the picture, \k times karaoke syllables.
static bool typeset_tags(const std::string& text) {
    if (text.find("\\pos(") != std::string::npos || text.find("\\move(") != std::string::npos) return true;
    for (size_t i = text.find('\\'); i != std::string::npos; i = text.find('\\', i + 1)) {
        size_t at = i + 1;
        if (at >= text.size() || (text[at] != 'k' && text[at] != 'K')) continue;
        at++;
        if (at < text.size() && (text[at] == 'f' || text[at] == 'o')) at++;
        if (at < text.size() && std::isdigit((unsigned char)text[at])) return true;
    }
    return false;
}

std::vector<std::pair<int,int>> custom_drop_sign_cues(const std::vector<std::pair<int,int>>& timestamps, const std::string& path, int* dropped) {
    if (!custom_enabled()) return timestamps;
    std::string kind = subtitle_kind(path);
    if (kind != ".ass" && kind != ".ssa") return timestamps;

    // One entry per Dialogue line, in the same order read_ass and ass_cue_text use
    std::vector<bool> sign;
    std::istringstream file(load_text(path));
    std::string line;
    int fields = 9;
    int style_col = 3;
    while (getline(file, line)) {
        if (line.rfind("Format:", 0) == 0) {
            std::vector<size_t> commas = ass_commas(line);
            if (!commas.empty()) fields = (int)commas.size();
            for (int i = 0; i < (int)commas.size(); i++) {
                size_t from, len;
                if (ass_field(line, commas, i, from, len) && trim(line.substr(from, len)) == "Style") style_col = i;
            }
            continue;
        }
        if (line.rfind("Dialogue:", 0) != 0) continue;

        std::vector<size_t> commas = ass_commas(line);
        if ((int)commas.size() < fields) { sign.push_back(false); continue; }
        size_t from, len;
        std::string style = ass_field(line, commas, style_col, from, len) ? trim(line.substr(from, len)) : "";
        sign.push_back(sign_style(style) || typeset_tags(line.substr(commas[fields - 1] + 1)));
    }
    if (sign.size() != timestamps.size()) return timestamps;

    std::vector<std::pair<int,int>> kept = timestamps;
    int gone = 0, real = 0;
    for (size_t i = 0; i < kept.size(); i++) {
        if (kept[i].second <= kept[i].first) continue;
        if (sign[i]) { kept[i] = {0, 0}; gone++; }
        else real++;
    }
    if (real < MIN_CUES || gone == 0) return timestamps;

    say() << "custom: leaving out " << gone << " sign, song and karaoke lines in " << std::filesystem::path(path).filename().string() << "\n";
    if (dropped) *dropped += gone;
    return kept;
}
