#include "lingualive/sqlite_store.hpp"
#include "lingualive/event_bus.hpp"

#include <chrono>
#include <cstdio>
#include <sstream>
#include <sqlite3.h>

namespace lingualive {

namespace {
int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string format_srt_time(int64_t ms) {
    if (ms < 0) ms = 0;
    const int64_t hours = ms / 3600000;
    const int64_t mins = (ms % 3600000) / 60000;
    const int64_t secs = (ms % 60000) / 1000;
    const int64_t rem = ms % 1000;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld,%03lld",
                  static_cast<long long>(hours), static_cast<long long>(mins),
                  static_cast<long long>(secs), static_cast<long long>(rem));
    return std::string(buf);
}
} // namespace

SqliteStore::~SqliteStore() {
    close();
}

bool SqliteStore::exec(const char* sql, std::string* err) {
    char* zErr = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &zErr);
    if (rc != SQLITE_OK) {
        if (err && zErr) *err = zErr;
        if (zErr) sqlite3_free(zErr);
        return false;
    }
    return true;
}

bool SqliteStore::open(const std::string& db_path, std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
        if (err) *err = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        db_ = nullptr;
        return false;
    }

    exec("PRAGMA journal_mode=WAL;");
    exec("PRAGMA foreign_keys=ON;");

    const char* schema = R"SQL(
        CREATE TABLE IF NOT EXISTS sessions (
            id TEXT PRIMARY KEY,
            native_lang TEXT NOT NULL,
            partner_lang TEXT NOT NULL,
            mode TEXT NOT NULL,
            context_name TEXT NOT NULL,
            summary TEXT DEFAULT '',
            created_at_ms INTEGER NOT NULL
        );

        CREATE TABLE IF NOT EXISTS utterances (
            id TEXT PRIMARY KEY,
            session_id TEXT NOT NULL,
            speaker TEXT NOT NULL,
            source_lang TEXT NOT NULL,
            target_lang TEXT NOT NULL,
            original_text TEXT NOT NULL,
            translated_text TEXT NOT NULL,
            selected_reply TEXT DEFAULT '',
            spoken_by_ai INTEGER DEFAULT 0,
            timestamp_ms INTEGER NOT NULL,
            FOREIGN KEY(session_id) REFERENCES sessions(id) ON DELETE CASCADE
        );

        CREATE TABLE IF NOT EXISTS knowledge_docs (
            id TEXT PRIMARY KEY,
            category TEXT NOT NULL,
            title TEXT NOT NULL,
            content TEXT NOT NULL,
            updated_at_ms INTEGER NOT NULL
        );

        CREATE VIRTUAL TABLE IF NOT EXISTS knowledge_fts USING fts5(
            id UNINDEXED,
            category,
            title,
            content
        );

        CREATE TABLE IF NOT EXISTS voice_profiles (
            id TEXT PRIMARY KEY,
            name TEXT NOT NULL,
            ref_lang TEXT NOT NULL,
            ref_transcript TEXT NOT NULL,
            rvq_file_path TEXT NOT NULL,
            created_at_ms INTEGER NOT NULL
        );
    )SQL";

    return exec(schema, err);
}

void SqliteStore::close() {
    std::lock_guard<std::mutex> lock(mu_);
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool SqliteStore::is_open() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return db_ != nullptr;
}

bool SqliteStore::upsert_knowledge(const KnowledgeDoc& doc, std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;

    const char* sql_main = "INSERT OR REPLACE INTO knowledge_docs(id, category, title, content, updated_at_ms) VALUES(?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql_main, -1, &stmt, nullptr) != SQLITE_OK) {
        if (err) *err = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_text(stmt, 1, doc.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, doc.category.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, doc.title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, doc.content.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 5, now_ms());
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) return false;

    // Sync FTS5 index
    if (sqlite3_prepare_v2(db_, "DELETE FROM knowledge_fts WHERE id = ?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, doc.id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    if (sqlite3_prepare_v2(db_, "INSERT INTO knowledge_fts(id, category, title, content) VALUES(?, ?, ?, ?);", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, doc.id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, doc.category.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, doc.title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, doc.content.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    return true;
}

std::vector<KnowledgeDoc> SqliteStore::search_knowledge(const std::string& query, int32_t limit) {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<KnowledgeDoc> results;
    if (!db_ || query.empty()) return results;

    // Build safe FTS5 MATCH query by quoting tokens
    std::istringstream iss(query);
    std::string tok, fts_query;
    while (iss >> tok) {
        std::string clean;
        for (char c : tok) {
            if (std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 128) {
                clean.push_back(c);
            }
        }
        if (clean.empty()) continue;
        if (!fts_query.empty()) fts_query += " OR ";
        fts_query += "\"" + clean + "\"*";
    }
    if (fts_query.empty()) return results;

    const char* sql = "SELECT id, category, title, content FROM knowledge_fts WHERE knowledge_fts MATCH ? ORDER BY rank LIMIT ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, fts_query.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, limit > 0 ? limit : 5);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            KnowledgeDoc d;
            d.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            d.category = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            d.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
            d.content = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
            results.push_back(std::move(d));
        }
        sqlite3_finalize(stmt);
    }
    return results;
}

