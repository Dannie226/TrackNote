#include "./MockSource.hpp"

static constexpr int64_t kHour = 60 * 60;
static constexpr int64_t kDay = 24 * kHour;

static const Person kAlice{"u-alice", "Alice Smith"};
static const Person kBob{"u-bob", "Bob Jones"};
static const Person kCarol{"u-carol", "Carol Brown"};

Person MockNoteSource::GetCurrentUser() const { return kAlice; }

std::vector<Folder> MockNoteSource::LoadFolders() {
    return {
        {"f-courses", "Courses", ""},
        {"f-cs307", "CS 307", "f-courses"},
        {"f-cs307-labs", "Labs", "f-cs307"},
        {"f-calc", "Calculus", "f-courses"},
        {"f-chem", "Chemistry", "f-courses"},
        {"f-research", "Research", ""},
        {"f-personal", "Personal", ""},
    };
}

std::vector<NoteSummary> MockNoteSource::LoadNotes() {
    // id, title, folder, tags, created, edited, opened, favorite
    std::vector<NoteSummary> notes = {
        {"n1",
         "Organic Chemistry II Synthesis",
         "f-chem",
         {"Research"},
         now - 40 * kDay,
         now - 2 * kHour,
         now - kHour,
         true},
        {"n2",
         "CS 307 - Database Schemas",
         "f-cs307",
         {"CS 307"},
         now - 20 * kDay,
         now - 5 * kHour,
         now - 2 * kDay},
        {"n3",
         "CS 307 - System Architecture",
         "f-cs307",
         {"CS 307", "STEM"},
         now - 30 * kDay,
         now - 6 * kHour,
         now - 6 * kHour,
         true},
        {"n4",
         "Calculus IV - Triple Integrals",
         "f-calc",
         {"Calculus", "Math"},
         now - 15 * kDay,
         now - kDay,
         now - kDay,
         true},
        {"n5",
         "User Journey Map",
         "f-research",
         {"Research", "Personal"},
         now - 12 * kDay,
         now - 10 * kDay,
         now - 3 * kDay},
        {"n6",
         "Journal Entry #76",
         "f-personal",
         {"Personal"},
         now - 17 * kDay,
         now - 16 * kDay,
         now - 16 * kDay},
        {"n7",
         "Self-Portrait Sketch Practice",
         "f-personal",
         {"Art"},
         now - 25 * kDay,
         now - 22 * kDay,
         now - 22 * kDay},
        {"n8",
         "CS 426 - Buffer Overflow Attacks",
         "f-courses",
         {"CS 426"},
         now - 28 * kDay,
         now - 24 * kDay,
         now - 9 * kDay},
        {"n9",
         "CS 307 - Database Schemas LEC",
         "f-cs307",
         {"CS 307"},
         now - 35 * kDay,
         now - 30 * kDay,
         now - 30 * kDay},
        {"n10",
         "CS 307 - Database Schemas PSO",
         "f-cs307-labs",
         {"CS 307"},
         now - 34 * kDay,
         now - 31 * kDay,
         now - 12 * kDay},
        {"n11",
         "CS 307 - Database Schemas LAB",
         "f-cs307-labs",
         {"CS 307"},
         now - 33 * kDay,
         now - 32 * kDay,
         now - 32 * kDay},
        {"n12",
         "Trackpad Research Log",
         "",
         {"Research"},
         now - 5 * kDay,
         now - 4 * kDay,
         now - 4 * kDay},
    };

    for (NoteSummary& note : notes) {
        note.owner = kAlice;
    }
    notes[1].owner = kBob;
    notes[7].owner = kCarol;
    notes[9].owner = kBob;
    return notes;
}

Folder MockNoteSource::CreateFolder(const std::string& name,
                                    const std::string& parentId) {
    return {"f-new-" + std::to_string(nextId++), name, parentId};
}

NoteSummary MockNoteSource::CreateNote(const std::string& folderId,
                                       int64_t now) {
    NoteSummary note;
    note.id = "n-new-" + std::to_string(nextId++);
    note.title = "Untitled Note";
    note.folderId = folderId;
    note.createdAt = note.editedAt = note.openedAt = now;
    note.owner = GetCurrentUser();
    return note;
}

NoteSummary MockNoteSource::RenameNote(const NoteSummary& note,
                                       const std::string& title) {
    NoteSummary renamed = note;
    renamed.title = title;
    return renamed;
}
