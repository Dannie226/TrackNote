#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
 * SHA-256 of some bytes, as 64 lowercase hex characters. Used to check
 * that a downloaded plugin is the one the marketplace listed
 */
std::string Sha256Hex(const uint8_t* data, size_t size);
std::string Sha256Hex(const std::vector<uint8_t>& data);
