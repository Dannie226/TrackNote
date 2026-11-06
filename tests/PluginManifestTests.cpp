// Reading plugin.json and checking its values against PluginFormat.md

#include "./Check.hpp"
#include "plugins/PluginManifest.hpp"

#include <string>

static bool HasError(const ManifestProblems& problems, const std::string& part) {
    for (const std::string& error : problems.errors) {
        if (error.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// A manifest that passes everything, for tests to break one field of
static PluginManifest Valid() {
    PluginManifest manifest;
    manifest.id = "shape-stamps";
    manifest.name = "Shape Stamps";
    manifest.version = "1.0.0";
    manifest.apiVersion = 1;
    return manifest;
}

static bool ValidWith(void (*change)(PluginManifest&),
                      ManifestProblems& problems) {
    PluginManifest manifest = Valid();
    change(manifest);
    return ValidateManifest(manifest, problems);
}

static void TestParsesFullManifest() {
    PluginManifest manifest;
    ManifestProblems problems;
    bool ok = ParseManifest(R"({
        "id": "shape-stamps",
        "name": "Shape Stamps",
        "version": "1.2.3",
        "apiVersion": 1,
        "main": "src/init.lua",
        "author": "Team 3",
        "description": "Stars and arrows",
        "homepage": "https://example.com",
        "dependencies": { "geometry-utils": ">=1.2.0", "colors": "*" }
    })",
                            manifest, problems);
    CHECK(ok);
    CHECK(problems.errors.empty());
    CHECK(problems.warnings.empty());
    CHECK(manifest.id == "shape-stamps");
    CHECK(manifest.name == "Shape Stamps");
    CHECK(manifest.version == "1.2.3");
    CHECK(manifest.apiVersion == 1);
    CHECK(manifest.main == "src/init.lua");
    CHECK(manifest.author == "Team 3");
    CHECK(manifest.homepage == "https://example.com");
    CHECK(manifest.dependencies.size() == 2);
    CHECK(manifest.dependencies["geometry-utils"] == ">=1.2.0");
    CHECK(ValidateManifest(manifest, problems));
}

static void TestDefaultsOptionalFields() {
    PluginManifest manifest;
    ManifestProblems problems;
    CHECK(ParseManifest(
        R"({"id":"abc","name":"A","version":"0.1.0","apiVersion":1})",
        manifest, problems));
    CHECK(manifest.main == "main.lua");
    CHECK(manifest.author.empty());
    CHECK(manifest.dependencies.empty());
}

static void TestReportsBadJson() {
    PluginManifest manifest;
    ManifestProblems problems;
    CHECK(!ParseManifest("{\"id\": \"abc\",\n \"name\": }", manifest,
                         problems));
    CHECK(problems.errors.size() == 1);
    CHECK(HasError(problems, "Invalid JSON"));
    CHECK(HasError(problems, "line 2"));
    CHECK(!HasError(problems, "json.exception")); // means nothing to authors

    ManifestProblems notObject;
    CHECK(!ParseManifest("[1, 2]", manifest, notObject));
    CHECK(HasError(notObject, "must hold an object"));
}

static void TestReportsEveryFieldProblemAtOnce() {
    PluginManifest manifest;
    ManifestProblems problems;
    CHECK(!ParseManifest(R"({
        "id": "",
        "version": 1,
        "apiVersion": 1.0,
        "main": 5,
        "dependencies": { "x": 2 }
    })",
                         manifest, problems));
    CHECK(HasError(problems, "\"id\" can't be empty"));
    CHECK(HasError(problems, "Missing \"name\""));
    CHECK(HasError(problems, "\"version\" must be a string"));
    CHECK(HasError(problems, "not 1.0"));
    CHECK(HasError(problems, "\"main\" must be a string"));
    CHECK(HasError(problems, "Dependency \"x\""));
    CHECK(problems.errors.size() == 6);
}

static void TestWarnsOnUnknownFields() {
    PluginManifest manifest;
    ManifestProblems problems;
    CHECK(ParseManifest(R"({"id":"abc","name":"A","version":"0.1.0",
                            "apiVersion":1,"dependancies":{}})",
                        manifest, problems));
    CHECK(problems.warnings.size() == 1);
    CHECK(problems.warnings[0].find("dependancies") != std::string::npos);
}

static void TestValidIds() {
    CHECK(IsValidPluginId("abc"));
    CHECK(IsValidPluginId("shape-stamps"));
    CHECK(IsValidPluginId("latex2"));
    CHECK(IsValidPluginId("a-1-b"));
    CHECK(IsValidPluginId(std::string(64, 'a')));

    CHECK(!IsValidPluginId("ab"));
    CHECK(!IsValidPluginId(std::string(65, 'a')));
    CHECK(!IsValidPluginId("Shape"));
    CHECK(!IsValidPluginId("2fast"));
    CHECK(!IsValidPluginId("-abc"));
    CHECK(!IsValidPluginId("abc-"));
    CHECK(!IsValidPluginId("shape_stamps"));
    CHECK(!IsValidPluginId("shape stamps"));
    CHECK(!IsValidPluginId("../evil"));
    CHECK(!IsValidPluginId("caf\xC3\xA9"));
}

