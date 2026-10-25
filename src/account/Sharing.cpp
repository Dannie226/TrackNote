#include "./Sharing.hpp"

#include "./Account.hpp"

#include <algorithm>
#include <cctype>

const char* RoleName(Role role) {
    static const char* kNames[] = {"Can view", "Can edit", "Owner"};
    return kNames[static_cast<int>(role)];
}

static std::string Normalize(const std::string& email) {
    size_t start = email.find_first_not_of(" \t");
    size_t end = email.find_last_not_of(" \t");
    std::string out =
        start == std::string::npos ? "" : email.substr(start, end - start + 1);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string AddShare(std::vector<Share>& shares, const std::string& email,
                     Role role, const std::string& ownerEmail) {
    std::string address = Normalize(email);
    if (!IsValidEmail(address)) {
        return "Enter a valid email";
    }
    if (address == Normalize(ownerEmail)) {
        return "You already own this note";
    }
    if (role == Role::Owner) {
        return "A note has one owner";
    }
    for (Share& share : shares) {
        if (share.email == address) {
            if (share.role == role) {
                return address + " already " +
                       (role == Role::Editor ? "can edit" : "can view");
            }
            share.role = role;
            return "";
        }
    }
    shares.push_back({address, role});
    return "";
}
