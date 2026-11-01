#pragma once

#include <string>

/*
 * The page index for a page number the user typed, counting from 1.
 * Returns -1, with error set, when it isn't a page of a note with
 * pageCount pages
 */
int ParsePageNumber(const std::string& text, int pageCount, std::string& error);
