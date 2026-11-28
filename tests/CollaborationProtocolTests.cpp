#include "account/CollaborationProtocol.hpp"
#include "Check.hpp"
#include <nlohmann/json.hpp>

using nlohmann::json;

int main() {
    auto join = json::parse(CollaborationProtocol::JoinRequest("a\"b.trkn", "owner@example.com"));
    CHECK(join["file_name"] == "a\"b.trkn");
    CHECK(join["owner"] == "owner@example.com");
    CollaborationProtocol protocol;
    auto local = json::parse(protocol.AddLocal("mine"));
    CHECK(local["update_id"] == 0);
    CHECK(local["update"] == "mine");
    CHECK(protocol.Receive(R"({"type":"update","serial_id":0,"update_id":0,"update_data":"theirs"})") == CollaborationProtocol::Result::Changed);
    CHECK(protocol.Receive(R"({"type":"reserialize","serial_id":1,"update_id":0,"update_data":""})") == CollaborationProtocol::Result::Changed);
    const std::vector<std::string> ordered = {"theirs", "mine"};
    CHECK(protocol.Ordered() == ordered);
    CHECK(protocol.HasThrough(2));
    CHECK(protocol.Receive(R"({"type":"reset","serial_id":2,"update_id":0,"update_data":""})") == CollaborationProtocol::Result::Reset);
    CHECK(protocol.Ordered().empty());
    CHECK(protocol.Receive(R"({"type":"update","serial_id":0,"update_data":"new"})") == CollaborationProtocol::Result::Changed);
    CHECK(protocol.Receive(R"({"type":"reset","serial_id":2})") == CollaborationProtocol::Result::Invalid);
    CHECK(protocol.Receive(R"({"type":"acknowledge","serial_id":-1,"update_id":0})") == CollaborationProtocol::Result::Invalid);
    CHECK(protocol.Receive("not json") == CollaborationProtocol::Result::Invalid);
    return CheckResult("CollaborationProtocolTests");
}
