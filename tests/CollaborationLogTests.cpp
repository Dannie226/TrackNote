#include "account/CollaborationLog.hpp"
#include "Check.hpp"

int main() {
    CollaborationLog log;
    auto first = log.AddLocal("local A");
    auto second = log.AddLocal("local B");
    CHECK(first == 0);
    CHECK(second == 1);
    CHECK(log.AddRemote(0, "remote"));
    CHECK(log.Confirm(first, 1));
    CHECK(log.Confirm(second, 2));
    const std::vector<std::string> ordered = {"remote", "local A", "local B"};
    CHECK(log.Ordered() == ordered);
    CHECK(log.HasThrough(3));
    CHECK(!log.Confirm(first, 3));
    CHECK(!log.AddRemote(0, "different"));
    auto inFlight = log.AddLocal("after pause");
    CHECK(log.Reset(3));
    CHECK(log.Confirm(inFlight, 0));
    CHECK(log.HasThrough(1));
    CHECK(log.Ordered() == std::vector<std::string>{"after pause"});

    CollaborationLog gaps;
    CHECK(gaps.AddRemote(1, "one"));
    CHECK(!gaps.HasThrough(2));
    CHECK(!gaps.Reset(2));
    CHECK(gaps.AddRemote(0, "zero"));
    CHECK(gaps.HasThrough(2));
    return CheckResult("CollaborationLogTests");
}
