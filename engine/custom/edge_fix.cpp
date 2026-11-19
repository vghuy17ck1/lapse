// Lapse can miss a short part at the start or end of a file that needs its own
// offset: a cold open before an opening the subtitle's release did not have, or
// a preview after a shorter ending. The split search does not cut off so few
// lines, so they keep the offset of the rest and the result still reads solid.
//
// This tries every block of lines at the start and at the end, finds where each
// one fits best without passing the line next to it, and keeps the block that
// gains the most. It only moves a block lapse left where it barely fits, and
// only when lapse, run on that block alone, puts it in the same place.

#include "custom.h"
#include "../align.h"
#include "../correlate.h"
#include "../log.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>

static const int MIN_LINES = 5;
static const int HEAD_SPAN_MS = 360000;
static const int TAIL_SPAN_MS = 240000;
static const int SEARCH_MS = 300000;
static const int GRID_MS = 100;
static const int MIN_MOVE_MS = 700;
static const int CONFIRM_MS = 500;
static const double MAX_FIT = 0.20;     // share of the block that fits where lapse put it
static const double MIN_GAIN = 0.30;    // how much better it has to fit in the new place
static const double MIN_FIT = 0.40;     // how well it has to fit there, lower against audio than against a subtitle

struct Line {
    int start, end;     // where lapse put it
    int from;           // its start in the file
    int cue;
};

struct Move {
    int first = 0, count = 0, by = 0;
    double before = 0, after = 0;
};

// Best block at one edge. lines[at(k)] is the k-th line counted from that edge.
static bool best_block(const std::vector<Line>& lines, bool head, int timeline_end, Move& out) {
    int n_lines = (int)lines.size();
    auto at = [&](int k) { return head ? k : n_lines - 1 - k; };

    int most = 0;
    while (most + 1 < n_lines) {
        int span = head ? lines[at(most)].start - lines[at(0)].start : lines[at(0)].start - lines[at(most)].start;
        if (span > (head ? HEAD_SPAN_MS : TAIL_SPAN_MS)) break;
        most++;
    }
    if (most < MIN_LINES) return false;

    int grid = 2 * SEARCH_MS / GRID_MS + 1;
    auto offset_of = [&](int g) { return -SEARCH_MS + g * GRID_MS; };
    std::vector<double> sum(grid, 0.0);
    double here = 0;
    bool found = false;
    double best_gain = 0;

    int lo_start = INT_MAX, hi_end = INT_MIN;
    for (int k = 0; k < most; k++) {
        const Line& l = lines[at(k)];
        std::vector<std::pair<int,int>> one = {{l.start, l.end}};
        for (int g = 0; g < grid; g++) sum[g] += align_score(one, offset_of(g));
        here += align_score(one, 0);
        lo_start = std::min(lo_start, l.start);
        hi_end = std::max(hi_end, l.end);

        int n = k + 1;
        if (n < MIN_LINES) continue;

        // The block stays between the start of the film and the next line, or the line before and the end
        const Line& next = lines[at(n)];
        int lo = head ? -lo_start : next.end - lo_start;
        int hi = head ? next.start - hi_end : timeline_end - hi_end;

        int best_g = -1;
        for (int g = 0; g < grid; g++) {
            int d = offset_of(g);
            if (d < lo || d > hi) continue;
            if (best_g < 0 || sum[g] > sum[best_g]) best_g = g;
        }
        if (best_g < 0) continue;

        double before = here / n, after = sum[best_g] / n;
        int d = offset_of(best_g);
        if (after - before < MIN_GAIN || after < MIN_FIT || std::abs(d) < MIN_MOVE_MS) continue;
        double gain = sum[best_g] - here;
        if (!found || gain >= best_gain) {
            found = true;
            best_gain = gain;
            out.first = head ? 0 : n_lines - n;
            out.count = n;
            out.by = d;
            out.before = before;
            out.after = after;
        }
    }
    return found;
}

void custom_fix_edges(const std::vector<std::pair<int,int>>& cues, const std::vector<std::pair<int,int>>& timestamps,
                      const std::vector<std::pair<int,int>>& ref_spans, const std::vector<float>& ref_weights, double coverage,
                      double slope, std::vector<int>& offsets, std::vector<int>& mapping) {
    if (!custom_enabled() || ref_spans.empty() || cues.size() != timestamps.size() || mapping.size() != cues.size()) return;

    std::vector<Line> lines;
    for (int i = 0; i < (int)timestamps.size(); i++) {
        auto [a, b] = timestamps[i];
        if (b <= a) continue;
        int off = offsets[mapping[i]];
        lines.push_back({(int)std::lround(a * (1.0 + slope)) + off, (int)std::lround(b * (1.0 + slope)) + off, a, i});
    }
    if ((int)lines.size() < 2 * MIN_LINES) return;
    std::sort(lines.begin(), lines.end(), [](const Line& x, const Line& y) { return x.from < y.from; });
    int timeline_end = ref_spans.back().second + 60000;

    for (bool head : {true, false}) {
        Move m;
        if (!best_block(lines, head, timeline_end, m)) continue;
        const char* side = head ? "first" : "last";
        if (custom_debug())
            say() << "custom: the " << side << " " << m.count << " lines fit " << m.before << " where they are and "
                  << m.after << " moved " << m.by << " ms\n";
        if (m.before > MAX_FIT) continue;

        std::vector<std::pair<int,int>> block;
        for (int k = m.first; k < m.first + m.count; k++) block.push_back({lines[k].start, lines[k].end});
        // Only as far as the block search went, so a few lines can't lock onto a far-off scene
        Lock check = best_offset(block, ref_spans, ref_weights, coverage, SEARCH_MS);
        if (custom_debug()) say() << "custom: lapse puts that block at " << check.offset << " ms\n";
        if (std::abs(check.offset - m.by) > CONFIRM_MS) continue;

        // Each line of the block gets a new span, so lines outside it that shared one keep theirs
        std::map<int,int> moved;
        std::vector<bool> in_block(cues.size(), false);
        for (int k = m.first; k < m.first + m.count; k++) {
            int cue = lines[k].cue;
            int old = mapping[cue];
            if (!moved.count(old)) {
                moved[old] = (int)offsets.size();
                offsets.push_back(offsets[old] + check.offset);
            }
            mapping[cue] = moved[old];
            in_block[cue] = true;
            lines[k].start += check.offset;
            lines[k].end += check.offset;
        }

        // Lines left out of the measuring follow the nearest line in the file, when that line moved
        for (int i = 0; i < (int)cues.size(); i++) {
            if (timestamps[i].second > timestamps[i].first || cues[i].second <= cues[i].first) continue;
            auto near = std::min_element(lines.begin(), lines.end(), [&](const Line& x, const Line& y) {
                return std::abs(x.from - cues[i].first) < std::abs(y.from - cues[i].first);
            });
            if (in_block[near->cue]) mapping[i] = mapping[near->cue];
        }

        say() << "custom: moving the " << side << " " << m.count << " lines by " << check.offset << " ms\n";
    }
}
