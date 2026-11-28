#pragma once

#include <string>
#include <string_view>
#include <vector>

void ComputeSuffixArray(const std::string& s, std::vector<size_t>& suffixArray);
void FindSubstring(std::string_view search, const std::string& str,
                   const std::vector<size_t>& suffixArray,
                   std::vector<size_t>& indices);