bool SqliteStore::delete_knowledge(const std::string& doc_id, std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM knowledge_docs WHERE id = ?;", -1, &stmt, nullptr) != SQLITE_OK) {
        if (err) *err = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_text(stmt, 1, doc_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (sqlite3_prepare_v2(db_, "DELETE FROM knowledge_fts WHERE id = ?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, doc_id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    return true;
}

bool SqliteStore::create_session(const std::string& session_id,
                                 const std::string& native_lang,
                                 const std::string& partner_lang,
                                 const std::string& mode,
                                 const std::string& context_name) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    const char* sql = "INSERT OR IGNORE INTO sessions(id, native_lang, partner_lang, mode, context_name, created_at_ms) VALUES(?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, session_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, native_lang.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, partner_lang.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, mode.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, context_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, now_ms());
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool SqliteStore::add_utterance(const UtteranceRecord& rec) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    const char* sql = R"SQL(
        INSERT OR REPLACE INTO utterances(
            id, session_id, speaker, source_lang, target_lang,
            original_text, translated_text, selected_reply, spoken_by_ai, timestamp_ms
        ) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, rec.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rec.session_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, rec.speaker.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, rec.source_lang.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, rec.target_lang.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, rec.original_text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, rec.translated_text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, rec.selected_reply.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 9, rec.spoken_by_ai ? 1 : 0);
    sqlite3_bind_int64(stmt, 10, rec.timestamp_ms > 0 ? rec.timestamp_ms : now_ms());
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

std::string SqliteStore::list_sessions_json(int32_t limit) {
    std::lock_guard<std::mutex> lock(mu_);
    std::ostringstream os;
    os << "[";
    if (db_) {
        const char* sql = "SELECT id, native_lang, partner_lang, mode, context_name, created_at_ms FROM sessions ORDER BY created_at_ms DESC LIMIT ?;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, limit > 0 ? limit : 50);
            bool first = true;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                if (!first) os << ",";
                first = false;
                os << "{\"id\":\"" << EventBus::escape_json(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))) << "\","
                   << "\"nativeLang\":\"" << EventBus::escape_json(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1))) << "\","
                   << "\"partnerLang\":\"" << EventBus::escape_json(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2))) << "\","
                   << "\"mode\":\"" << EventBus::escape_json(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3))) << "\","
                   << "\"context\":\"" << EventBus::escape_json(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4))) << "\","
                   << "\"createdAtMs\":" << sqlite3_column_int64(stmt, 5) << "}";
            }
            sqlite3_finalize(stmt);
        }
    }
    os << "]";
    return os.str();
}

