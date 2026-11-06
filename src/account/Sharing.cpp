#include "./Sharing.hpp"

#include "./Account.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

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

using json = nlohmann::json;

static std::string Post(const ServerClient& server, const char* path,
                        const json& body) {
    ServerResponse response;
    return RequestError(server.post(path, body.dump(), response), response);
}

static json ShareBody(const std::string& noteName, const Share& share) {
    return {{"note_name", noteName},
            {"share_email", share.email},
            {"permission_level",
             share.role == Role::Editor ? "Editor" : "Viewer"}};
}

std::string SendShare(const ServerClient& server, const std::string& noteName,
                      const Share& share) {
    return Post(server, "/notes/share", ShareBody(noteName, share));
}

std::string SendRoleChange(const ServerClient& server,
                           const std::string& noteName, const Share& share) {
    return Post(server, "/notes/update_share", ShareBody(noteName, share));
}

std::string SendUnshare(const ServerClient& server,
                        const std::string& noteName, const std::string& email) {
    return Post(server, "/notes/unshare",
                {{"note_name", noteName}, {"share_email", email}});
}

bool ParseSharedWith(const std::string& body, std::vector<Share>& out) {
    std::vector<Share> shares;
    try {
        json reply = json::parse(body);
        for (const json& person : reply.at("people")) {
            std::string level = person.at("permission").get<std::string>();
            if (level != "Editor" && level != "Viewer") {
                continue;
            }
            shares.push_back({person.at("email").get<std::string>(),
                              level == "Editor" ? Role::Editor
                                                : Role::Viewer});
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(shares);
    return true;
}

std::string FetchSharedWith(const ServerClient& server,
                            const std::string& noteName,
                            std::vector<Share>& out) {
    ServerResponse response;
    std::string error = RequestError(
        server.get("/notes/shared_with/" + EscapePathPart(noteName),
                   response),
        response);
    if (error.empty() && !ParseSharedWith(response.body, out)) {
        error = "The server's share list couldn't be read";
    }
    return error;
}

// The id is base64url text, which goes in the link as is
static bool IsPublicId(const std::string& id) {
    return !id.empty() &&
           std::all_of(id.begin(), id.end(), [](unsigned char c) {
               return std::isalnum(c) || c == '-' || c == '_';
           });
}

std::string FetchPublicState(const ServerClient& server,
                             const std::string& noteName, PublicState& out) {
    ServerResponse response;
    if (!server.get("/notes/public_id/" + EscapePathPart(noteName),
                    response)) {
        return "Couldn't reach the server";
    }
    if (response.status != 200) {
        out = {};
        return "";
    }
    if (!IsPublicId(response.body)) {
        return "The server's public link couldn't be read";
    }
    out = {true, response.body};
    return "";
}

std::string SendPublish(const ServerClient& server,
                        const std::string& noteName, PublicState& out) {
    std::string error =
        Post(server, "/notes/publish", {{"note_name", noteName}});
    if (!error.empty()) {
        // It fails the same way for a note that was never uploaded
        return error + ". Save the note to the cloud first";
    }
    error = FetchPublicState(server, noteName, out);
    if (error.empty() && !out.isPublic) {
        error = "The note was made public, but its link couldn't be found";
    }
    return error;
}

std::string SendUnpublish(const ServerClient& server,
                          const std::string& noteName, PublicState& out) {
    std::string error =
        Post(server, "/notes/unpublish", {{"note_name", noteName}});
    if (error.empty()) {
        out = {};
    }
    return error;
}

std::string PublicNoteLink(const std::string& id) {
    // The server's web viewer, at the address the app signs in to
    return "https://tracknoteapp.com/public/" + id;
}
