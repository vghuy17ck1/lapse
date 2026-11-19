// Additions kept in this fork only. They live in engine/custom so a rebase on
// upstream only has to carry the few lines in main.cpp and CMakeLists.txt that
// call them. LAPSE_CUSTOM=0 turns all of them off.

#pragma once
#include <string>
#include <utility>
#include <vector>

bool custom_enabled();
bool custom_debug();

// Marks ASS sign, song and karaoke lines as {0,0} the way drop_junk_cues does,
// so they get no vote but still move with the lines around them.
std::vector<std::pair<int,int>> custom_drop_sign_cues(const std::vector<std::pair<int,int>>& timestamps, const std::string& path, int* dropped);

// Gives a short block at the start or end of the file its own offset when
// lapse left it where it barely fits and lapse itself agrees on the new place.
void custom_fix_edges(const std::vector<std::pair<int,int>>& cues, const std::vector<std::pair<int,int>>& timestamps,
                      const std::vector<std::pair<int,int>>& ref_spans, const std::vector<float>& ref_weights, double coverage,
                      double slope, std::vector<int>& offsets, std::vector<int>& mapping);
