#pragma once

#include <cstddef>
#include <string>

constexpr size_t kMinPasswordLength = 8;

/*
 * Something before an @ and a dotted domain after it, with no spaces.
 * The server is what knows if the address really exists
 */
bool IsValidEmail(const std::string& email);

/*
 * Why the new password can't be used, or empty if it can
 */
std::string PasswordError(const std::string& current, const std::string& next,
                          const std::string& confirm);
