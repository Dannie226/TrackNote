#include "account/CollaborationProtocol.hpp"

#include <nlohmann/json.hpp>

using nlohmann::json;

std::string CollaborationProtocol::JoinRequest(const std::string& file,
                                               const std::string& owner) {
    return json{{"file_name", file}, {"owner", owner}}.dump();
}

std::string CollaborationProtocol::AddLocal(const std::string& data) {
    uint64_t id = log.AddLocal(data);
    return json{{"update_id", id}, {"update", data}}.dump();
}

CollaborationProtocol::Result
CollaborationProtocol::Receive(const std::string& line) {
    try {
        auto message = json::parse(line);
        if (!message.is_object() || !message.contains("type") ||
            !message["type"].is_string() || !message.contains("serial_id") ||
            !message["serial_id"].is_number_unsigned())
            throw std::invalid_argument("invalid envelope");
        const auto type = message["type"].get<std::string>();
        const auto serial = message["serial_id"].get<uint64_t>();
        bool valid = false;
        if (type == "update") {
            if (!message.contains("update_data") ||
                !message["update_data"].is_string())
                throw std::invalid_argument("invalid update");
            valid = log.AddRemote(serial,
                                  message["update_data"].get<std::string>());
        } else if (type == "acknowledge" || type == "reserialize") {
            if (!message.contains("update_id") ||
                !message["update_id"].is_number_unsigned())
                throw std::invalid_argument("invalid acknowledgement");
            valid = log.Confirm(message["update_id"].get<uint64_t>(), serial);
        } else if (type == "reset") {
            auto saved = log.Confirmed();
            if (!log.Reset(serial))
                throw std::invalid_argument("incomplete reset");
            error.clear();
            lastReset = std::move(saved);
            return Result::Reset;
        }
        if (!valid)
            throw std::invalid_argument("inconsistent update");
        error.clear();
        return Result::Changed;
    } catch (const std::exception&) {
        error =
            "The collaboration server sent an invalid or inconsistent update";
        return Result::Invalid;
    }
}
