#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The levels in the note permissions table
enum class Role : uint8_t { Viewer, Editor, Owner };

const char* RoleName(Role role);

struct Share {
    std::string email;
    Role role = Role::Viewer;
};

/*
 * Gives email the role on a note, or changes the role if they already
 * have one. Emails are compared ignoring case. Returns why it can't,
 * or empty if it worked. Whether the email has an account is up to
 * the server
 */
std::string AddShare(std::vector<Share>& shares, const std::string& email,
                     Role role, const std::string& ownerEmail);