static void TestValidatesFields() {
    ManifestProblems ok;
    CHECK(ValidWith([](PluginManifest&) {}, ok));
    CHECK(ok.errors.empty());

    ManifestProblems id;
    CHECK(!ValidWith([](PluginManifest& m) { m.id = "Bad_Id"; }, id));
    CHECK(HasError(id, "\"id\""));

    ManifestProblems version;
    CHECK(!ValidWith([](PluginManifest& m) { m.version = "1.0"; }, version));
    CHECK(HasError(version, "\"version\""));

    ManifestProblems homepage;
    CHECK(!ValidWith(
        [](PluginManifest& m) { m.homepage = "file:///C:/Windows"; },
        homepage));
    CHECK(HasError(homepage, "\"homepage\""));
}

static void TestLengthsCountCharacters() {
    ManifestProblems fits;
    // 64 two-byte characters is 128 bytes but still 64 characters
    CHECK(ValidWith(
        [](PluginManifest& m) {
            m.name.clear();
            for (int i = 0; i < 64; i++) {
                m.name += "\xC3\xA9";
            }
        },
        fits));

    ManifestProblems tooLong;
    CHECK(!ValidWith([](PluginManifest& m) { m.name = std::string(65, 'a'); },
                     tooLong));
    CHECK(HasError(tooLong, "\"name\" is over 64"));

    ManifestProblems description;
    CHECK(!ValidWith(
        [](PluginManifest& m) { m.description = std::string(281, 'a'); },
        description));
    CHECK(HasError(description, "\"description\" is over 280"));
}

static void TestApiVersion() {
    ManifestProblems newer;
    CHECK(!ValidWith(
        [](PluginManifest& m) { m.apiVersion = kPluginApiVersion + 1; },
        newer));
    CHECK(HasError(newer, "Update TrackNote"));

    ManifestProblems zero;
    CHECK(!ValidWith([](PluginManifest& m) { m.apiVersion = 0; }, zero));
    CHECK(HasError(zero, "\"apiVersion\""));
}

static void TestMainStaysInsideThePlugin() {
    const char* good[] = {"main.lua", "src/init.lua", "./main.lua",
                          "a/b/c.lua"};
    for (const char* main : good) {
        PluginManifest manifest = Valid();
        manifest.main = main;
        ManifestProblems problems;
        CHECK(ValidateManifest(manifest, problems));
    }

    const char* bad[] = {"",
                         ".lua",
                         "main.txt",
                         "main.lua.exe",
                         "/etc/main.lua",
                         "C:/main.lua",
                         "C:main.lua",
                         "src\\main.lua",
                         "../main.lua",
                         "src/../../main.lua",
                         "src/..",
                         "src//main.lua"};
    for (const char* main : bad) {
        PluginManifest manifest = Valid();
        manifest.main = main;
        ManifestProblems problems;
        CHECK(!ValidateManifest(manifest, problems));
        CHECK(HasError(problems, "\"main\""));
    }
}

static void TestValidatesDependencies() {
    ManifestProblems self;
    CHECK(!ValidWith(
        [](PluginManifest& m) { m.dependencies["shape-stamps"] = "*"; },
        self));
    CHECK(HasError(self, "can't depend on itself"));

    ManifestProblems badId;
    CHECK(!ValidWith([](PluginManifest& m) { m.dependencies["X"] = "*"; },
                     badId));
    CHECK(HasError(badId, "isn't a valid plugin id"));

    ManifestProblems badRange;
    CHECK(!ValidWith(
        [](PluginManifest& m) { m.dependencies["colors"] = "~1.0.0"; },
        badRange));
    CHECK(HasError(badRange, "~1.0.0"));
}

static void TestValidateReportsEveryProblem() {
    PluginManifest manifest;
    manifest.id = "X";
    manifest.name = "A";
    manifest.version = "one";
    manifest.apiVersion = 99;
    manifest.main = "../x.lua";
    ManifestProblems problems;
    CHECK(!ValidateManifest(manifest, problems));
    CHECK(problems.errors.size() == 4);
}

int main() {
    TestParsesFullManifest();
    TestDefaultsOptionalFields();
    TestReportsBadJson();
    TestReportsEveryFieldProblemAtOnce();
    TestWarnsOnUnknownFields();
    TestValidIds();
    TestValidatesFields();
    TestLengthsCountCharacters();
    TestApiVersion();
    TestMainStaysInsideThePlugin();
    TestValidatesDependencies();
    TestValidateReportsEveryProblem();
    return CheckResult("PluginManifestTests");
}
