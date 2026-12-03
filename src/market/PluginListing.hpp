#pragma once

#include "server/Server.hpp"

#include <string>
#include <vector>

/*
 * A plugin uploaded to the market. The first fields are the plugin's
 * plugin.json ones, the rest are added by the market
 */
struct PluginListing {
    std::string id;
    std::string name;
    std::string version;
    std::string author;
    std::string description;
    std::vector<std::string> dependencies; // plugin ids
    std::string category;
    int downloads = 0;
};

// Shown until the market connects to the server
std::vector<PluginListing> SampleListings();

/*
 * The plugins in the server's list. It has each one's name, author and
 * description, and the name is its id there. Returns false if the body
 * isn't that list
 */
bool ParsePluginList(const std::string& body, std::vector<PluginListing>& out);

/*
 * Asks the server for every plugin. Search is done on the client with
 * FilterListings, so typing doesn't send a request per key. Returns why
 * it failed, or empty if it worked
 */
std::string FetchPlugins(const ServerClient& server,
                         std::vector<PluginListing>& out);

/*
 * Listings in category (every one when it's empty) whose name, author
 * or description has search in it, ignoring case. Most downloaded first
 */
std::vector<const PluginListing*>
FilterListings(const std::vector<PluginListing>& listings,
               const std::string& category, const std::string& search);

// 950 as "950", 12400 as "12.4K", 89000 as "89K"
std::string FormatDownloads(int downloads);
