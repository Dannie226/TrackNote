#include "market/PluginListing.hpp"

#include "Check.hpp"

static void TestFilter() {
    std::vector<PluginListing> listings = {
        {"a", "Alpha", "1.0.0", "Ann", "Draws things", {}, "Drawing", 10},
        {"b", "Beta", "1.0.0", "Bob", "Math helper", {}, "Math", 30},
        {"c", "Gamma", "1.0.0", "Cy", "More drawing", {}, "Drawing", 20},
    };

    std::vector<const PluginListing*> shown = FilterListings(listings, "", "");
    CHECK(shown.size() == 3);
    CHECK(shown[0]->id == "b" && shown[1]->id == "c" && shown[2]->id == "a");

    shown = FilterListings(listings, "Drawing", "");
    CHECK(shown.size() == 2 && shown[0]->id == "c");

    shown = FilterListings(listings, "", "DRAW");
    CHECK(shown.size() == 2);
    CHECK(FilterListings(listings, "", "bob").size() == 1);
    CHECK(FilterListings(listings, "Math", "draw").empty());
}

static void TestFormatDownloads() {
    CHECK(FormatDownloads(950) == "950");
    CHECK(FormatDownloads(12400) == "12.4K");
    CHECK(FormatDownloads(89000) == "89K");
    CHECK(FormatDownloads(142000) == "142K");
}

static void TestSampleDependencies() {
    // Every dependency a sample needs is in the market too
    std::vector<PluginListing> listings = SampleListings();
    for (const PluginListing& listing : listings) {
        for (const std::string& id : listing.dependencies) {
            bool found = false;
            for (const PluginListing& other : listings) {
                found |= other.id == id;
            }
            CHECK(found);
        }
    }
}

// What /plugins/list_all sends
static const char* kReply = R"({"plugins": [
    {"owner_email": "alex@purdue.edu", "name": "Shape Stamps",
     "description": "Stamps shapes"},
    {"owner_email": "dan@purdue.edu", "name": "LaTeX Lens",
     "description": "Formulas to LaTeX"}
]})";

static void TestParsePluginList() {
    std::vector<PluginListing> listings;
    CHECK(ParsePluginList(kReply, listings));
    CHECK(listings.size() == 2);
    if (listings.size() == 2) {
        CHECK(listings[0].id == "Shape Stamps");
        CHECK(listings[0].name == "Shape Stamps");
        CHECK(listings[0].author == "alex@purdue.edu");
        CHECK(listings[1].description == "Formulas to LaTeX");
    }
    // Search works on the server's list too
    CHECK(FilterListings(listings, "", "latex").size() == 1);

    CHECK(!ParsePluginList("", listings));
    CHECK(!ParsePluginList(R"({"plugins": [{"description": "x"}]})",
                           listings));
    CHECK(listings.size() == 2);
}

static void TestFetchPlugins() {
    std::string asked;
    ServerResponse reply = {200, kReply};
    bool reached = true;
    ServerClient server;
    server.get = [&](const std::string& path, ServerResponse& out) {
        asked = path;
        out = reply;
        return reached;
    };

    std::vector<PluginListing> listings;
    CHECK(FetchPlugins(server, listings).empty());
    CHECK(asked == "/plugins/list_all" && listings.size() == 2);

    reply = {500, ""};
    CHECK(FetchPlugins(server, listings) ==
          "The server couldn't do that (500)");
    reached = false;
    CHECK(FetchPlugins(server, listings) == "Couldn't reach the server");
    CHECK(listings.size() == 2);
}

int main() {
    TestFilter();
    TestFormatDownloads();
    TestSampleDependencies();
    TestParsePluginList();
    TestFetchPlugins();
    return CheckResult("MarketTests");
}
