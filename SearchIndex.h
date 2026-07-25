#pragma once
#include <sqlite3.h>
#include <string>
#include <vector>
#include <iostream>
#include <algorithm>

class SearchIndex {
    sqlite3* db;

public:
    SearchIndex() {
        // We use search_index.db to keep it consistent
        if (sqlite3_open("search_index.db", &db) != SQLITE_OK) {
            std::cerr << "Error opening database!" << std::endl;
        }
        createTables();
    }

    void createTables() {
        const char* sql = 
            "CREATE TABLE IF NOT EXISTS Pages (id INTEGER PRIMARY KEY AUTOINCREMENT, url TEXT UNIQUE, title TEXT);"
            "CREATE TABLE IF NOT EXISTS WordIndex (word TEXT, page_id INTEGER);"
            "CREATE INDEX IF NOT EXISTS idx_word ON WordIndex(word);"; // Added an index for speed!
        sqlite3_exec(db, sql, 0, 0, 0);
    }

    long long savePage(std::string url, std::string title) {
        sqlite3_stmt* stmt;
        // INSERT OR REPLACE ensures that if the title changes (e.g. from "ESPN Content" to a real title), it updates.
        const char* sql = "INSERT OR REPLACE INTO Pages (url, title) VALUES (?, ?);";
        sqlite3_prepare_v2(db, sql, -1, &stmt, 0);
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, title.c_str(), -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);

        // Get the ID of the page we just inserted/updated
        sqlite3_prepare_v2(db, "SELECT id FROM Pages WHERE url = ?;", -1, &stmt, 0);
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_STATIC);
        long long id = -1;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            id = sqlite3_column_int64(stmt, 0);
        }
        sqlite3_finalize(stmt);
        return id;
    }

    void indexWords(long long pageId, const std::vector<std::string>& words) {
        // Using a transaction makes indexing 100x faster
        sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, 0);
        sqlite3_stmt* stmt;
        sqlite3_prepare_v2(db, "INSERT INTO WordIndex (word, page_id) VALUES (?, ?);", -1, &stmt, 0);
        for (const auto& w : words) {
            sqlite3_bind_text(stmt, 1, w.c_str(), -1, SQLITE_STATIC);
            sqlite3_bind_int64(stmt, 2, pageId);
            sqlite3_step(stmt);
            sqlite3_reset(stmt);
        }
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "END TRANSACTION;", 0, 0, 0);
    }

    std::vector<std::pair<std::string, std::string>> search(std::string query) {
        std::vector<std::pair<std::string, std::string>> results;
        std::transform(query.begin(), query.end(), query.begin(), ::tolower);
        
        // SQL query to find pages containing the word
        const char* sql = "SELECT DISTINCT p.title, p.url FROM Pages p "
                          "JOIN WordIndex w ON p.id = w.page_id WHERE w.word = ?;";
        sqlite3_stmt* stmt;
        
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, query.c_str(), -1, SQLITE_STATIC);
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* t = (const char*)sqlite3_column_text(stmt, 0);
                const char* u = (const char*)sqlite3_column_text(stmt, 1);
                results.push_back({ t ? t : "No Title", u ? u : "" });
            }
        }
        sqlite3_finalize(stmt);
        return results;
    }

    ~SearchIndex() { sqlite3_close(db); }
};