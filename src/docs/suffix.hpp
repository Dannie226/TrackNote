#pragma once

#include <string>
#include <vector>

void ComputeSuffixArray(const std::string& s, std::vector<size_t>& suffixArray);
void FindSubstring(const std::string& search, const std::string& str,
                   const std::vector<size_t>& suffixArray,
                   std::vector<size_t>& indices);