std::string SqliteStore::export_session(const std::string& session_id, const std::string& format) {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<UtteranceRecord> rows;
    if (db_) {
        const char* sql = "SELECT id, speaker, source_lang, target_lang, original_text, translated_text, selected_reply, spoken_by_ai, timestamp_ms "
                          "FROM utterances WHERE session_id = ? ORDER BY timestamp_ms ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, session_id.c_str(), -1, SQLITE_TRANSIENT);
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                UtteranceRecord r;
                r.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                r.session_id = session_id;
                r.speaker = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                r.source_lang = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                r.target_lang = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                r.original_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                r.translated_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
                r.selected_reply = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
                r.spoken_by_ai = sqlite3_column_int(stmt, 7) != 0;
                r.timestamp_ms = sqlite3_column_int64(stmt, 8);
                rows.push_back(std::move(r));
            }
            sqlite3_finalize(stmt);
        }
    }

    std::ostringstream os;
    if (format == "json") {
        os << "{\"sessionId\":\"" << EventBus::escape_json(session_id) << "\",\"utterances\":[";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) os << ",";
            os << "{\"id\":\"" << EventBus::escape_json(rows[i].id) << "\","
               << "\"speaker\":\"" << EventBus::escape_json(rows[i].speaker) << "\","
               << "\"sourceLang\":\"" << EventBus::escape_json(rows[i].source_lang) << "\","
               << "\"targetLang\":\"" << EventBus::escape_json(rows[i].target_lang) << "\","
               << "\"originalText\":\"" << EventBus::escape_json(rows[i].original_text) << "\","
               << "\"translatedText\":\"" << EventBus::escape_json(rows[i].translated_text) << "\","
               << "\"spokenByAi\":" << (rows[i].spoken_by_ai ? "true" : "false") << ","
               << "\"timestampMs\":" << rows[i].timestamp_ms << "}";
        }
        os << "]}";
    } else if (format == "srt") {
        const int64_t base_ts = rows.empty() ? 0 : rows[0].timestamp_ms;
        for (size_t i = 0; i < rows.size(); ++i) {
            const int64_t start = rows[i].timestamp_ms - base_ts;
            const int64_t end = (i + 1 < rows.size()) ? (rows[i + 1].timestamp_ms - base_ts) : (start + 3000);
            os << (i + 1) << "\n"
               << format_srt_time(start) << " --> " << format_srt_time(end) << "\n"
               << rows[i].original_text << "\n"
               << rows[i].translated_text << "\n\n";
        }
    } else {
        // Default TXT
        for (const auto& r : rows) {
            os << "[" << r.speaker << " | " << r.source_lang << "->" << r.target_lang << "] "
               << r.original_text << "\n  => " << r.translated_text << "\n";
        }
    }
    return os.str();
}

bool SqliteStore::delete_session(const std::string& session_id) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM sessions WHERE id = ?;", -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, session_id.c_str(), -1, SQLITE_TRANSIENT);
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool SqliteStore::clear_all_history() {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    // Notice: voice_profiles is NEVER touched when clearing conversation history (Section 17)
    return exec("DELETE FROM utterances; DELETE FROM sessions;");
}

bool SqliteStore::save_voice_profile(const VoiceProfileRecord& rec) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    const char* sql = "INSERT OR REPLACE INTO voice_profiles(id, name, ref_lang, ref_transcript, rvq_file_path, created_at_ms) VALUES(?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, rec.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rec.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, rec.ref_lang.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, rec.ref_transcript.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, rec.rvq_file_path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, rec.created_at_ms > 0 ? rec.created_at_ms : now_ms());
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool SqliteStore::delete_voice_profile(const std::string& id, std::string* out_rvq_path) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    if (out_rvq_path) {
        sqlite3_stmt* q = nullptr;
        if (sqlite3_prepare_v2(db_, "SELECT rvq_file_path FROM voice_profiles WHERE id = ?;", -1, &q, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(q, 1, id.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(q) == SQLITE_ROW) {
                *out_rvq_path = reinterpret_cast<const char*>(sqlite3_column_text(q, 0));
            }
            sqlite3_finalize(q);
        }
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM voice_profiles WHERE id = ?;", -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool SqliteStore::get_voice_profile(const std::string& id, VoiceProfileRecord& out_rec) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT id, name, ref_lang, ref_transcript, rvq_file_path, created_at_ms FROM voice_profiles WHERE id = ?;";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out_rec.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        out_rec.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        out_rec.ref_lang = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        out_rec.ref_transcript = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        out_rec.rvq_file_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        out_rec.created_at_ms = sqlite3_column_int64(stmt, 5);
        found = true;
    }
    sqlite3_finalize(stmt);
    return found;
}

std::vector<VoiceProfileRecord> SqliteStore::list_voice_profiles() {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<VoiceProfileRecord> out;
    if (!db_) return out;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT id, name, ref_lang, ref_transcript, rvq_file_path, created_at_ms FROM voice_profiles ORDER BY created_at_ms DESC;";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            VoiceProfileRecord r;
            r.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            r.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            r.ref_lang = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
            r.ref_transcript = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
            r.rvq_file_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
            r.created_at_ms = sqlite3_column_int64(stmt, 5);
            out.push_back(std::move(r));
        }
        sqlite3_finalize(stmt);
    }
    return out;
}

} // namespace lingualive
