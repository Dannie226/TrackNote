#include "market/PluginListing.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>

std::vector<PluginListing> SampleListings() {
    // The first two are the example plugins in plugins/examples
    return {
        {"shape-stamps",
         "Shape Stamps",
         "1.0.0",
         "TrackNote Team 3",
         "Stamps stars, hexagons, spirals and targets, and outlines the "
         "selection.",
         {"geometry-utils"},
         "Drawing & Art",
         3200},
        {"geometry-utils",
         "Geometry Utils",
         "1.0.0",
         "TrackNote Team 3",
         "Point helpers that other plugins use: circles, spirals and "
         "outlines.",
         {},
         "Math & Science",
         4100},
        {"ink-stabilizer",
         "Ink Stabilizer Pro",
         "2.1.0",
         "V-Labs",
         "Smooths jitter out of strokes drawn on laptop trackpads.",
         {},
         "Drawing & Art",
         142000},
        {"latex-lens",
         "LaTeX Lens",
         "0.9.2",
         "TeX-Group",
         "Turns handwritten formulas into LaTeX blocks.",
         {},
         "Math & Science",
         89000},
        {"focus-canvas",
         "Focus Canvas",
         "1.4.0",
         "Aura Inc.",
         "A distraction free page that looks like drafting paper.",
         {},
         "Productivity",
         24000},
        {"diagram-snap",
         "Diagram Snap",
         "1.2.1",
         "DevToolbox",
         "Snaps hand drawn circles, arrows and boxes into clean shapes.",
         {"geometry-utils"},
         "Drawing & Art",
         56000},
        {"pdf-annotator",
         "PDF Annotator Extra",
         "3.0.0",
         "Fintrex Core",
         "Layered annotations on top of imported PDFs.",
         {},
         "Automation",
         110000},
    };
}

static std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return text;
}

std::vector<const PluginListing*>
FilterListings(const std::vector<PluginListing>& listings,
               const std::string& category, const std::string& search) {
    std::string part = Lower(search);
    std::vector<const PluginListing*> shown;
    for (const PluginListing& listing : listings) {
        bool matches = Lower(listing.name + "\n" + listing.author + "\n" +
                             listing.description)
                           .find(part) != std::string::npos;
        if ((category.empty() || listing.category == category) && matches) {
            shown.push_back(&listing);
        }
    }
    std::stable_sort(shown.begin(), shown.end(),
                     [](const PluginListing* a, const PluginListing* b) {
                         return a->downloads > b->downloads;
                     });
    return shown;
}

std::string FormatDownloads(int downloads) {
    char text[16];
    if (downloads < 1000) {
        std::snprintf(text, sizeof(text), "%d", downloads);
    } else if (downloads < 100000 && downloads % 1000 >= 100) {
        std::snprintf(text, sizeof(text), "%.1fK", downloads / 1000.0);
    } else {
        std::snprintf(text, sizeof(text), "%dK", downloads / 1000);
    }
    return text;
}

bool ParsePluginList(const std::string& body, std::vector<PluginListing>& out) {
    using json = nlohmann::json;
    std::vector<PluginListing> listings;
    try {
        json reply = json::parse(body);
        for (const json& entry : reply.at("plugins")) {
            PluginListing listing;
            listing.name = entry.at("name").get<std::string>();
            listing.id = listing.name;
            listing.author = entry.value("owner_email", "");
            listing.description = entry.value("description", "");
            listings.push_back(std::move(listing));
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(listings);
    return true;
}

std::string FetchPlugins(const ServerClient& server,
                         std::vector<PluginListing>& out) {
    ServerResponse response;
    std::string error =
        RequestError(server.get("/plugins/list_all", response), response);
    if (error.empty() && !ParsePluginList(response.body, out)) {
        error = "The server's plugin list couldn't be read";
    }
    return error;
}
