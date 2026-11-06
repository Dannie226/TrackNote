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

int main() {
    TestFilter();
    TestFormatDownloads();
    TestSampleDependencies();
    return CheckResult("MarketTests");
}
